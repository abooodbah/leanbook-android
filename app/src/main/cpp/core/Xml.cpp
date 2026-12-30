#include "core/Xml.h"

#include <cstdint>
#include <cstring>
#include <unordered_set>
#include <utility>

#include "core/Entities.h"

namespace leanbook::core::detail {
namespace {

struct UriEntry {
    const char* uri;
    Ns ns;
};

constexpr UriEntry kNamespaces[] = {
    {"urn:oasis:names:tc:opendocument:xmlns:container", Ns::Container},
    {"http://www.idpf.org/2007/opf", Ns::Opf},
    {"http://purl.org/dc/elements/1.1/", Ns::Dc},
    {"http://www.w3.org/1999/xhtml", Ns::Xhtml},
    {"http://www.idpf.org/2007/ops", Ns::Ops},
    {"http://www.daisy.org/z3986/2005/ncx/", Ns::Ncx},
    {"http://www.w3.org/2001/04/xmlenc#", Ns::Enc},
    {"http://www.w3.org/2000/svg", Ns::Svg},
    {"http://www.w3.org/1999/xlink", Ns::Xlink},
    {"http://www.w3.org/XML/1998/namespace", Ns::Xml},
    {"http://www.w3.org/1998/Math/MathML", Ns::MathMl},
};

constexpr std::uint32_t kReplacement = 0xFFFD;

bool StartsWithIgnoringCase(std::string_view text, std::string_view word) {
    if (text.size() < word.size()) {
        return false;
    }
    for (std::size_t index = 0; index < word.size(); ++index) {
        char character = text[index];
        if (character >= 'a' && character <= 'z') {
            character = static_cast<char>(character - 'a' + 'A');
        }
        char expected = word[index];
        if (expected >= 'a' && expected <= 'z') {
            expected = static_cast<char>(expected - 'a' + 'A');
        }
        if (character != expected) {
            return false;
        }
    }
    return true;
}

std::string DecodeUtf16(std::string_view bytes, bool bigEndian) {
    std::string output;
    output.reserve(bytes.size());
    const auto unit = [&](std::size_t index) -> std::uint32_t {
        const auto first = static_cast<unsigned char>(bytes[index]);
        const auto second = static_cast<unsigned char>(bytes[index + 1]);
        return bigEndian ? (first << 8) | second : (second << 8) | first;
    };
    for (std::size_t index = 0; index + 1 < bytes.size(); index += 2) {
        std::uint32_t value = unit(index);
        if (value >= 0xD800 && value <= 0xDBFF) {
            if (index + 3 < bytes.size()) {
                const std::uint32_t low = unit(index + 2);
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    value = 0x10000 + ((value - 0xD800) << 10) + (low - 0xDC00);
                    index += 2;
                } else {
                    value = kReplacement;
                }
            } else {
                value = kReplacement;
            }
        } else if (value >= 0xDC00 && value <= 0xDFFF) {
            value = kReplacement;
        }
        AppendUtf8(output, value);
    }
    return output;
}

// windows-1252's characters in 0x80 to 0x9F; ISO-8859-1 has control
// characters there, which no book means, so both use this table.
constexpr std::uint16_t kWindows1252High[32] = {
    0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
    0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD, 0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
    0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178};

std::string DecodeLatin1(std::string_view bytes) {
    std::string output;
    output.reserve(bytes.size() + bytes.size() / 4);
    for (const char character : bytes) {
        const auto byte = static_cast<unsigned char>(character);
        if (byte < 0x80) {
            output.push_back(character);
        } else if (byte < 0xA0) {
            AppendUtf8(output, kWindows1252High[byte - 0x80]);
        } else {
            AppendUtf8(output, byte);
        }
    }
    return output;
}

// The encoding an ASCII-compatible XML declaration names, lowercased.
std::string DeclaredEncoding(std::string_view source) {
    if (source.substr(0, 5) != "<?xml") {
        return {};
    }
    const std::size_t end = source.find("?>");
    const std::string_view declaration = source.substr(0, end);
    const std::size_t key = declaration.find("encoding");
    if (key == std::string_view::npos) {
        return {};
    }
    std::size_t position = declaration.find_first_of("\"'", key);
    if (position == std::string_view::npos) {
        return {};
    }
    const char quote = declaration[position];
    const std::size_t close = declaration.find(quote, position + 1);
    if (close == std::string_view::npos) {
        return {};
    }
    std::string name(declaration.substr(position + 1, close - position - 1));
    for (char& character : name) {
        if (character >= 'A' && character <= 'Z') {
            character = static_cast<char>(character - 'A' + 'a');
        }
    }
    return name;
}

// How many bytes from index on are ASCII, eight at a time.
std::size_t AsciiRun(std::string_view bytes, std::size_t index) {
    const std::size_t start = index;
    while (index + sizeof(std::uint64_t) <= bytes.size()) {
        std::uint64_t word = 0;
        std::memcpy(&word, bytes.data() + index, sizeof(word));
        if ((word & 0x8080808080808080u) != 0) {
            break;
        }
        index += sizeof(word);
    }
    while (index < bytes.size() && static_cast<unsigned char>(bytes[index]) < 0x80) {
        ++index;
    }
    return index - start;
}

// Keeps valid UTF-8 and replaces anything else with U+FFFD.
std::string RepairUtf8(std::string_view bytes) {
    std::string output;
    output.reserve(bytes.size());
    std::size_t index = 0;
    while (index < bytes.size()) {
        const std::size_t ascii = AsciiRun(bytes, index);
        if (ascii > 0) {
            output.append(bytes.substr(index, ascii));
            index += ascii;
            continue;
        }
        const auto lead = static_cast<unsigned char>(bytes[index]);
        std::size_t length = 0;
        std::uint32_t value = 0;
        std::uint32_t minimum = 0;
        if (lead >= 0xC2 && lead <= 0xDF) {
            length = 2;
            value = lead & 0x1F;
            minimum = 0x80;
        } else if (lead >= 0xE0 && lead <= 0xEF) {
            length = 3;
            value = lead & 0x0F;
            minimum = 0x800;
        } else if (lead >= 0xF0 && lead <= 0xF4) {
            length = 4;
            value = lead & 0x07;
            minimum = 0x10000;
        }
        bool valid = length != 0 && index + length <= bytes.size();
        for (std::size_t offset = 1; valid && offset < length; ++offset) {
            const auto next = static_cast<unsigned char>(bytes[index + offset]);
            valid = (next & 0xC0) == 0x80;
            value = (value << 6) | (next & 0x3F);
        }
        valid = valid && value >= minimum && value <= 0x10FFFF && !(value >= 0xD800 && value <= 0xDFFF);
        if (valid) {
            output.append(bytes.substr(index, length));
            index += length;
        } else {
            AppendUtf8(output, kReplacement);
            ++index;
        }
    }
    return output;
}

bool IsNameStart(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
}

bool IsNameCharacter(char character) {
    return IsNameStart(character) || (character >= '0' && character <= '9');
}

// Rewrites HTML named references as numeric ones outside markup that is not
// content. Unknown names are left as they are.
std::string MapHtmlEntities(const std::string& source) {
    if (source.find('&') == std::string::npos) {
        return source;
    }
    std::string output;
    output.reserve(source.size() + source.size() / 16);
    std::size_t index = 0;
    const auto skipTo = [&](std::size_t from, std::string_view end) {
        const std::size_t found = source.find(end, from);
        const std::size_t stop = found == std::string::npos ? source.size() : found + end.size();
        output.append(source, index, stop - index);
        index = stop;
    };
    while (index < source.size()) {
        const char character = source[index];
        if (character == '<') {
            const std::string_view rest(source.data() + index, source.size() - index);
            if (rest.substr(0, 4) == "<!--") {
                skipTo(index + 4, "-->");
                continue;
            }
            if (rest.substr(0, 9) == "<![CDATA[") {
                skipTo(index + 9, "]]>");
                continue;
            }
            if (rest.substr(0, 2) == "<?") {
                skipTo(index + 2, "?>");
                continue;
            }
            if (StartsWithIgnoringCase(rest, "<!DOCTYPE")) {
                // Up to the '>' that is not inside an internal subset.
                std::size_t position = index + 9;
                int bracket = 0;
                while (position < source.size()) {
                    const char current = source[position];
                    if (current == '[') {
                        ++bracket;
                    } else if (current == ']' && bracket > 0) {
                        --bracket;
                    } else if (current == '>' && bracket == 0) {
                        break;
                    }
                    ++position;
                }
                const std::size_t stop = position < source.size() ? position + 1 : source.size();
                output.append(source, index, stop - index);
                index = stop;
                continue;
            }
        }
        if (character == '&' && index + 1 < source.size() && IsNameStart(source[index + 1])) {
            std::size_t end = index + 1;
            while (end < source.size() && end - index <= 32 && IsNameCharacter(source[end])) {
                ++end;
            }
            if (end < source.size() && source[end] == ';') {
                const std::string_view name(source.data() + index + 1, end - index - 1);
                if (const std::uint32_t codePoint = HtmlEntityCodePoint(name)) {
                    static constexpr char kHex[] = "0123456789ABCDEF";
                    output += "&#x";
                    bool started = false;
                    for (int shift = 20; shift >= 0; shift -= 4) {
                        const unsigned digit = (codePoint >> shift) & 0xF;
                        if (digit != 0 || started || shift == 0) {
                            output.push_back(kHex[digit]);
                            started = true;
                        }
                    }
                    output.push_back(';');
                    index = end + 1;
                    continue;
                }
            }
        }
        // On to the next character that can start any of the above.
        std::size_t next = index + 1;
        while (next < source.size() && source[next] != '<' && source[next] != '&') {
            ++next;
        }
        output.append(source, index, next - index);
        index = next;
    }
    return output;
}

// Duplicate attributes make XML ill-formed; pugixml accepts them, browsers
// do not.
bool HasDuplicateAttributes(pugi::xml_node element) {
    std::size_t count = 0;
    for (pugi::xml_attribute attribute = element.first_attribute(); attribute;
         attribute = attribute.next_attribute()) {
        ++count;
    }
    if (count < 2) {
        return false;
    }
    if (count <= 32) {
        for (pugi::xml_attribute left = element.first_attribute(); left;
             left = left.next_attribute()) {
            for (pugi::xml_attribute right = left.next_attribute(); right;
                 right = right.next_attribute()) {
                if (std::strcmp(left.name(), right.name()) == 0) {
                    return true;
                }
            }
        }
        return false;
    }
    std::unordered_set<std::string_view> names;
    names.reserve(count);
    for (pugi::xml_attribute attribute = element.first_attribute(); attribute;
         attribute = attribute.next_attribute()) {
        if (!names.insert(attribute.name()).second) {
            return true;
        }
    }
    return false;
}

enum class Structure { Fine, TooDeep, DuplicateAttribute };

// Counts element nesting only, iteratively, so a deep file cannot exhaust
// the stack here.
Structure CheckStructure(const pugi::xml_document& document, std::uint32_t maximum) {
    pugi::xml_node node = document.first_child();
    std::uint32_t depth = node ? 1 : 0;
    while (node) {
        if (node.type() == pugi::node_element) {
            if (depth > maximum) {
                return Structure::TooDeep;
            }
            if (HasDuplicateAttributes(node)) {
                return Structure::DuplicateAttribute;
            }
        }
        if (node.first_child()) {
            node = node.first_child();
            ++depth;
            continue;
        }
        while (node && !node.next_sibling()) {
            node = node.parent();
            --depth;
            if (node == document) {
                return Structure::Fine;
            }
        }
        if (node) {
            node = node.next_sibling();
        }
    }
    return Structure::Fine;
}

}  // namespace

