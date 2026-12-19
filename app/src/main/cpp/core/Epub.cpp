#include "core/Epub.h"

#include <algorithm>
#include <map>
#include <unordered_map>

#include "core/Json.h"
#include "core/Paths.h"
#include "core/Sha1.h"
#include "core/Xml.h"
#include "core/Zip.h"

namespace leanbook::core {

using detail::CollapsedText;
using detail::Failure;
using detail::FindAttribute;
using detail::Href;
using detail::Lookup;
using detail::Ns;
using detail::NsScope;
using detail::QName;
using detail::ResolveHref;
using detail::XmlPart;
using detail::ZipEntry;
using detail::ZipReader;

namespace {

constexpr char kIdpfObfuscation[] = "http://www.idpf.org/2008/embedding";
constexpr char kAdobeObfuscation[] = "http://ns.adobe.com/pdf/enc#RC";
constexpr std::size_t kIdpfObfuscatedBytes = 1040;
constexpr std::size_t kAdobeObfuscatedBytes = 1024;
constexpr std::size_t kTitleBytes = 400;
constexpr std::size_t kMetadataBytes = 1000;
constexpr int kFallbackSteps = 16;

enum class Obfuscation { Idpf, Adobe };

struct ManifestItem {
    std::string id;
    std::string path;  // canonical archive path, or the resolved path if missing
    std::string mediaType;
    std::string properties;
    std::string fallback;
    Lookup lookup = Lookup::Missing;
};

bool HasToken(std::string_view list, std::string_view token) {
    std::size_t start = 0;
    while (start < list.size()) {
        while (start < list.size() && (list[start] == ' ' || list[start] == '\t' ||
                                       list[start] == '\n' || list[start] == '\r')) {
            ++start;
        }
        std::size_t end = start;
        while (end < list.size() && list[end] != ' ' && list[end] != '\t' && list[end] != '\n' &&
               list[end] != '\r') {
            ++end;
        }
        if (list.substr(start, end - start) == token) {
            return true;
        }
        start = end;
    }
    return false;
}

std::string Trimmed(std::string_view value) {
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t' ||
                              value.front() == '\n' || value.front() == '\r')) {
        value.remove_prefix(1);
    }
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\n' ||
                              value.back() == '\r')) {
        value.remove_suffix(1);
    }
    return std::string(value);
}

bool IsContentType(std::string_view mediaType) {
    return mediaType == "application/xhtml+xml" || mediaType == "image/svg+xml" ||
           mediaType == "text/html" || mediaType == "application/x-dtbook+xml";
}

std::string MediaTypeFromName(std::string_view path) {
    const std::size_t dot = path.rfind('.');
    if (dot == std::string_view::npos) {
        return "application/octet-stream";
    }
    const std::string extension = detail::LowercaseAscii(path.substr(dot + 1));
    static const std::pair<const char*, const char*> kTypes[] = {
        {"xhtml", "application/xhtml+xml"}, {"html", "application/xhtml+xml"},
        {"htm", "application/xhtml+xml"},   {"css", "text/css"},
        {"png", "image/png"},               {"jpg", "image/jpeg"},
        {"jpeg", "image/jpeg"},             {"gif", "image/gif"},
        {"webp", "image/webp"},             {"svg", "image/svg+xml"},
        {"ttf", "font/ttf"},                {"otf", "font/otf"},
        {"woff", "font/woff"},              {"woff2", "font/woff2"},
        {"ncx", "application/x-dtbncx+xml"}, {"opf", "application/oebps-package+xml"},
        {"xml", "application/xml"},
    };
    for (const auto& [name, type] : kTypes) {
        if (extension == name) {
            return type;
        }
    }
    return "application/octet-stream";
}

std::string FnvKey(std::string_view identifier, std::string_view package) {
    std::uint64_t hash = 14695981039346656037ull;
    const auto mix = [&hash](std::string_view bytes) {
        for (const char character : bytes) {
            hash ^= static_cast<unsigned char>(character);
            hash *= 1099511628211ull;
        }
    };
    mix(identifier);
    mix("\n");
    mix(package);
    static constexpr char kHex[] = "0123456789abcdef";
    std::string key;
    for (int shift = 60; shift >= 0; shift -= 4) {
        key.push_back(kHex[(hash >> shift) & 0xF]);
    }
    return key;
}

// Element test that also accepts a package written without its namespace,
// as some old books are.
bool IsOpf(const QName& name, const char* local) {
    return (name.ns == Ns::Opf || name.ns == Ns::None) && std::strcmp(name.local, local) == 0;
}

bool IsDc(pugi::xml_node element, const QName& name, const char* local) {
    if (name.ns == Ns::Dc && std::strcmp(name.local, local) == 0) {
        return true;
    }
    // "dc:title" with the prefix left unbound.
    const std::string raw = element.name();
    return name.ns == Ns::Other && raw.size() > 3 && raw.compare(0, 3, "dc:") == 0 &&
           raw.compare(3, std::string::npos, local) == 0;
}

