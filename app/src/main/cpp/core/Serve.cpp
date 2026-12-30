#include "core/Serve.h"

#include <cstring>
#include <optional>
#include <unordered_map>
#include <unordered_set>

#include "core/Css.h"
#include "core/Paths.h"
#include "core/Xml.h"
#include "core/Zip.h"

namespace leanbook::core {
namespace {

using detail::CssUrlUse;
using detail::Ns;
using detail::NsScope;
using detail::QName;

constexpr char kXhtmlUri[] = "http://www.w3.org/1999/xhtml";
constexpr char kSvgUri[] = "http://www.w3.org/2000/svg";
constexpr char kMathMlUri[] = "http://www.w3.org/1998/Math/MathML";
constexpr char kOpsUri[] = "http://www.idpf.org/2007/ops";
constexpr char kXlinkUri[] = "http://www.w3.org/1999/xlink";
constexpr char kXmlDeclaration[] = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";

enum class Space { Html, Svg, Math };

// What happens to an element: kept with its allowed attributes, replaced by
// its children, or removed with everything inside it.
enum class Action { Keep, Unwrap, Drop };

const std::unordered_set<std::string_view>& HtmlKept() {
    static const std::unordered_set<std::string_view> kNames = {
        "a", "abbr", "acronym", "address", "article", "aside", "b", "bdi", "bdo", "big",
        "blockquote", "br", "caption", "center", "cite", "code", "col", "colgroup", "data", "dd",
        "del", "details", "dfn", "div", "dl", "dt", "em", "figcaption", "figure", "font",
        "footer", "h1", "h2", "h3", "h4", "h5", "h6", "header", "hgroup", "hr", "i", "img", "ins",
        "kbd", "li", "main", "mark", "nav", "ol", "p", "pre", "q", "rb", "rp", "rt", "rtc", "ruby",
        "s", "samp", "section", "small", "span", "strike", "strong", "style", "sub", "summary",
        "sup", "table", "tbody", "td", "tfoot", "th", "thead", "time", "tr", "tt", "u", "ul",
        "var", "wbr"};
    return kNames;
}

// Removed with their content. Anything not listed here or above keeps its
// content without its own element (form, label, object, canvas, video and
// unknown elements, whose content is their fallback).
const std::unordered_set<std::string_view>& HtmlDropped() {
    static const std::unordered_set<std::string_view> kNames = {
        "script", "iframe", "frame", "frameset", "embed", "applet", "input", "button", "select",
        "option", "optgroup", "textarea", "datalist", "keygen", "base", "meta", "template", "param",
        "source", "track", "portal", "area", "noembed", "noframes", "slot", "link", "title", "head",
        "fencedframe", "search"};
    return kNames;
}

const std::unordered_set<std::string_view>& HtmlAttributes() {
    static const std::unordered_set<std::string_view> kNames = {
        "id", "class", "title", "lang", "dir", "role", "hidden", "width", "height", "align",
        "valign", "border", "bgcolor", "color", "face", "size", "span", "colspan", "rowspan",
        "headers", "scope", "abbr", "alt", "start", "reversed", "type", "value", "datetime",
        "open", "summary", "cellpadding", "cellspacing", "nowrap", "clear", "axis", "char",
        "charoff", "frame", "rules", "compact", "noshade"};
    return kNames;
}

const std::unordered_set<std::string_view>& SvgKept() {
    static const std::unordered_set<std::string_view> kNames = {
        "svg", "g", "defs", "symbol", "use", "path", "rect", "circle", "ellipse", "line",
        "polyline", "polygon", "text", "tspan", "textPath", "title", "desc", "image",
        "linearGradient", "radialGradient", "stop", "clipPath", "mask", "pattern", "marker", "a",
        "switch", "style"};
    return kNames;
}

const std::unordered_set<std::string_view>& SvgAttributes() {
    static const std::unordered_set<std::string_view> kNames = {
        "id", "class", "lang", "role", "transform", "x", "y", "x1", "y1", "x2", "y2", "cx", "cy",
        "r", "rx", "ry", "fx", "fy", "d", "points", "width", "height", "viewBox",
        "preserveAspectRatio", "fill", "fill-opacity", "fill-rule", "stroke", "stroke-width",
        "stroke-opacity", "stroke-linecap", "stroke-linejoin", "stroke-dasharray",
        "stroke-dashoffset", "stroke-miterlimit", "opacity", "font-family", "font-size",
        "font-style", "font-weight", "font-variant", "text-anchor", "dominant-baseline",
        "alignment-baseline", "baseline-shift", "letter-spacing", "word-spacing",
        "text-decoration", "writing-mode", "direction", "dx", "dy", "rotate", "textLength",
        "lengthAdjust", "offset", "stop-color", "stop-opacity", "gradientUnits",
        "gradientTransform", "spreadMethod", "patternUnits", "patternContentUnits",
        "patternTransform", "clipPathUnits", "maskUnits", "maskContentUnits", "clip-path",
        "clip-rule", "mask", "marker-start", "marker-mid", "marker-end", "markerWidth",
        "markerHeight", "markerUnits", "refX", "refY", "orient", "visibility", "display", "color",
        "version", "overflow", "vector-effect", "shape-rendering", "text-rendering",
        "image-rendering", "pathLength", "startOffset", "method", "spacing", "side"};
    return kNames;
}

const std::unordered_set<std::string_view>& MathKept() {
    static const std::unordered_set<std::string_view> kNames = {
        "math", "maction", "mi", "mn", "mo", "ms", "mtext", "mspace", "mrow", "mfrac", "msqrt",
        "mroot", "mstyle", "merror", "mpadded", "mphantom", "mfenced", "menclose", "msub", "msup",
        "msubsup", "munder", "mover", "munderover", "mmultiscripts", "mprescripts", "none",
        "mtable", "mtr", "mlabeledtr", "mtd", "mstack", "mlongdiv", "msgroup", "msrow",
        "mscarries", "mscarry", "msline", "semantics", "annotation"};
    return kNames;
}

std::string Lower(std::string_view value) {
    return detail::LowercaseAscii(value);
}

bool StartsWithIgnoringCase(std::string_view value, std::string_view prefix) {
    return value.size() >= prefix.size() && Lower(value.substr(0, prefix.size())) == prefix;
}

std::string_view Trim(std::string_view value) {
    const auto space = [](char character) {
        return character == ' ' || character == '\t' || character == '\n' || character == '\r' ||
               character == '\f';
    };
    while (!value.empty() && space(value.front())) {
        value.remove_prefix(1);
    }
    while (!value.empty() && space(value.back())) {
        value.remove_suffix(1);
    }
    return value;
}

// Text that XML 1.0 can hold: control characters other than tab and line
// breaks, and U+FFFE and U+FFFF, are dropped.
std::string CleanText(std::string_view text) {
    bool clean = true;
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        clean &= (byte >= 0x20 && byte != 0xEF) || byte == '\t' || byte == '\n' || byte == '\r';
    }
    if (clean) {
        return std::string(text);
    }
    std::string output;
    output.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        const auto byte = static_cast<unsigned char>(text[index]);
        if (byte < 0x20 && byte != '\t' && byte != '\n' && byte != '\r') {
            continue;
        }
        if (byte == 0xEF && index + 2 < text.size() && static_cast<unsigned char>(text[index + 1]) == 0xBF &&
            (static_cast<unsigned char>(text[index + 2]) == 0xBE ||
             static_cast<unsigned char>(text[index + 2]) == 0xBF)) {
            index += 2;
            continue;
        }
        output.push_back(text[index]);
    }
    return output;
}

