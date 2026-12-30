#pragma once

// How the hosts answer the reader's requests for a book's parts
// (docs/SPEC.md sections 3 and 4). The hosts parse the URL and pass the
// decoded archive path here; everything a book can contain is decided by
// the core, the same way on every system.
//
// - A chapter (XHTML) is parsed and written again from an allow list:
//   no scripts, event handlers, forms, frames, objects or plug-ins, and
//   every URL either names a part of this book under urlPrefix or is
//   removed. Web links stay as links the reader opens in the browser only
//   on a click. A chapter that cannot be read whole is marked with
//   data-leanbook-broken on its root and shows what could be read.
// - Style sheets keep their rules; their URLs are rewritten the same way.
// - SVG images are rewritten from the SVG allow list.
// - Raster images and fonts are served as they are, obfuscated fonts
//   restored.
// - Anything else (scripts, audio, video, unknown types) is not served.

#include <functional>
#include <string>
#include <string_view>

#include "core/Epub.h"

namespace leanbook::core {

// Sent with every book part (docs/SPEC.md section 4).
inline constexpr char kBookPartPolicy[] =
    "default-src 'none'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; "
    "font-src 'self'; script-src 'none'; object-src 'none'; frame-src 'none'; "
    "form-action 'none'; base-uri 'none'; media-src 'none'; connect-src 'none'";

struct ServedPart {
    int status = 404;         // 200 or 404
    std::string contentType;  // with a charset for text
    std::string body;
};

// urlPrefix is the URL path the host serves this book under, starting and
// ending with '/', such as "/book/1/1/".
ServedPart ServePart(Book& book, std::string_view archivePath, std::string_view urlPrefix);

// Gives a chapter's text as the reader shows it, in pieces in document
// order: the text of the body ServePart serves, leaving out text directly
// inside style, script and title elements. It goes through the same allow
// list, without writing the chapter. False when the part is not a chapter or
// cannot be read.
bool ReadChapterText(Book& book, std::string_view archivePath,
                     const std::function<void(std::string_view)>& add);

}  // namespace leanbook::core