// Visits every element below and including root, depth first, without
// recursion, with the namespace scope of each element in place. visit returns
// false to stop; the scope then still holds the stopping element's bindings.
template <typename Visit>
void WalkElements(pugi::xml_node root, NsScope& scope, Visit visit) {
    struct Frame {
        pugi::xml_node node;
        std::size_t mark;
    };
    std::vector<Frame> stack;
    pugi::xml_node node = root;
    while (node) {
        if (node.type() == pugi::node_element) {
            const std::size_t mark = scope.Mark();
            scope.Push(node);
            if (!visit(node)) {
                return;
            }
            if (node.first_child()) {
                stack.push_back({node, mark});
                node = node.first_child();
                continue;
            }
            scope.Pop(mark);
        }
        for (;;) {
            if (stack.empty()) {
                return;
            }
            if (node.next_sibling()) {
                node = node.next_sibling();
                break;
            }
            const Frame frame = stack.back();
            stack.pop_back();
            scope.Pop(frame.mark);
            node = frame.node;
        }
    }
}

void AddNotice(std::vector<Notice>& notices, const char* code) {
    for (const Notice& notice : notices) {
        if (notice.code == code) {
            return;
        }
    }
    notices.push_back({code});
}

}  // namespace

struct Book::State {
    explicit State(std::unique_ptr<ByteSource> byteSource, const Limits& bookLimits)
        : source(std::move(byteSource)), limits(bookLimits), zip(limits) {}

    std::unique_ptr<ByteSource> source;
    Limits limits;
    ZipReader zip;
    BookInfo info;
    std::unordered_map<std::string, std::string> mediaTypes;  // canonical path -> type
    std::unordered_map<std::string, Obfuscation> obfuscated;   // canonical path -> method
    std::string idpfKey;
    std::string adobeKey;

    // The canonical entry name a path names, or the path itself when the
    // archive lacks it.
    std::string Canonical(std::string_view path, Lookup* lookup) const {
        const ZipEntry* entry = zip.Find(path, lookup);
        return entry != nullptr ? entry->name : std::string(path);
    }

    bool ReadXml(std::string_view path, XmlPart& part, Failure& failure) {
        const ZipEntry* entry = zip.Find(path);
        if (entry == nullptr) {
            failure.Set("missing-part", "A file this book needs is missing.");
            return false;
        }
        if (!zip.Read(*entry, part.source, failure)) {
            return false;
        }
        return detail::ParseXmlPart(part, limits, failure);
    }
};

Book::Book(std::unique_ptr<State> state) : state_(std::move(state)) {}
Book::~Book() = default;

const BookInfo& Book::Info() const {
    return state_->info;
}

std::string Book::ResolvePart(std::string_view path) const {
    const ZipEntry* entry = state_->zip.Find(path);
    return entry == nullptr || entry->directory ? std::string() : entry->name;
}

std::string Book::MediaTypeOf(std::string_view entryName) const {
    const auto type = state_->mediaTypes.find(std::string(entryName));
    std::string result = type != state_->mediaTypes.end() ? type->second : MediaTypeFromName(entryName);
    result = detail::LowercaseAscii(result.substr(0, result.find(';')));
    while (!result.empty() && (result.back() == ' ' || result.back() == '\t')) {
        result.pop_back();
    }
    return result;
}

PartResult Book::ReadPart(std::string_view path) {
    PartResult result;
    Lookup lookup = Lookup::Missing;
    const ZipEntry* entry = state_->zip.Find(path, &lookup);
    if (entry == nullptr || entry->directory) {
        result.errorCode = lookup == Lookup::Ambiguous ? "ambiguous-part" : "missing-part";
        result.errorMessage = lookup == Lookup::Ambiguous
                                  ? "Two files in this book have this name in different letter case."
                                  : "This book does not contain the file it refers to.";
        return result;
    }
    Failure failure;
    if (!state_->zip.Read(*entry, result.bytes, failure)) {
        result.errorCode = failure.code;
        result.errorMessage = failure.message;
        return result;
    }
    result.path = entry->name;
    const auto type = state_->mediaTypes.find(entry->name);
    result.mediaType = type != state_->mediaTypes.end() ? type->second : MediaTypeFromName(entry->name);

    // Fonts obfuscated by the published methods are restored: the first bytes
    // are XORed with a key made from the book's identifier.
    const auto method = state_->obfuscated.find(entry->name);
    if (method != state_->obfuscated.end()) {
        const std::string& key = method->second == Obfuscation::Idpf ? state_->idpfKey : state_->adobeKey;
        const std::size_t count = std::min(result.bytes.size(), method->second == Obfuscation::Idpf
                                                                    ? kIdpfObfuscatedBytes
                                                                    : kAdobeObfuscatedBytes);
        if (!key.empty()) {
            for (std::size_t index = 0; index < count; ++index) {
                result.bytes[index] = static_cast<char>(result.bytes[index] ^ key[index % key.size()]);
            }
        }
    }
    result.ok = true;
    return result;
}

