#pragma once

// The request rules both hosts apply, free of platform headers so
// tests/hosts/HostLogicTests.cpp checks them on every system (docs/SPEC.md
// section 3).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace leanbook::host_rules {

// The Windows and Linux app origins. Each host passes its own.
constexpr std::string_view kWindowsOrigin = "https://app.leanbook.invalid/";
constexpr std::string_view kLinuxOrigin = "leanbook://app/";
constexpr std::string_view kReaderPage = "reader.html";
constexpr std::string_view kBookPrefix = "book/";
constexpr std::size_t kMaximumUrlBytes = 4096;

inline char LowerAscii(char character) {
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a')
                                                : character;
}

inline bool StartsWithIgnoringCase(std::string_view value, std::string_view prefix) {
    if (value.size() < prefix.size()) {
        return false;
    }
    for (std::size_t index = 0; index < prefix.size(); ++index) {
        if (LowerAscii(value[index]) != LowerAscii(prefix[index])) {
            return false;
        }
    }
    return true;
}

// The path after the origin, without query or fragment, or nothing when the
// URL is not on the origin.
inline std::optional<std::string> PathOnOrigin(std::string_view url, std::string_view origin) {
    if (url.size() > kMaximumUrlBytes || !StartsWithIgnoringCase(url, origin)) {
        return std::nullopt;
    }
    std::string_view path = url.substr(origin.size());
    path = path.substr(0, path.find_first_of("?#"));
    return std::string(path);
}

// The asset file a reader URL names, or an empty string when it names none.
// Only letters, digits, '.', '_', '-' and '/' are allowed, with no empty,
// "." or ".." segment, and nothing under book/.
inline std::string AssetPath(std::string_view url, std::string_view origin) {
    const std::optional<std::string> found = PathOnOrigin(url, origin);
    if (!found || found->empty() || found->size() > 256 ||
        StartsWithIgnoringCase(*found, kBookPrefix)) {
        return {};
    }
    const std::string& path = *found;
    for (const char character : path) {
        const bool allowed = (character >= 'a' && character <= 'z') ||
                             (character >= 'A' && character <= 'Z') ||
                             (character >= '0' && character <= '9') || character == '.' ||
                             character == '_' || character == '-' || character == '/';
        if (!allowed) {
            return {};
        }
    }
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::string_view segment = std::string_view(path).substr(
            start, slash == std::string::npos ? std::string::npos : slash - start);
        if (segment.empty() || segment == "." || segment == "..") {
            return {};
        }
        if (slash == std::string::npos) {
            break;
        }
        start = slash + 1;
    }
    return path;
}

// The content type of a reader asset, or nullptr for a type the reader never
// loads, which the host refuses.
inline const char* AssetContentType(std::string_view path) {
    struct Type {
        std::string_view suffix;
        const char* type;
    };
    static constexpr Type kTypes[] = {
        {".html", "text/html; charset=utf-8"},
        {".css", "text/css; charset=utf-8"},
        {".js", "text/javascript; charset=utf-8"},
        {".woff2", "font/woff2"},
        {".svg", "image/svg+xml"},
        {".png", "image/png"},
    };
    for (const Type& entry : kTypes) {
        if (path.size() > entry.suffix.size() &&
            path.substr(path.size() - entry.suffix.size()) == entry.suffix) {
            return entry.type;
        }
    }
    return nullptr;
}

// Whether a navigation may proceed: the reader page on the app origin, with
// no query or with one of the four language queries; a chapter of a book
// (the chapter frame's own navigation, under book/); and about:blank (an
// empty frame before its chapter loads).
inline bool IsAllowedNavigation(std::string_view url, std::string_view origin) {
    if (url == "about:blank") {
        return true;
    }
    if (url.size() > kMaximumUrlBytes || !StartsWithIgnoringCase(url, origin)) {
        return false;
    }
    const std::string_view rest = url.substr(origin.size());
    if (rest.substr(0, kBookPrefix.size()) == kBookPrefix) {
        return true;
    }
    if (rest.substr(0, kReaderPage.size()) != kReaderPage) {
        return false;
    }
    const std::string_view query = rest.substr(kReaderPage.size());
    return query.empty() || query == "?lang=en" || query == "?lang=zh-CN" ||
           query == "?lang=ja" || query == "?lang=ru";
}

// Whether a request may be answered at all: only URLs on the app origin.
// Everything else is refused without touching the network.
inline bool IsAppRequest(std::string_view url, std::string_view origin) {
    return url.size() <= kMaximumUrlBytes && StartsWithIgnoringCase(url, origin);
}

// The Linux request guard, which runs in WebKit's web process, lets a page
// request only the app origin, a blob of the app origin, data: and about:
// URLs. Every other request is stopped before it is sent (docs/SPEC.md
// section 3).
inline bool IsGuardedRequestAllowed(std::string_view url) {
    if (url.size() > kMaximumUrlBytes) {
        return false;
    }
    const bool appBlob =
        StartsWithIgnoringCase(url, "blob:") && StartsWithIgnoringCase(url.substr(5), kLinuxOrigin);
    return StartsWithIgnoringCase(url, kLinuxOrigin) || appBlob ||
           StartsWithIgnoringCase(url, "data:") || StartsWithIgnoringCase(url, "about:");
}

// The line a host prints for a refused request in test mode, with control
// characters replaced so one request is always one line.
inline std::string BlockedLine(std::string_view url) {
    std::string line = "LEANBOOK_BLOCKED ";
    for (const char character : url.substr(0, 512)) {
        const auto byte = static_cast<unsigned char>(character);
        line.push_back(byte < 0x20 || byte == 0x7F ? '?' : character);
    }
    line.push_back('\n');
    return line;
}

// Whether a file a user drops or names is one LeanBook opens: its name ends
// in .epub, in any letter case.
inline bool IsBookFileName(std::string_view name) {
    constexpr std::string_view kSuffix = ".epub";
    if (name.size() <= kSuffix.size()) {
        return false;
    }
    const std::string_view end = name.substr(name.size() - kSuffix.size());
    return StartsWithIgnoringCase(end, kSuffix);
}

// The line a test run prints when the reader shows a chapter: its index in
// the spine and what chose it. Only the causes the reader sends are printed,
// so the page cannot add other text to the output.
inline std::optional<std::string> ChapterLine(std::uint64_t index, std::string_view cause) {
    constexpr std::string_view kCauses[] = {"open", "next", "previous", "contents", "link",
                                            "back", "tab",  "place",    "find", "bookmark"};
    for (const std::string_view known : kCauses) {
        if (cause == known) {
            return "LEANBOOK_CHAPTER " + std::to_string(index) + " " + std::string(cause) + "\n";
        }
    }
    return std::nullopt;
}

}  // namespace leanbook::host_rules
