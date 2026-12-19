#include "core/Find.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <utility>

#include "core/Json.h"
#include "core/Serve.h"
#include "core/Xml.h"
#include "pugixml.hpp"

namespace leanbook::core {
namespace {

// Decodes UTF-8, one U+FFFD for each byte that does not start a valid
// sequence.
template <typename Visit>
void ForEachCodePoint(std::string_view text, Visit&& visit) {
    std::size_t index = 0;
    while (index < text.size()) {
        const auto lead = static_cast<unsigned char>(text[index]);
        std::size_t length = 0;
        char32_t value = 0;
        char32_t minimum = 0;
        if (lead < 0x80) {
            visit(static_cast<char32_t>(lead));
            ++index;
            continue;
        }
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
        bool valid = length != 0 && index + length <= text.size();
        for (std::size_t next = 1; valid && next < length; ++next) {
            const auto byte = static_cast<unsigned char>(text[index + next]);
            valid = (byte & 0xC0) == 0x80;
            value = (value << 6) | (byte & 0x3F);
        }
        if (valid && value >= minimum && value <= 0x10FFFF && (value < 0xD800 || value > 0xDFFF)) {
            visit(value);
            index += length;
        } else {
            visit(static_cast<char32_t>(0xFFFD));
            ++index;
        }
    }
}

std::string ToUtf8(std::u32string_view text) {
    std::string output;
    output.reserve(text.size());
    for (const char32_t character : text) {
        detail::AppendUtf8(output, static_cast<std::uint32_t>(character));
    }
    return output;
}

// A chapter's text as the reader shows it (display) and as Find compares it
// (folded), the same length, so a match in one is the same span in the
// other.
struct ChapterText {
    std::u32string display;
    std::u32string folded;