namespace {

OpenResult Failed(const Failure& failure, std::uint64_t bytes) {
    OpenResult result;
    result.errorCode = failure.code;
    result.errorMessage = failure.message;
    result.sourceBytes = bytes;
    return result;
}

// META-INF/container.xml: the first rootfile that is a package document.
std::string FindPackagePath(Book::State& state, Failure& failure);

}  // namespace

// The steps of opening a book, in order. Each returns false with the failure
// set.
class BookOpener final {
public:
    explicit BookOpener(Book::State& state) : state_(state) {}

    bool CheckProtection(Failure& failure);
    bool ReadPackage(const std::string& packagePath, Failure& failure);
    void ReadContents();
    void ReadFixedLayoutOptions();

private:
    void ReadMetadata(pugi::xml_node metadata, NsScope& scope);
    void ReadNav(const std::string& path);
    void ReadNcx(const std::string& path);
    void ReadNavList(pugi::xml_node list, NsScope& scope, const std::string& base, unsigned level);
    void ReadNavPoints(pugi::xml_node parent, NsScope& scope, const std::string& base, unsigned level);
    void AddEntry(unsigned level, std::string title, const std::string& base, const char* href);
    void ContentsFromSpine();

    Book::State& state_;
    std::vector<std::pair<std::string, std::string>> identifiers_;  // id, value
    std::string uniqueIdentifierId_;
    std::string packageBytes_;
    std::map<std::string, ManifestItem> manifest_;  // by id
    std::string tocId_;
    std::string navPath_;
    bool contentsTruncated_ = false;
};

bool BookOpener::CheckProtection(Failure& failure) {
    const auto present = [this](const char* name) { return state_.zip.Find(name) != nullptr; };
    // LCP and Apple FairPlay books carry their licence beside the content.
    if (present("META-INF/license.lcpl") || present("META-INF/sinf.xml")) {
        failure.Set("drm", "This book is protected by DRM. LeanBook cannot open protected books.");
        return false;
    }
    XmlPart encryption;
    Failure ignored;
    if (state_.zip.Find("META-INF/encryption.xml") == nullptr ||
        !state_.ReadXml("META-INF/encryption.xml", encryption, ignored)) {
        // No encryption list, or one that cannot be read: the content opens as
        // it is, and a font that cannot be read falls back to the reader's.
        return true;
    }
    NsScope scope;
    bool protectedContent = false;
    WalkElements(encryption.document.document_element(), scope, [&](pugi::xml_node node) {
        if (!scope.Element(node).Is(Ns::Enc, "EncryptedData")) {
            return true;
        }
        std::string algorithm;
        std::string uri;
        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
            const QName childName = scope.Element(child);
            if (childName.Is(Ns::Enc, "EncryptionMethod")) {
                algorithm = Trimmed(child.attribute("Algorithm").value());
            } else if (childName.Is(Ns::Enc, "CipherData")) {
                for (pugi::xml_node reference = child.first_child(); reference;
                     reference = reference.next_sibling()) {
                    if (scope.Element(reference).Is(Ns::Enc, "CipherReference")) {
                        uri = reference.attribute("URI").value();
                    }
                }
            }
        }
        Obfuscation method = Obfuscation::Idpf;
        if (algorithm == kIdpfObfuscation) {
            method = Obfuscation::Idpf;
        } else if (algorithm == kAdobeObfuscation) {
            method = Obfuscation::Adobe;
        } else {
            protectedContent = true;
            return false;
        }
        // Paths in encryption.xml are relative to the container root.
        if (const std::optional<Href> resolved = ResolveHref("", uri)) {
            state_.obfuscated[state_.Canonical(resolved->path, nullptr)] = method;
        }
        return true;
    });
    if (protectedContent) {
        failure.Set("drm", "This book is protected by DRM. LeanBook cannot open protected books.");
        return false;
    }
    if (!state_.obfuscated.empty()) {
        AddNotice(state_.info.notices, "obfuscated-fonts");
    }
    return true;
}

