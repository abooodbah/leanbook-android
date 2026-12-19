#include "core/Paths.h"

#include <vector>

namespace leanbook::core::detail {
namespace {

int HexValue(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }
    if (character >= 'a' && character <= 'f') {
        return character - 'a' + 10;
    }
    if (character >= 'A' && character <= 'F') {
        return character - 'A' + 10;
    }
    return -1;
}

std::optional<std::string> PercentDecode(std::string_view text) {
    std::string output;
    output.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] != '%') {
            output.push_back(text[index]);
            continue;
        }
        if (index + 2 >= text.size()) {
            return std::nullopt;
        }
        const int high = HexValue(text[index + 1]);
        const int low = HexValue(text[index + 2]);
        if (high < 0 || low < 0) {
            return std::nullopt;
        }
        output.push_back(static_cast<char>(high * 16 + low));
        index += 2;
    }
    return output;
}

}  // namespace

bool HasScheme(std::string_view href) {
    // RFC 3986: ALPHA *( ALPHA / DIGIT / "+" / "-" / "." ) ":"
    if (href.empty()) {
        return false;
    }
    const auto alpha = [](char character) {
        return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
    };
    if (!alpha(href[0])) {
        return false;
    }
    for (std::size_t index = 1; index < href.size(); ++index) {
        const char character = href[index];
        if (character == ':') {
            return true;
        }
        if (!alpha(character) && !(character >= '0' && character <= '9') && character != '+' &&
            character != '-' && character != '.') {
            return false;
        }
    }
    return false;
}

std::string_view DirectoryOf(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string_view() : path.substr(0, slash + 1);
}

std::optional<Href> ResolveHref(std::string_view base, std::string_view href) {
    // Attribute values may carry surrounding white space.
    while (!href.empty() && (href.front() == ' ' || href.front() == '\t' || href.front() == '\n' ||
                             href.front() == '\r')) {
        href.remove_prefix(1);
    }
    while (!href.empty() && (href.back() == ' ' || href.back() == '\t' || href.back() == '\n' ||
                             href.back() == '\r')) {
        href.remove_suffix(1);
    }
    if (HasScheme(href) || href.substr(0, 2) == "//") {
        return std::nullopt;
    }
    Href result;
    const std::size_t hash = href.find('#');
    if (hash != std::string_view::npos) {
        const std::optional<std::string> fragment = PercentDecode(href.substr(hash + 1));
        if (!fragment) {
            return std::nullopt;
        }
        result.fragment = *fragment;
        href = href.substr(0, hash);
    }
    href = href.substr(0, href.find('?'));
    if (href.empty()) {
        result.path = std::string(base);
        return result;
    }

    std::vector<std::string> segments;
    std::string_view rest = href;
    if (rest.front() == '/') {
        rest.remove_prefix(1);
    } else {
        std::string_view directory = DirectoryOf(base);
        while (!directory.empty()) {
            const std::size_t slash = directory.find('/');
            const std::string_view segment = directory.substr(0, slash);
            if (!segment.empty()) {
                segments.emplace_back(segment);
            }
            directory = slash == std::string_view::npos ? std::string_view() : directory.substr(slash + 1);
        }
    }
    // A reference to a folder names no file.
    if (rest.empty() || rest.back() == '/') {
        return std::nullopt;
    }
    while (!rest.empty()) {
        const std::size_t slash = rest.find('/');
        const std::optional<std::string> segment = PercentDecode(rest.substr(0, slash));
        if (!segment || segment->find('/') != std::string::npos ||
            segment->find('\0') != std::string::npos || segment->find('\\') != std::string::npos) {
            return std::nullopt;
        }
        if (*segment == "..") {
            if (segments.empty()) {
                return std::nullopt;  // climbs out of the archive
            }
            segments.pop_back();
        } else if (!segment->empty() && *segment != ".") {
            segments.push_back(*segment);
        }
        rest = slash == std::string_view::npos ? std::string_view() : rest.substr(slash + 1);
    }
    if (segments.empty()) {
        return std::nullopt;
    }
    for (std::size_t index = 0; index < segments.size(); ++index) {
        if (index != 0) {
            result.path.push_back('/');
        }
        result.path += segments[index];
    }
    return result;
}

std::string EncodePathForUrl(std::string_view path) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string output;
    output.reserve(path.size() + path.size() / 4);
    for (const char character : path) {
        const auto byte = static_cast<unsigned char>(character);
        const bool plain = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
                           (byte >= '0' && byte <= '9') || byte == '-' || byte == '.' ||
                           byte == '_' || byte == '~' || byte == '/';
        if (plain) {
            output.push_back(character);
        } else {
            output.push_back('%');
            output.push_back(kHex[byte >> 4]);
            output.push_back(kHex[byte & 0xF]);
        }
    }
    return output;
}

std::optional<std::string> DecodeUrlPath(std::string_view path) {
    std::optional<std::string> decoded = PercentDecode(path);
    if (!decoded || decoded->find('\0') != std::string::npos ||
        decoded->find('\\') != std::string::npos) {
        return std::nullopt;
    }
    return decoded;
}

}  // namespace leanbook::core::detail