void AppendUtf8(std::string& output, std::uint32_t codePoint) {
    if (codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF)) {
        codePoint = kReplacement;
    }
    if (codePoint < 0x80) {
        output.push_back(static_cast<char>(codePoint));
    } else if (codePoint < 0x800) {
        output.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else if (codePoint < 0x10000) {
        output.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else {
        output.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    }
}

void PrepareXmlSource(std::string& source) {
    const std::string_view bytes(source);
    std::string decoded;
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF &&
        static_cast<unsigned char>(bytes[1]) == 0xFE) {
        decoded = DecodeUtf16(bytes.substr(2), false);
    } else if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFE &&
               static_cast<unsigned char>(bytes[1]) == 0xFF) {
        decoded = DecodeUtf16(bytes.substr(2), true);
    } else if (bytes.size() >= 4 && bytes[0] == '<' && bytes[1] == '\0' && bytes[3] == '\0') {
        decoded = DecodeUtf16(bytes, false);
    } else if (bytes.size() >= 4 && bytes[0] == '\0' && bytes[1] == '<' && bytes[2] == '\0') {
        decoded = DecodeUtf16(bytes, true);
    } else {
        std::string_view body = bytes;
        if (body.size() >= 3 && static_cast<unsigned char>(body[0]) == 0xEF &&
            static_cast<unsigned char>(body[1]) == 0xBB && static_cast<unsigned char>(body[2]) == 0xBF) {
            body.remove_prefix(3);
        }
        const std::string declared = DeclaredEncoding(body);
        if (declared == "iso-8859-1" || declared == "latin1" || declared == "latin-1" ||
            declared == "windows-1252" || declared == "cp1252" || declared == "iso_8859-1") {
            decoded = DecodeLatin1(body);
        } else {
            decoded = RepairUtf8(body);
        }
    }
    // UTF-16 input may hold a second byte order mark.
    if (decoded.size() >= 3 && static_cast<unsigned char>(decoded[0]) == 0xEF &&
        static_cast<unsigned char>(decoded[1]) == 0xBB && static_cast<unsigned char>(decoded[2]) == 0xBF) {
        decoded.erase(0, 3);
    }
    source = MapHtmlEntities(decoded);
}