namespace {

std::string FindPackagePath(Book::State& state, Failure& failure) {
    XmlPart container;
    if (state.zip.Find("META-INF/container.xml") == nullptr) {
        failure.Set("missing-container",
                    "This file has no META-INF/container.xml, so it is not an EPUB book.");
        return {};
    }
    if (!state.ReadXml("META-INF/container.xml", container, failure)) {
        return {};
    }
    NsScope scope;
    pugi::xml_node root = container.document.document_element();
    scope.Push(root);
    for (pugi::xml_node rootfiles = root.first_child(); rootfiles; rootfiles = rootfiles.next_sibling()) {
        const std::size_t mark = scope.Mark();
        scope.Push(rootfiles);
        const QName name = scope.Element(rootfiles);
        if ((name.ns == Ns::Container || name.ns == Ns::None) && std::strcmp(name.local, "rootfiles") == 0) {
            std::string first;
            for (pugi::xml_node rootfile = rootfiles.first_child(); rootfile;
                 rootfile = rootfile.next_sibling()) {
                if (rootfile.type() != pugi::node_element) {
                    continue;
                }
                const std::string path = rootfile.attribute("full-path").value();
                const std::string type = rootfile.attribute("media-type").value();
                if (path.empty()) {
                    continue;
                }
                if (type == "application/oebps-package+xml") {
                    return path;
                }
                if (first.empty()) {
                    first = path;
                }
            }
            if (!first.empty()) {
                return first;
            }
        }
        scope.Pop(mark);
    }
    failure.Set("missing-package", "This book does not say where its package document is.");
    return {};
}

}  // namespace

void BookOpener::ReadMetadata(pugi::xml_node metadata, NsScope& scope) {
    BookInfo& info = state_.info;
    std::vector<std::pair<std::string, std::string>> titles;    // id, text
    std::vector<std::pair<std::string, std::string>> creators;  // id, text
    std::map<std::string, std::string> creatorRoles;           // id or "#index" -> role
    std::map<std::string, std::string> titleTypes;             // id -> type
    std::string coverId;

    // Old books wrap the elements in dc-metadata and x-metadata.
    std::vector<pugi::xml_node> containers{metadata};
    for (pugi::xml_node child = metadata.first_child(); child; child = child.next_sibling()) {
        const QName name = scope.Element(child);
        if (IsOpf(name, "dc-metadata") || IsOpf(name, "x-metadata")) {
            containers.push_back(child);
        }
    }
    for (pugi::xml_node container : containers) {
        for (pugi::xml_node element = container.first_child(); element; element = element.next_sibling()) {
            if (element.type() != pugi::node_element) {
                continue;
            }
            const std::size_t mark = scope.Mark();
            scope.Push(element);
            const QName name = scope.Element(element);
            const std::string id = element.attribute("id").value();
            const std::string text = CollapsedText(element, kMetadataBytes);
            if (IsDc(element, name, "title")) {
                titles.emplace_back(id, text);
            } else if (IsDc(element, name, "creator")) {
                const pugi::xml_attribute role = FindAttribute(scope, element, Ns::Opf, "role");
                if (role) {
                    creatorRoles["#" + std::to_string(creators.size())] = role.value();
                }
                creators.emplace_back(id, text);
            } else if (IsDc(element, name, "language")) {
                if (info.language.empty()) {
                    info.language = text;
                }
            } else if (IsDc(element, name, "identifier")) {
                identifiers_.emplace_back(id, text);
            } else if (IsOpf(name, "meta")) {
                const std::string property = element.attribute("property").value();
                const std::string refines = element.attribute("refines").value();
                const std::string metaName = element.attribute("name").value();
                if (property == "rendition:layout" && text == "pre-paginated") {
                    info.fixedLayout = true;
                } else if (property == "role" && refines.size() > 1 && refines[0] == '#') {
                    creatorRoles[refines.substr(1)] = text;
                } else if (property == "title-type" && refines.size() > 1 && refines[0] == '#') {
                    titleTypes[refines.substr(1)] = text;
                } else if (metaName == "cover") {
                    coverId = element.attribute("content").value();
                }
            }
            scope.Pop(mark);
        }
    }

    // The main title if one is marked, otherwise the first.
    for (const auto& [id, text] : titles) {
        if (!id.empty() && titleTypes[id] == "main" && !text.empty()) {
            info.title = text;
            break;
        }
    }
    if (info.title.empty() && !titles.empty()) {
        info.title = titles.front().second;
    }
    // The authors: every creator without a role, or with the role "aut".
    for (std::size_t index = 0; index < creators.size(); ++index) {
        const auto& [id, text] = creators[index];
        std::string role;
        if (!id.empty() && creatorRoles.count(id) != 0) {
            role = creatorRoles[id];
        } else if (creatorRoles.count("#" + std::to_string(index)) != 0) {
            role = creatorRoles["#" + std::to_string(index)];
        }
        if (text.empty() || (!role.empty() && role != "aut")) {
            continue;
        }
        if (!info.creator.empty()) {
            info.creator += ", ";
        }
        info.creator += text;
    }
    if (!coverId.empty()) {
        const auto item = manifest_.find(coverId);
        if (item != manifest_.end()) {
            info.coverPath = item->second.path;
        }
    }
}