    void Add(std::string_view text) {
        ForEachCodePoint(text, [this](char32_t character) {
            const char32_t value = FoldForFind(character);
            if (value == 0) {
                return;
            }
            if (value == U' ') {
                if (!folded.empty() && folded.back() == U' ') {
                    return;
                }
                display.push_back(U' ');
            } else {
                display.push_back(character);
            }
            folded.push_back(value);
        });
    }
};

// The local name of an element, without a prefix, in ASCII lower case.
std::string LocalName(pugi::xml_node element) {
    const char* name = element.name();
    const char* colon = std::strrchr(name, ':');
    std::string local = colon ? colon + 1 : name;
    for (char& character : local) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return local;
}

// The served chapter's body text, walked without recursion.
bool ReadChapterText(const std::string& served, ChapterText& text) {
    pugi::xml_document document;
    if (!document.load_buffer(served.data(), served.size(), pugi::parse_default | pugi::parse_ws_pcdata,
                              pugi::encoding_utf8)) {
        return false;
    }
    const pugi::xml_node body = document.document_element().child("body");
    if (!body) {
        return false;
    }
    pugi::xml_node node = body.first_child();
    while (node) {
        if (node.type() == pugi::node_pcdata || node.type() == pugi::node_cdata) {
            const std::string parent = LocalName(node.parent());
            if (parent != "style" && parent != "script" && parent != "title") {
                text.Add(node.value());
            }
        }
        if (node.first_child()) {
            node = node.first_child();
            continue;
        }
        while (node && node != body && !node.next_sibling()) {
            node = node.parent();
        }
        if (!node || node == body) {
            break;
        }
        node = node.next_sibling();
    }
    return true;
}

std::string Context(const std::u32string& display, std::size_t start, std::size_t end, bool cutStart,
                    bool cutEnd) {
    std::string output;
    if (cutStart) {
        output += "\xE2\x80\xA6";
    }
    output += ToUtf8(std::u32string_view(display).substr(start, end - start));
    if (cutEnd) {
        output += "\xE2\x80\xA6";
    }
    return output;
}

std::u32string FoldQuery(std::string_view query) {
    ChapterText text;
    text.Add(query);
    std::u32string folded = std::move(text.folded);
    if (!folded.empty() && folded.front() == U' ') {
        folded.erase(0, 1);
    }
    if (!folded.empty() && folded.back() == U' ') {
        folded.pop_back();
    }
    return folded;
}

}  // namespace

char32_t FoldForFind(char32_t c) {
    switch (c) {
        case 0x09: case 0x0A: case 0x0C: case 0x0D: case 0x20: case 0xA0: case 0x1680:
        case 0x2028: case 0x2029: case 0x202F: case 0x205F: case 0x3000:
            return U' ';
        case 0xAD: case 0x200B: case 0x2060: case 0xFEFF:
            return 0;
        case 0x2018: case 0x2019: case 0x201B: case 0x2032: case 0x02BC:
            return U'\'';
        case 0x201C: case 0x201D: case 0x201F: case 0x2033:
            return U'"';
        case 0x178:
            return 0xFF;
        case 0x386:
            return 0x3AC;
        case 0x38C:
            return 0x3CC;
        case 0x3C2:
            return 0x3C3;
        default:
            break;
    }
    if (c >= 0x2000 && c <= 0x200A) {
        return U' ';
    }
    if ((c >= U'A' && c <= U'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) {
        return c + 32;
    }
    if ((c >= 0x100 && c <= 0x12F) || (c >= 0x132 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) {
        return (c % 2 == 0) ? c + 1 : c;
    }
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) {
        return (c % 2 == 1) ? c + 1 : c;
    }
    if (c >= 0x388 && c <= 0x38A) {
        return c + 37;
    }
    if (c == 0x38E || c == 0x38F) {
        return c + 63;
    }
    if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2) {
        return c + 32;
    }
    if (c >= 0x400 && c <= 0x40F) {
        return c + 80;
    }
    if (c >= 0x410 && c <= 0x42F) {
        return c + 32;
    }
    return c;
}

std::string FoldQueryForFind(std::string_view query) {
    return ToUtf8(FoldQuery(query));
}

FindResult FindInBook(Book& book, std::string_view query, std::size_t maximumResults) {
    FindResult result;
    if (query.size() > kMaximumFindQueryBytes) {
        return result;
    }
    const std::u32string folded = FoldQuery(query);
    if (folded.empty() || folded.size() > kMaximumFindQueryCharacters) {
        return result;
    }
    result.ok = true;
    const std::vector<SpineItem>& spine = book.Info().spine;
    for (std::size_t index = 0; index < spine.size() && !result.truncated; ++index) {
        if (spine[index].missing) {
            continue;
        }
        // One chapter at a time: its text is dropped before the next is read.
        const ServedPart served = ServePart(book, spine[index].path, "/find/");
        if (served.status != 200 || served.contentType.rfind("application/xhtml+xml", 0) != 0) {
            continue;
        }
        ChapterText text;
        if (!ReadChapterText(served.body, text)) {
            continue;
        }
        std::size_t ordinal = 0;
        std::size_t position = text.folded.find(folded);
        while (position != std::u32string::npos) {
            if (result.matches.size() >= maximumResults) {
                result.truncated = true;
                break;
            }
            const std::size_t end = position + folded.size();
            const std::size_t contextStart =
                position > kFindContextCharacters ? position - kFindContextCharacters : 0;
            const std::size_t contextEnd = std::min(text.display.size(), end + kFindContextCharacters);
            FindMatch match;
            match.spineIndex = static_cast<int>(index);
            match.ordinal = ordinal++;
            match.before = Context(text.display, contextStart, position, contextStart > 0, false);
            match.match = ToUtf8(std::u32string_view(text.display).substr(position, folded.size()));
            match.after = Context(text.display, end, contextEnd, false, contextEnd < text.display.size());
            result.matches.push_back(std::move(match));
            position = text.folded.find(folded, end);
        }
        if (ordinal > 0) {
            ++result.chapters;
        }
    }
    return result;
}

std::string FindResultToJson(const FindResult& result, unsigned id) {
    std::string json = "{\"type\":\"findResults\",\"id\":" + std::to_string(id) +
                       ",\"ok\":" + (result.ok ? "true" : "false") +
                       ",\"truncated\":" + (result.truncated ? "true" : "false") +
                       ",\"chapters\":" + std::to_string(result.chapters) + ",\"results\":[";
    bool first = true;
    for (const FindMatch& match : result.matches) {
        json += first ? "{" : ",{";
        first = false;
        json += "\"spine\":" + std::to_string(match.spineIndex) + ",\"ordinal\":" + std::to_string(match.ordinal);
        json += ",\"before\":\"";
        AppendJsonString(json, match.before);
        json += "\",\"match\":\"";
        AppendJsonString(json, match.match);
        json += "\",\"after\":\"";
        AppendJsonString(json, match.after);
        json += "\"}";
    }
    json += "]}";
    return json;
}

}  // namespace leanbook::core