bool IsChapterType(std::string_view type) {
    return type == "application/xhtml+xml" || type == "text/html";
}

bool IsSvgType(std::string_view type) {
    return type == "image/svg+xml";
}

// The served type of a raster image, or nothing.
const char* RasterImageType(std::string_view type) {
    if (type == "image/png") {
        return "image/png";
    }
    if (type == "image/jpeg" || type == "image/jpg") {
        return "image/jpeg";
    }
    if (type == "image/gif") {
        return "image/gif";
    }
    if (type == "image/webp") {
        return "image/webp";
    }
    if (type == "image/bmp") {
        return "image/bmp";
    }
    return nullptr;
}

bool IsImageType(std::string_view type) {
    return RasterImageType(type) != nullptr || IsSvgType(type);
}

// The served type of a font, or nothing. EPUB books use many older names.
const char* FontType(std::string_view type) {
    if (type == "font/otf" || type == "application/vnd.ms-opentype" ||
        type == "application/x-font-opentype" || type == "application/x-font-otf" ||
        type == "font/opentype") {
        return "font/otf";
    }
    if (type == "font/ttf" || type == "font/sfnt" || type == "application/font-sfnt" ||
        type == "application/x-font-ttf" || type == "application/x-font-truetype" ||
        type == "font/truetype") {
        return "font/ttf";
    }
    if (type == "font/woff" || type == "application/font-woff" || type == "application/x-font-woff") {
        return "font/woff";
    }
    if (type == "font/woff2" || type == "application/font-woff2") {
        return "font/woff2";
    }
    return nullptr;
}