bool BookOpener::ReadPackage(const std::string& packagePath, Failure& failure) {
    BookInfo& info = state_.info;
    Lookup lookup = Lookup::Missing;
    const std::string canonical = state_.Canonical(packagePath, &lookup);
    if (lookup != Lookup::Found) {
        failure.Set("missing-package", "This book's package document is missing.");
        return false;
    }
    info.packagePath = canonical;
    const ZipEntry* packageEntry = state_.zip.Find(canonical);
    if (!state_.zip.Read(*packageEntry, packageBytes_, failure)) {
        return false;
    }
    XmlPart package;
    package.source = packageBytes_;
    if (!detail::ParseXmlPart(package, state_.limits, failure)) {
        return false;
    }
    NsScope scope;
    pugi::xml_node root = package.document.document_element();
    scope.Push(root);
    if (!IsOpf(scope.Element(root), "package")) {
        failure.Set("missing-package", "This book's package document is not an EPUB package.");
        return false;
    }
    const std::string version = root.attribute("version").value();
    info.version = version.empty() ? 0 : version[0] == '3' ? 3 : version[0] == '2' ? 2 : 0;
    uniqueIdentifierId_ = root.attribute("unique-identifier").value();

    pugi::xml_node metadata;
    pugi::xml_node manifest;
    pugi::xml_node spine;
    for (pugi::xml_node child = root.first_child(); child; child = child.next_sibling()) {
        const QName name = scope.Element(child);
        if (IsOpf(name, "metadata")) {
            metadata = child;
        } else if (IsOpf(name, "manifest")) {
            manifest = child;
        } else if (IsOpf(name, "spine")) {
            spine = child;
        }
    }

    // The manifest first: the metadata's cover names a manifest item.
    if (manifest) {
        const std::size_t mark = scope.Mark();
        scope.Push(manifest);
        for (pugi::xml_node item = manifest.first_child(); item; item = item.next_sibling()) {
            if (!IsOpf(scope.Element(item), "item")) {
                continue;
            }
            ManifestItem entry;
            entry.id = item.attribute("id").value();
            entry.mediaType = Trimmed(item.attribute("media-type").value());
            entry.properties = item.attribute("properties").value();
            entry.fallback = item.attribute("fallback").value();
            const std::optional<Href> href = ResolveHref(canonical, item.attribute("href").value());
            if (entry.id.empty() || !href) {
                continue;
            }
            entry.path = state_.Canonical(href->path, &entry.lookup);
            if (entry.lookup == Lookup::Found) {
                state_.mediaTypes.emplace(entry.path, entry.mediaType);
            }
            if (HasToken(entry.properties, "nav") && navPath_.empty() && entry.lookup == Lookup::Found) {
                navPath_ = entry.path;
            }
            if (HasToken(entry.properties, "cover-image") && info.coverPath.empty() &&
                entry.lookup == Lookup::Found) {
                info.coverPath = entry.path;
            }
            manifest_.emplace(entry.id, std::move(entry));
        }
        scope.Pop(mark);
    }
    if (metadata) {
        const std::size_t mark = scope.Mark();
        scope.Push(metadata);
        ReadMetadata(metadata, scope);
        scope.Pop(mark);
    }
    for (const auto& [id, value] : identifiers_) {
        if (id == uniqueIdentifierId_ && !value.empty()) {
            info.identifier = value;
        }
    }
    if (info.identifier.empty() && !identifiers_.empty()) {
        info.identifier = identifiers_.front().second;
    }
    info.key = FnvKey(info.identifier, packageBytes_);

    // Keys for obfuscated fonts: the IDPF key is the SHA-1 of the unique
    // identifier without white space; Adobe's is the identifier's UUID.
    std::string compact;
    for (const char character : info.identifier) {
        if (character != ' ' && character != '\t' && character != '\n' && character != '\r') {
            compact.push_back(character);
        }
    }
    const auto digest = detail::Sha1(compact);
    state_.idpfKey.assign(reinterpret_cast<const char*>(digest.data()), digest.size());
    for (const auto& [id, value] : identifiers_) {
        std::string hex;
        std::string_view rest = value;
        if (rest.substr(0, 9) == "urn:uuid:") {
            rest.remove_prefix(9);
        }
        for (const char character : rest) {
            if ((character >= '0' && character <= '9') || (character >= 'a' && character <= 'f') ||
                (character >= 'A' && character <= 'F')) {
                hex.push_back(character);
            } else if (character != '-' && character != ':') {
                hex.clear();
                break;
            }
        }
        if (hex.size() == 32) {
            for (std::size_t index = 0; index < 32; index += 2) {
                state_.adobeKey.push_back(static_cast<char>(std::stoi(hex.substr(index, 2), nullptr, 16)));
            }
            break;
        }
    }

    if (!spine) {
        failure.Set("empty-spine", "This book has no reading order, so there is nothing to show.");
        return false;
    }
    const std::size_t mark = scope.Mark();
    scope.Push(spine);
    tocId_ = spine.attribute("toc").value();
    const std::string progression = spine.attribute("page-progression-direction").value();
    info.direction = progression == "rtl"   ? Direction::RightToLeft
                     : progression == "ltr" ? Direction::LeftToRight
                                            : Direction::Default;
    for (pugi::xml_node itemref = spine.first_child(); itemref; itemref = itemref.next_sibling()) {
        if (!IsOpf(scope.Element(itemref), "itemref")) {
            continue;
        }
        if (info.spine.size() >= state_.limits.maximumSpineItems) {
            failure.Set("spine-too-long", "This book's reading order has more than " +
                                              std::to_string(state_.limits.maximumSpineItems) +
                                              " parts, which is over LeanBook's limit.");
            return false;
        }
        auto found = manifest_.find(itemref.attribute("idref").value());
        if (found == manifest_.end()) {
            continue;
        }
        // A part that is not a content document may name one to use instead.
        const ManifestItem* item = &found->second;
        for (int step = 0; step < kFallbackSteps && !IsContentType(item->mediaType) &&
                           !item->fallback.empty();
             ++step) {
            const auto fallback = manifest_.find(item->fallback);
            if (fallback == manifest_.end()) {
                break;
            }
            item = &fallback->second;
        }
        SpineItem spineItem;
        spineItem.path = item->path;
        spineItem.mediaType = item->mediaType;
        spineItem.linear = std::string(itemref.attribute("linear").value()) != "no";
        spineItem.missing = item->lookup != Lookup::Found;
        const int index = static_cast<int>(info.spine.size());
        if (item->lookup == Lookup::Ambiguous) {
            info.problems.push_back({"ambiguous-part", item->path, index});
        } else if (spineItem.missing) {
            info.problems.push_back({"missing-part", item->path, index});
        } else if (!IsContentType(item->mediaType)) {
            info.problems.push_back({"not-content", item->path, index});
        }
        const std::string properties = itemref.attribute("properties").value();
        if (HasToken(properties, "rendition:layout-pre-paginated")) {
            info.fixedLayout = true;
        }
        info.spine.push_back(std::move(spineItem));
    }
    scope.Pop(mark);
    if (info.spine.empty()) {
        failure.Set("empty-spine", "This book has no reading order, so there is nothing to show.");
        return false;
    }
    return true;
}

