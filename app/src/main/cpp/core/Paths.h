#pragma once

// Internal to the core: how a reference inside a book names another file of
// the same book (docs/SPEC.md section 6).

#include <optional>
#include <string>
#include <string_view>

namespace leanbook::core::detail {

struct Href {
    std::string path;      // the archive path, decoded, without "." or ".."
    std::string fragment;  // after '#', decoded, may be empty
};

// True for a reference with a URL scheme such as http:, https:, mailto: or
// data:. Such a reference never names a file of the book.
bool HasScheme(std::string_view href);

// Resolves href against the archive path of the file that holds it. Returns
// nothing for a reference with a scheme, malformed percent-encoding, or a
// path that climbs above the archive root. A reference with no path ("#x")
// names the holding file itself. A leading '/' starts at the archive root.
std::optional<Href> ResolveHref(std::string_view base, std::string_view href);

// The folder part of an archive path, with its trailing '/', or "".
std::string_view DirectoryOf(std::string_view path);

// Percent-encodes each segment of an archive path for use in a URL.
std::string EncodePathForUrl(std::string_view path);

// Decodes a URL path (percent-encoded UTF-8), or nothing when it is
// malformed or decodes to a NUL or backslash.
std::optional<std::string> DecodeUrlPath(std::string_view path);

}  // namespace leanbook::core::detail