// data: URLs that may stay: images the reader's policy allows.
bool IsAllowedDataImage(std::string_view url) {
    static constexpr const char* kPrefixes[] = {"data:image/png", "data:image/jpeg", "data:image/jpg",
                                                "data:image/gif", "data:image/webp",
                                                "data:image/svg+xml"};
    for (const char* prefix : kPrefixes) {
        const std::size_t length = std::strlen(prefix);
        if (StartsWithIgnoringCase(url, prefix) && url.size() > length &&
            (url[length] == ';' || url[length] == ',')) {
            return true;
        }
    }
    return false;
}

// A value with url() in it may only point inside the same document.
bool HasOnlyLocalUrls(std::string_view value) {
    const std::string lower = Lower(value);
    std::size_t position = 0;
    while ((position = lower.find("url(", position)) != std::string::npos) {
        std::size_t start = position + 4;
        while (start < lower.size() && (lower[start] == ' ' || lower[start] == '"' || lower[start] == '\'')) {
            ++start;
        }
        if (start >= lower.size() || lower[start] != '#') {
            return false;
        }
        position = start;
    }
    return true;
}

class Writer final : public pugi::xml_writer {
public:
    void write(const void* data, std::size_t size) override {
        output.append(static_cast<const char*>(data), size);
    }
    std::string output;
};

class Sanitizer final {
public:
    Sanitizer(const Book& book, std::string_view partPath, std::string_view urlPrefix, unsigned maximumDepth)
        : book_(book), partPath_(partPath), urlPrefix_(urlPrefix), maximumDepth_(maximumDepth) {}

    std::string Chapter(const pugi::xml_document& source, bool complete);
    // The chapter's text alone. The walk is the one Chapter() does, so an
    // element is kept, opened up or dropped the same way; attributes, style
    // sheets and the head hold no text and are passed over.
    void ChapterText(const pugi::xml_document& source, const std::function<void(std::string_view)>& add);
    std::string SvgImage(const pugi::xml_document& source);
    std::string Css(std::string_view css, std::string_view base);

private:
    pugi::xml_node BuildChapter(const pugi::xml_document& source, pugi::xml_document& output);
    std::string PartUrl(const std::string& entry, std::string_view fragment) const;
    // The app URL of a part of this book that `href` names from `base`, when
    // its type passes `accept`.
    template <typename Accept>
    std::optional<std::string> Resolve(std::string_view base, std::string_view href, Accept accept,
                                       std::string* fragment = nullptr) const;
    std::string CssUrl(std::string_view base, std::string_view url, CssUrlUse use) const;

    void Children(pugi::xml_node from, pugi::xml_node to, Space space, unsigned depth);
    void Element(pugi::xml_node from, pugi::xml_node to, Space space, unsigned depth);
    void HtmlElement(pugi::xml_node from, const QName& name, pugi::xml_node to, Space space, unsigned depth);
    void SvgElement(pugi::xml_node from, const QName& name, pugi::xml_node to, Space space, unsigned depth);
    void MathElement(pugi::xml_node from, const QName& name, pugi::xml_node to, Space space, unsigned depth);
    pugi::xml_node Open(pugi::xml_node to, const char* name, Space space, Space parentSpace);
    void Attributes(pugi::xml_node from, pugi::xml_node to, Space space, std::string_view element);
    void SetAttribute(pugi::xml_node to, const char* name, std::string_view value);
    void LinkAttributes(pugi::xml_node to, std::string_view href);
    void StyleElement(pugi::xml_node from, pugi::xml_node to, Space space, Space parentSpace);
    void Head(pugi::xml_node head, pugi::xml_node to);
    std::string TextOf(pugi::xml_node node) const;