void BookOpener::AddEntry(unsigned level, std::string title, const std::string& base, const char* href) {
    BookInfo& info = state_.info;
    if (info.contents.size() >= state_.limits.maximumContentsEntries) {
        contentsTruncated_ = true;
        return;
    }
    ContentsEntry entry;
    entry.level = level;
    entry.title = std::move(title);
    if (href != nullptr && href[0] != '\0') {
        if (const std::optional<Href> resolved = ResolveHref(base, href)) {
            entry.path = state_.Canonical(resolved->path, nullptr);
            entry.fragment = resolved->fragment;
            for (std::size_t index = 0; index < info.spine.size(); ++index) {
                if (info.spine[index].path == entry.path) {
                    entry.spineIndex = static_cast<int>(index);
                    break;
                }
            }
        }
    }
    info.contents.push_back(std::move(entry));
}

void BookOpener::ReadNavList(pugi::xml_node list, NsScope& scope, const std::string& base, unsigned level) {
    if (level > state_.limits.maximumContentsDepth) {
        contentsTruncated_ = true;
        return;
    }
    for (pugi::xml_node item = list.first_child(); item; item = item.next_sibling()) {
        if (!scope.Element(item).Is(Ns::Xhtml, "li")) {
            continue;
        }
        const std::size_t mark = scope.Mark();
        scope.Push(item);
        pugi::xml_node label;
        pugi::xml_node sublist;
        for (pugi::xml_node child = item.first_child(); child; child = child.next_sibling()) {
            const QName name = scope.Element(child);
            if (!label && (name.Is(Ns::Xhtml, "a") || name.Is(Ns::Xhtml, "span"))) {
                label = child;
            } else if (!sublist && name.Is(Ns::Xhtml, "ol")) {
                sublist = child;
            }
        }
        if (label) {
            AddEntry(level, CollapsedText(label, kTitleBytes), base, label.attribute("href").value());
        }
        if (sublist) {
            ReadNavList(sublist, scope, base, level + 1);
        }
        scope.Pop(mark);
    }
}

void BookOpener::ReadNav(const std::string& path) {
    XmlPart nav;
    Failure failure;
    if (!state_.ReadXml(path, nav, failure)) {
        return;
    }
    // The first nav element marked as the table of contents.
    NsScope scope;
    pugi::xml_node toc;
    WalkElements(nav.document.document_element(), scope, [&](pugi::xml_node node) {
        if (!scope.Element(node).Is(Ns::Xhtml, "nav")) {
            return true;
        }
        const pugi::xml_attribute type = FindAttribute(scope, node, Ns::Ops, "type");
        if ((type && HasToken(type.value(), "toc")) ||
            HasToken(node.attribute("role").value(), "doc-toc")) {
            toc = node;
            return false;
        }
        return true;
    });
    if (!toc) {
        return;
    }
    for (pugi::xml_node child = toc.first_child(); child; child = child.next_sibling()) {
        if (scope.Element(child).Is(Ns::Xhtml, "ol")) {
            ReadNavList(child, scope, path, 1);
            break;
        }
    }
}