Ns NamespaceFromUri(std::string_view uri) {
    for (const UriEntry& entry : kNamespaces) {
        if (uri == entry.uri) {
            return entry.ns;
        }
    }
    return Ns::Other;
}

void NsScope::Push(pugi::xml_node element) {
    for (pugi::xml_attribute attribute = element.first_attribute(); attribute;
         attribute = attribute.next_attribute()) {
        const char* name = attribute.name();
        if (std::strncmp(name, "xmlns", 5) != 0) {
            continue;
        }
        if (name[5] == '\0') {
            bindings_.push_back({"", 0, attribute.value()[0] == '\0' ? Ns::None
                                                                     : NamespaceFromUri(attribute.value())});
        } else if (name[5] == ':') {
            const std::size_t length = std::strlen(name + 6);
            const Ns ns = attribute.value()[0] == '\0' ? Ns::None : NamespaceFromUri(attribute.value());
            bindings_.push_back({name + 6, length, ns});
        }
    }
}

Ns NsScope::Lookup(const char* prefix, std::size_t length) const {
    for (auto binding = bindings_.rbegin(); binding != bindings_.rend(); ++binding) {
        if (binding->length == length && std::memcmp(binding->prefix, prefix, length) == 0) {
            return binding->ns;
        }
    }
    if (length == 3 && std::memcmp(prefix, "xml", 3) == 0) {
        return Ns::Xml;
    }
    return length == 0 ? Ns::None : Ns::Other;
}