    const Book& book_;
    std::string partPath_;
    std::string urlPrefix_;
    unsigned maximumDepth_;
    NsScope scope_;
    bool truncated_ = false;
    // Set while only the text is wanted: where it goes.
    const std::function<void(std::string_view)>* text_ = nullptr;
};

std::string Sanitizer::PartUrl(const std::string& entry, std::string_view fragment) const {
    std::string url = urlPrefix_ + detail::EncodePathForUrl(entry);
    if (!fragment.empty()) {
        url += '#';
        url += detail::EncodePathForUrl(fragment);
    }
    return url;
}

template <typename Accept>
std::optional<std::string> Sanitizer::Resolve(std::string_view base, std::string_view href, Accept accept,
                                               std::string* fragment) const {
    href = Trim(href);
    if (href.empty() || detail::HasScheme(href) || href.substr(0, 2) == "//") {
        return std::nullopt;
    }
    const std::optional<detail::Href> resolved = detail::ResolveHref(base, href);
    if (!resolved) {
        return std::nullopt;
    }
    const std::string entry = book_.ResolvePart(resolved->path);
    if (entry.empty() || !accept(book_.MediaTypeOf(entry))) {
        return std::nullopt;
    }
    if (fragment != nullptr) {
        *fragment = resolved->fragment;
    }
    return PartUrl(entry, resolved->fragment);
}

std::string Sanitizer::CssUrl(std::string_view base, std::string_view url, CssUrlUse use) const {
    url = Trim(url);
    if (url.empty()) {
        return {};
    }
    if (url.front() == '#') {
        return std::string(url);  // a reference inside the document, such as an SVG gradient
    }
    if (IsAllowedDataImage(url)) {
        return std::string(url);
    }
    const auto accept = [use](const std::string& type) {
        if (use == CssUrlUse::Import) {
            return type == "text/css";
        }
        return IsImageType(type) || FontType(type) != nullptr || type == "text/css";
    };
    return Resolve(base, url, accept).value_or(std::string());
}

std::string Sanitizer::Css(std::string_view css, std::string_view base) {
    const std::string baseCopy(base);
    return detail::SanitizeCss(css, [this, &baseCopy](std::string_view url, CssUrlUse use) {
        return CssUrl(baseCopy, url, use);
    });
}

std::string Sanitizer::TextOf(pugi::xml_node node) const {
    std::string text;
    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        if (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata) {
            text += child.value();
        }
    }
    return text;
}

void Sanitizer::SetAttribute(pugi::xml_node to, const char* name, std::string_view value) {
    // A repeated attribute would make the output malformed; the first wins.
    if (to.attribute(name)) {
        return;
    }
    to.append_attribute(name).set_value(CleanText(value).c_str());
}

void Sanitizer::LinkAttributes(pugi::xml_node to, std::string_view href) {
    href = Trim(href);
    if (href.empty()) {
        return;
    }
    if (href.front() == '#') {
        SetAttribute(to, "href", href);
        SetAttribute(to, "data-leanbook-link", "fragment");
        return;
    }
    if (detail::HasScheme(href)) {
        if (StartsWithIgnoringCase(href, "http:") || StartsWithIgnoringCase(href, "https:") ||
            StartsWithIgnoringCase(href, "mailto:")) {
            SetAttribute(to, "href", href);
            SetAttribute(to, "data-leanbook-link", "external");
        }
        return;
    }
    const auto any = [](const std::string& type) {
        return IsChapterType(type) || IsImageType(type);
    };
    if (const std::optional<std::string> url = Resolve(partPath_, href, any)) {
        SetAttribute(to, "href", *url);
        SetAttribute(to, "data-leanbook-link", "internal");
    }
}