void BookOpener::ReadNavPoints(pugi::xml_node parent, NsScope& scope, const std::string& base,
                               unsigned level) {
    if (level > state_.limits.maximumContentsDepth) {
        contentsTruncated_ = true;
        return;
    }
    for (pugi::xml_node point = parent.first_child(); point; point = point.next_sibling()) {
        if (!scope.Element(point).Is(Ns::Ncx, "navPoint")) {
            continue;
        }
        std::string title;
        const char* href = nullptr;
        for (pugi::xml_node child = point.first_child(); child; child = child.next_sibling()) {
            const QName name = scope.Element(child);
            if (name.Is(Ns::Ncx, "navLabel") && title.empty()) {
                title = CollapsedText(child, kTitleBytes);
            } else if (name.Is(Ns::Ncx, "content") && href == nullptr) {
                href = child.attribute("src").value();
            }
        }
        AddEntry(level, std::move(title), base, href);
        ReadNavPoints(point, scope, base, level + 1);
    }
}

void BookOpener::ReadNcx(const std::string& path) {
    XmlPart ncx;
    Failure failure;
    if (!state_.ReadXml(path, ncx, failure)) {
        return;
    }
    NsScope scope;
    pugi::xml_node root = ncx.document.document_element();
    scope.Push(root);
    for (pugi::xml_node child = root.first_child(); child; child = child.next_sibling()) {
        if (scope.Element(child).Is(Ns::Ncx, "navMap")) {
            ReadNavPoints(child, scope, path, 1);
            break;
        }
    }
}

void BookOpener::ContentsFromSpine() {
    BookInfo& info = state_.info;
    for (std::size_t index = 0; index < info.spine.size(); ++index) {
        if (!info.spine[index].linear || info.spine[index].missing) {
            continue;
        }
        if (info.contents.size() >= state_.limits.maximumContentsEntries) {
            contentsTruncated_ = true;
            break;
        }
        ContentsEntry entry;
        entry.path = info.spine[index].path;
        entry.spineIndex = static_cast<int>(index);
        info.contents.push_back(std::move(entry));
    }
    info.contentsFromSpine = true;
    AddNotice(info.notices, "contents-from-spine");
}

void BookOpener::ReadContents() {
    // EPUB 3 navigation document first, then the EPUB 2 NCX, then the spine.
    if (!navPath_.empty()) {
        ReadNav(navPath_);
    }
    if (state_.info.contents.empty()) {
        std::string ncxPath;
        const auto byToc = manifest_.find(tocId_);
        if (byToc != manifest_.end() && byToc->second.lookup == Lookup::Found) {
            ncxPath = byToc->second.path;
        } else {
            for (const auto& [id, item] : manifest_) {
                if (item.mediaType == "application/x-dtbncx+xml" && item.lookup == Lookup::Found) {
                    ncxPath = item.path;
                    break;
                }
            }
        }
        if (!ncxPath.empty()) {
            contentsTruncated_ = false;
            ReadNcx(ncxPath);
        }
    }
    if (state_.info.contents.empty()) {
        contentsTruncated_ = false;
        ContentsFromSpine();
    }
    if (contentsTruncated_) {
        AddNotice(state_.info.notices, "contents-truncated");
    }
}

// EPUB 2 books mark fixed layout in Apple's display options file.
void BookOpener::ReadFixedLayoutOptions() {
    static constexpr char kOptions[] = "META-INF/com.apple.ibooks.display-options.xml";
    if (state_.info.fixedLayout || state_.zip.Find(kOptions) == nullptr) {
        return;
    }
    XmlPart options;
    Failure ignored;
    if (!state_.ReadXml(kOptions, options, ignored)) {
        return;
    }
    // A shallow, bounded search: display_options > platform > option.
    pugi::xml_node node = options.document.document_element();
    for (pugi::xml_node platform = node.first_child(); platform; platform = platform.next_sibling()) {
        for (pugi::xml_node option = platform.first_child(); option; option = option.next_sibling()) {
            if (std::string(option.attribute("name").value()) == "fixed-layout" &&
                Trimmed(option.text().get()) == "true") {
                state_.info.fixedLayout = true;
            }
        }
    }
}