QName NsScope::Element(pugi::xml_node element) const {
    const char* name = element.name();
    const char* colon = std::strchr(name, ':');
    if (colon == nullptr) {
        return {Lookup("", 0), name};
    }
    return {Lookup(name, static_cast<std::size_t>(colon - name)), colon + 1};
}

QName NsScope::Attribute(pugi::xml_attribute attribute) const {
    const char* name = attribute.name();
    const char* colon = std::strchr(name, ':');
    if (colon == nullptr) {
        return {Ns::None, name};
    }
    return {Lookup(name, static_cast<std::size_t>(colon - name)), colon + 1};
}

// parse_doctype keeps a DOCTYPE as a node instead of failing; pugixml never
// loads an external DTD and never expands a declared entity.
constexpr unsigned kParseOptions = pugi::parse_cdata | pugi::parse_escapes |
                                   pugi::parse_wconv_attribute | pugi::parse_eol |
                                   pugi::parse_ws_pcdata | pugi::parse_declaration |
                                   pugi::parse_doctype;

bool ParseXmlPart(XmlPart& part, const Limits& limits, Failure& failure) {
    PrepareXmlSource(part.source);
    const pugi::xml_parse_result parsed = part.document.load_buffer_inplace(
        part.source.data(), part.source.size(), kParseOptions, pugi::encoding_utf8);
    if (!parsed || !part.document.document_element()) {
        FailMalformedXml(failure);
        return false;
    }
    switch (CheckStructure(part.document, limits.maximumXmlDepth)) {
        case Structure::Fine:
            break;
        case Structure::TooDeep:
            failure.Set("xml-too-deep", "This book's XML is nested more deeply than LeanBook allows.");
            return false;
        case Structure::DuplicateAttribute:
            FailMalformedXml(failure);
            return false;
    }
    return true;
}