void Sanitizer::Attributes(pugi::xml_node from, pugi::xml_node to, Space space, std::string_view element) {
    if (text_ != nullptr) {
        return;
    }
    for (pugi::xml_attribute attribute = from.first_attribute(); attribute;
         attribute = attribute.next_attribute()) {
        const char* raw = attribute.name();
        if (std::strncmp(raw, "xmlns", 5) == 0 && (raw[5] == '\0' || raw[5] == ':')) {
            continue;
        }
        const QName name = scope_.Attribute(attribute);
        const std::string_view value = attribute.value();
        if (name.ns == Ns::Xml) {
            if (std::strcmp(name.local, "lang") == 0) {
                SetAttribute(to, "xml:lang", value);
            }
            continue;
        }
        if (name.ns == Ns::Ops) {
            if (std::strcmp(name.local, "type") == 0) {
                SetAttribute(to, "epub:type", value);
            }
            continue;
        }
        const bool href = std::strcmp(name.local, "href") == 0;
        if (name.ns == Ns::Xlink && !href) {
            continue;
        }
        if (name.ns != Ns::None && name.ns != Ns::Xlink) {
            continue;
        }
        // From here on: unprefixed attributes, and xlink:href.
        const std::string local = space == Space::Svg ? std::string(name.local) : Lower(name.local);
        if (local.size() >= 2 && (local[0] == 'o' || local[0] == 'O') && (local[1] == 'n' || local[1] == 'N')) {
            continue;  // event handlers
        }
        if (local == "style") {
            SetAttribute(to, "style", Css(value, partPath_));
            continue;
        }
        if (href || local == "src") {
            if (space == Space::Html && element == "a" && href) {
                LinkAttributes(to, value);
            } else if (space == Space::Html && element == "img" && local == "src") {
                const std::string_view trimmed = Trim(value);
                if (IsAllowedDataImage(trimmed)) {
                    SetAttribute(to, "src", trimmed);
                } else if (const std::optional<std::string> url =
                               Resolve(partPath_, trimmed, [](const std::string& type) { return IsImageType(type); })) {
                    SetAttribute(to, "src", *url);
                }
            } else if (space == Space::Svg && element == "image" && href) {
                const std::string_view trimmed = Trim(value);
                if (IsAllowedDataImage(trimmed)) {
                    SetAttribute(to, "xlink:href", trimmed);
                } else if (const std::optional<std::string> url =
                               Resolve(partPath_, trimmed, [](const std::string& type) { return IsImageType(type); })) {
                    SetAttribute(to, "xlink:href", *url);
                }
            } else if (space == Space::Svg && element == "use" && href) {
                const std::string_view trimmed = Trim(value);
                if (!trimmed.empty() && trimmed.front() == '#') {
                    SetAttribute(to, "xlink:href", trimmed);
                }
            } else if (space == Space::Svg && element == "a" && href) {
                LinkAttributes(to, value);
            }
            continue;
        }
        if (name.ns != Ns::None) {
            continue;
        }
        const bool aria = local.compare(0, 5, "aria-") == 0;
        switch (space) {
            case Space::Html:
                if (aria || HtmlAttributes().count(local) != 0) {
                    SetAttribute(to, local.c_str(), value);
                }
                break;
            case Space::Svg:
                if (aria || SvgAttributes().count(local) != 0) {
                    if (HasOnlyLocalUrls(value)) {
                        SetAttribute(to, local.c_str(), value);
                    }
                }
                break;
            case Space::Math:
                // MathML has no attribute that runs or fetches anything apart
                // from href and src, which are dropped above.
                if (HasOnlyLocalUrls(value) && local.find(':') == std::string::npos) {
                    SetAttribute(to, local.c_str(), value);
                }
                break;
        }
    }
}

pugi::xml_node Sanitizer::Open(pugi::xml_node to, const char* name, Space space, Space parentSpace) {
    pugi::xml_node element = to.append_child(name);
    if (space != parentSpace) {
        element.append_attribute("xmlns").set_value(space == Space::Svg    ? kSvgUri
                                                    : space == Space::Math ? kMathMlUri
                                                                           : kXhtmlUri);
    }
    return element;
}

void Sanitizer::StyleElement(pugi::xml_node from, pugi::xml_node to, Space space, Space parentSpace) {
    if (text_ != nullptr) {
        return;
    }
    pugi::xml_node style = Open(to, "style", space, parentSpace);
    const std::string css = Css(TextOf(from), partPath_);
    style.append_child(pugi::node_pcdata).set_value(CleanText(css).c_str());
}