OpenResult OpenBook(std::unique_ptr<ByteSource> source, const Limits& limits) {
    OpenResult result;
    if (source == nullptr) {
        result.errorCode = "read-failed";
        result.errorMessage = "LeanBook could not read this file.";
        return result;
    }
    const std::uint64_t size = source->Size();
    result.sourceBytes = size;
    if (size > limits.maximumBookBytes) {
        result.errorCode = "too-large";
        result.errorMessage = "This file is larger than LeanBook's " +
                              std::to_string(limits.maximumBookBytes / (1024ull * 1024ull)) +
                              " MB limit for one book.";
        return result;
    }
    auto state = std::make_unique<Book::State>(std::move(source), limits);
    Failure failure;
    if (!state->zip.Open(*state->source, failure)) {
        return Failed(failure, size);
    }
    BookOpener opener(*state);
    const std::string packagePath = FindPackagePath(*state, failure);
    if (packagePath.empty()) {
        // A protected book is named as one, even if its container is odd.
        Failure protection;
        if (!opener.CheckProtection(protection)) {
            return Failed(protection, size);
        }
        return Failed(failure, size);
    }
    if (!opener.CheckProtection(failure) || !opener.ReadPackage(packagePath, failure)) {
        return Failed(failure, size);
    }
    opener.ReadContents();
    opener.ReadFixedLayoutOptions();
    if (state->info.fixedLayout) {
        AddNotice(state->info.notices, "fixed-layout");
    }
    result.ok = true;
    result.book = std::unique_ptr<Book>(new Book(std::move(state)));
    return result;
}

OpenResult OpenBookFile(const std::filesystem::path& path, const Limits& limits) {
    std::unique_ptr<FileSource> source = FileSource::Open(path);
    if (source == nullptr) {
        OpenResult result;
        result.errorCode = "read-failed";
        result.errorMessage = "LeanBook could not read this file.";
        return result;
    }
    return OpenBook(std::move(source), limits);
}

OpenResult OpenBookBytes(std::string_view bytes, const Limits& limits) {
    return OpenBook(std::make_unique<MemorySource>(bytes), limits);
}

bool IsSupportedBookPath(const std::filesystem::path& path) {
    return detail::LowercaseAscii(path.extension().string()) == ".epub";
}

std::string ReportToJson(const OpenResult& result) {
    std::string json = "{\"ok\":";
    json += result.ok ? "true" : "false";
    json += ",\"errorCode\":\"";
    AppendJsonString(json, result.errorCode);
    json += "\",\"errorMessage\":\"";
    AppendJsonString(json, result.errorMessage);
    json += "\"";
    static const BookInfo kEmpty;
    const BookInfo& info = result.book != nullptr ? result.book->Info() : kEmpty;
    json += ",\"version\":" + std::to_string(info.version);
    const auto field = [&json](const char* name, const std::string& value) {
        json += ",\"";
        json += name;
        json += "\":\"";
        AppendJsonString(json, value);
        json += "\"";
    };
    field("title", info.title);
    field("creator", info.creator);
    field("language", info.language);
    json += ",\"direction\":\"";
    json += info.direction == Direction::RightToLeft   ? "rtl"
            : info.direction == Direction::LeftToRight ? "ltr"
                                                       : "default";
    json += "\",\"fixedLayout\":";
    json += info.fixedLayout ? "true" : "false";
    json += ",\"contentsFromSpine\":";
    json += info.contentsFromSpine ? "true" : "false";
    field("key", info.key);
    field("cover", info.coverPath);
    json += ",\"spine\":[";
    for (std::size_t index = 0; index < info.spine.size(); ++index) {
        const SpineItem& item = info.spine[index];
        json += index == 0 ? "{\"path\":\"" : ",{\"path\":\"";
        AppendJsonString(json, item.path);
        json += "\",\"mediaType\":\"";
        AppendJsonString(json, item.mediaType);
        json += "\",\"linear\":";
        json += item.linear ? "true" : "false";
        json += ",\"missing\":";
        json += item.missing ? "true" : "false";
        json += "}";
    }
    json += "],\"contents\":[";
    for (std::size_t index = 0; index < info.contents.size(); ++index) {
        const ContentsEntry& entry = info.contents[index];
        json += index == 0 ? "{\"level\":" : ",{\"level\":";
        json += std::to_string(entry.level);
        json += ",\"title\":\"";
        AppendJsonString(json, entry.title);
        json += "\",\"path\":\"";
        AppendJsonString(json, entry.path);
        json += "\",\"fragment\":\"";
        AppendJsonString(json, entry.fragment);
        json += "\",\"spine\":" + std::to_string(entry.spineIndex) + "}";
    }
    json += "],\"notices\":[";
    for (std::size_t index = 0; index < info.notices.size(); ++index) {
        json += index == 0 ? "\"" : ",\"";
        AppendJsonString(json, info.notices[index].code);
        json += "\"";
    }
    json += "],\"problems\":[";
    for (std::size_t index = 0; index < info.problems.size(); ++index) {
        const Problem& problem = info.problems[index];
        json += index == 0 ? "{\"code\":\"" : ",{\"code\":\"";
        AppendJsonString(json, problem.code);
        json += "\",\"path\":\"";
        AppendJsonString(json, problem.path);
        json += "\",\"spine\":" + std::to_string(problem.spineIndex) + "}";
    }
    json += "]}";
    return json;
}

}  // namespace leanbook::core