bool ParseXmlPartial(XmlPart& part, const Limits& limits, bool* complete) {
    PrepareXmlSource(part.source);
    // On an error pugixml keeps the nodes it read before it.
    const pugi::xml_parse_result parsed = part.document.load_buffer_inplace(
        part.source.data(), part.source.size(), kParseOptions, pugi::encoding_utf8);
    *complete = parsed && CheckStructure(part.document, limits.maximumXmlDepth) == Structure::Fine;
    return static_cast<bool>(part.document.document_element());
}

pugi::xml_attribute FindAttribute(const NsScope& scope, pugi::xml_node element, Ns ns,
                                  const char* local) {
    for (pugi::xml_attribute attribute = element.first_attribute(); attribute;
         attribute = attribute.next_attribute()) {
        if (scope.Attribute(attribute).Is(ns, local)) {
            return attribute;
        }
    }
    return {};
}

std::string CollapsedText(pugi::xml_node element, std::size_t limit) {
    std::string output;
    bool pendingSpace = false;
    const auto append = [&](const char* text) {
        for (const char* cursor = text; *cursor != '\0' && output.size() < limit; ++cursor) {
            const char character = *cursor;
            if (character == ' ' || character == '\n' || character == '\r' || character == '\t') {
                pendingSpace = !output.empty();
                continue;
            }
            if (pendingSpace) {
                output.push_back(' ');
                pendingSpace = false;
            }
            output.push_back(character);
        }
    };
    // Iterative, so a deep element cannot exhaust the stack.
    pugi::xml_node node = element.first_child();
    while (node && output.size() < limit) {
        if (node.type() == pugi::node_pcdata || node.type() == pugi::node_cdata) {
            append(node.value());
        }
        if (node.type() == pugi::node_element && node.first_child()) {
            node = node.first_child();
            continue;
        }
        while (node && node != element && !node.next_sibling()) {
            node = node.parent();
        }
        if (!node || node == element) {
            break;
        }
        node = node.next_sibling();
    }
    // Never end inside a UTF-8 sequence.
    if (output.size() >= limit) {
        output.resize(limit);
        std::size_t start = output.size();
        while (start > 0 && (static_cast<unsigned char>(output[start - 1]) & 0xC0) == 0x80) {
            --start;
        }
        if (start > 0) {
            const auto lead = static_cast<unsigned char>(output[start - 1]);
            const std::size_t length = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
            if (start - 1 + length > output.size()) {
                output.resize(start - 1);
            }
        }
    }
    return output;
}

}  // namespace leanbook::core::detail