void Sanitizer::Children(pugi::xml_node from, pugi::xml_node to, Space space, unsigned depth) {
    // Style and script elements never get here: one is written by
    // StyleElement and the other is dropped.
    const bool titled = text_ != nullptr && std::strcmp(to.name(), "title") == 0;
    for (pugi::xml_node child = from.first_child(); child; child = child.next_sibling()) {
        switch (child.type()) {
            case pugi::node_pcdata:
            case pugi::node_cdata:
                if (text_ == nullptr) {
                    to.append_child(pugi::node_pcdata).set_value(CleanText(child.value()).c_str());
                } else if (!titled) {
                    (*text_)(CleanText(child.value()));
                }
                break;
            case pugi::node_element:
                Element(child, to, space, depth + 1);
                break;
            default:
                break;  // comments, processing instructions, DOCTYPE
        }
    }
}

void Sanitizer::Element(pugi::xml_node from, pugi::xml_node to, Space space, unsigned depth) {
    if (depth > maximumDepth_) {
        truncated_ = true;
        return;
    }
    const std::size_t mark = scope_.Mark();
    scope_.Push(from);
    const QName name = scope_.Element(from);
    switch (name.ns) {
        case Ns::Xhtml:
        case Ns::None:
            HtmlElement(from, name, to, space, depth);
            break;
        case Ns::Svg:
            SvgElement(from, name, to, space, depth);
            break;
        case Ns::MathMl:
            MathElement(from, name, to, space, depth);
            break;
        case Ns::Ops:
            // epub:switch shows its epub:default; the other EPUB elements
            // keep their content.
            if (std::strcmp(name.local, "switch") == 0) {
                for (pugi::xml_node child = from.first_child(); child; child = child.next_sibling()) {
                    if (child.type() == pugi::node_element) {
                        const std::size_t inner = scope_.Mark();
                        scope_.Push(child);
                        if (scope_.Element(child).Is(Ns::Ops, "default")) {
                            Children(child, to, space, depth + 1);
                        }
                        scope_.Pop(inner);
                    }
                }
            } else if (std::strcmp(name.local, "case") != 0 && std::strcmp(name.local, "trigger") != 0) {
                Children(from, to, space, depth);
            }
            break;
        default:
            Children(from, to, space, depth);
            break;
    }
    scope_.Pop(mark);
}

void Sanitizer::HtmlElement(pugi::xml_node from, const QName& name, pugi::xml_node to, Space space,
                            unsigned depth) {
    const std::string local = Lower(name.local);
    if (local == "style") {
        StyleElement(from, to, Space::Html, space);
        return;
    }
    const auto kept = HtmlKept().find(local);
    if (kept != HtmlKept().end()) {
        pugi::xml_node element = Open(to, kept->data(), Space::Html, space);
        Attributes(from, element, Space::Html, local);
        Children(from, element, Space::Html, depth);
        return;
    }
    if (HtmlDropped().count(local) != 0) {
        return;
    }
    if (local == "svg") {
        // An unprefixed <svg> without its namespace is still SVG to a reader.
        SvgElement(from, QName{Ns::Svg, "svg"}, to, space, depth);
        return;
    }
    if (local == "math") {
        MathElement(from, QName{Ns::MathMl, "math"}, to, space, depth);
        return;
    }
    // audio and video keep their fallback content, not their sources.
    Children(from, to, space, depth);
}

void Sanitizer::SvgElement(pugi::xml_node from, const QName& name, pugi::xml_node to, Space space,
                           unsigned depth) {
    const std::string_view local = name.local;
    if (local == "style") {
        StyleElement(from, to, Space::Svg, space);
        return;
    }
    const auto kept = SvgKept().find(local);
    if (kept == SvgKept().end()) {
        return;  // script, foreignObject, animation and anything unknown
    }
    pugi::xml_node element = Open(to, kept->data(), Space::Svg, space);
    Attributes(from, element, Space::Svg, local);
    Children(from, element, Space::Svg, depth);
}

void Sanitizer::MathElement(pugi::xml_node from, const QName& name, pugi::xml_node to, Space space,
                            unsigned depth) {
    const std::string_view local = name.local;
    if (local == "annotation-xml") {
        return;
    }
    const auto kept = MathKept().find(local);
    if (kept == MathKept().end()) {
        Children(from, to, space, depth);
        return;
    }
    pugi::xml_node element = Open(to, kept->data(), Space::Math, space);
    Attributes(from, element, Space::Math, local);
    Children(from, element, Space::Math, depth);
}

void Sanitizer::Head(pugi::xml_node head, pugi::xml_node to) {
    const std::size_t mark = scope_.Mark();
    scope_.Push(head);
    bool titled = false;
    for (pugi::xml_node child = head.first_child(); child; child = child.next_sibling()) {
        if (child.type() != pugi::node_element) {
            continue;
        }
        const std::size_t inner = scope_.Mark();
        scope_.Push(child);
        const QName name = scope_.Element(child);
        if (name.ns == Ns::Xhtml || name.ns == Ns::None) {
            const std::string local = Lower(name.local);
            if (local == "title" && !titled) {
                titled = true;
                to.append_child("title").append_child(pugi::node_pcdata).set_value(
                    CleanText(TextOf(child)).c_str());
            } else if (local == "style") {
                StyleElement(child, to, Space::Html, Space::Html);
            } else if (local == "link") {
                const std::string rel = " " + Lower(child.attribute("rel").value()) + " ";
                const bool sheet = rel.find(" stylesheet ") != std::string::npos &&
                                   rel.find(" alternate ") == std::string::npos;
                if (sheet) {
                    const auto css = [](const std::string& type) { return type == "text/css"; };
                    if (const std::optional<std::string> url = Resolve(partPath_, child.attribute("href").value(), css)) {
                        pugi::xml_node link = to.append_child("link");
                        link.append_attribute("rel").set_value("stylesheet");
                        link.append_attribute("type").set_value("text/css");
                        link.append_attribute("href").set_value(url->c_str());
                    }
                }
            }
        }
        scope_.Pop(inner);
    }
    scope_.Pop(mark);
}

// Writes the chapter into output and returns its html element.
pugi::xml_node Sanitizer::BuildChapter(const pugi::xml_document& source, pugi::xml_document& output) {
    pugi::xml_node html = output.append_child("html");
    html.append_attribute("xmlns").set_value(kXhtmlUri);
    html.append_attribute("xmlns:epub").set_value(kOpsUri);
    html.append_attribute("xmlns:xlink").set_value(kXlinkUri);
    pugi::xml_node head = html.append_child("head");
    head.append_child("meta").append_attribute("charset").set_value("utf-8");
    pugi::xml_node body;

    const pugi::xml_node root = source.document_element();
    if (root) {
        scope_.Push(root);
        const QName rootName = scope_.Element(root);
        const bool isHtml = (rootName.ns == Ns::Xhtml || rootName.ns == Ns::None) &&
                            Lower(rootName.local) == "html";
        if (isHtml) {
            for (pugi::xml_attribute attribute = root.first_attribute(); attribute;
                 attribute = attribute.next_attribute()) {
                const QName name = scope_.Attribute(attribute);
                if ((name.ns == Ns::None && (std::strcmp(name.local, "lang") == 0 ||
                                             std::strcmp(name.local, "dir") == 0 ||
                                             std::strcmp(name.local, "class") == 0)) ||
                    (name.ns == Ns::Xml && std::strcmp(name.local, "lang") == 0)) {
                    SetAttribute(html, name.ns == Ns::Xml ? "xml:lang" : name.local, attribute.value());
                }
            }
            for (pugi::xml_node child = root.first_child(); child; child = child.next_sibling()) {
                if (child.type() != pugi::node_element) {
                    continue;
                }
                const std::size_t mark = scope_.Mark();
                scope_.Push(child);
                const QName name = scope_.Element(child);
                const bool html5 = name.ns == Ns::Xhtml || name.ns == Ns::None;
                const std::string local = Lower(name.local);
                if (html5 && local == "head") {
                    scope_.Pop(mark);
                    if (text_ == nullptr) {
                        Head(child, head);
                    }
                    continue;
                }
                if (!body) {
                    body = html.append_child("body");
                }
                if (html5 && local == "body") {
                    Attributes(child, body, Space::Html, "body");
                    Children(child, body, Space::Html, 2);
                } else {
                    scope_.Pop(mark);
                    Element(child, body, Space::Html, 2);
                    continue;
                }
                scope_.Pop(mark);
            }
        } else {
            body = html.append_child("body");
            scope_.Pop(0);
            Element(root, body, Space::Html, 1);
        }
    }
    if (!body) {
        body = html.append_child("body");
    }
    return html;
}

void Sanitizer::ChapterText(const pugi::xml_document& source, const std::function<void(std::string_view)>& add) {
    text_ = &add;
    pugi::xml_document elements;
    BuildChapter(source, elements);
    text_ = nullptr;
}

std::string Sanitizer::Chapter(const pugi::xml_document& source, bool complete) {
    pugi::xml_document output;
    pugi::xml_node html = BuildChapter(source, output);
    if (!complete || truncated_) {
        html.append_attribute("data-leanbook-broken").set_value("1");
    }
    Writer writer;
    writer.output = kXmlDeclaration;
    output.save(writer, "", pugi::format_raw | pugi::format_no_declaration, pugi::encoding_utf8);
    return std::move(writer.output);
}

std::string Sanitizer::SvgImage(const pugi::xml_document& source) {
    pugi::xml_document output;
    // The image's root is always an svg element in the SVG namespace.
    pugi::xml_node holder = output.append_child("holder");
    const pugi::xml_node root = source.document_element();
    scope_.Push(root);
    const QName name = scope_.Element(root);
    scope_.Pop(0);
    if (name.ns != Ns::Svg || std::strcmp(name.local, "svg") != 0) {
        return {};
    }
    Element(root, holder, Space::Html, 1);
    pugi::xml_node svg = holder.first_child();
    if (!svg) {
        return {};
    }
    svg.append_attribute("xmlns:xlink").set_value(kXlinkUri);
    Writer writer;
    writer.output = kXmlDeclaration;
    svg.print(writer, "", pugi::format_raw | pugi::format_no_declaration, pugi::encoding_utf8);
    return std::move(writer.output);
}

// Elements nested more deeply than this are left out of what is served.
constexpr unsigned kMaximumDepth = 256;

}  // namespace

bool ReadChapterText(Book& book, std::string_view archivePath,
                     const std::function<void(std::string_view)>& add) {
    PartResult part = book.ReadPart(archivePath);
    if (!part.ok || !IsChapterType(book.MediaTypeOf(part.path))) {
        return false;
    }
    Sanitizer sanitizer(book, part.path, {}, kMaximumDepth);
    detail::XmlPart xml;
    xml.source = std::move(part.bytes);
    bool complete = false;
    detail::ParseXmlPartial(xml, Limits(), &complete);
    sanitizer.ChapterText(xml.document, add);
    return true;
}

ServedPart ServePart(Book& book, std::string_view archivePath, std::string_view urlPrefix) {
    ServedPart served;
    PartResult part = book.ReadPart(archivePath);
    if (!part.ok) {
        return served;
    }
    const std::string type = book.MediaTypeOf(part.path);
    Sanitizer sanitizer(book, part.path, urlPrefix, kMaximumDepth);

    if (IsChapterType(type)) {
        detail::XmlPart xml;
        xml.source = std::move(part.bytes);
        bool complete = false;
        Limits limits;
        detail::ParseXmlPartial(xml, limits, &complete);
        served.body = sanitizer.Chapter(xml.document, complete);
        served.contentType = "application/xhtml+xml; charset=utf-8";
        served.status = 200;
        return served;
    }
    if (IsSvgType(type)) {
        detail::XmlPart xml;
        xml.source = std::move(part.bytes);
        bool complete = false;
        Limits limits;
        if (!detail::ParseXmlPartial(xml, limits, &complete)) {
            return served;
        }
        served.body = sanitizer.SvgImage(xml.document);
        if (served.body.empty()) {
            return served;
        }
        served.contentType = "image/svg+xml; charset=utf-8";
        served.status = 200;
        return served;
    }
    if (type == "text/css") {
        std::string_view css = part.bytes;
        if (css.size() >= 3 && css.substr(0, 3) == "\xEF\xBB\xBF") {
            css.remove_prefix(3);
        }
        served.body = sanitizer.Css(css, part.path);
        served.contentType = "text/css; charset=utf-8";
        served.status = 200;
        return served;
    }
    if (const char* image = RasterImageType(type)) {
        served.contentType = image;
    } else if (const char* font = FontType(type)) {
        served.contentType = font;
    } else {
        return served;
    }
    served.body = std::move(part.bytes);
    served.status = 200;
    return served;
}

}  // namespace leanbook::core
