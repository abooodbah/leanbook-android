#pragma once

// Internal to the core: the one change LeanBook makes to a book's styles.
// Every URL in a style sheet, a <style> element or a style attribute is
// passed to a rewriter, which returns the app URL of a part of the same book
// or nothing. A URL that names nothing becomes the keyword none, which a
// browser never requests (docs/SPEC.md section 4).
//
// The scan follows the CSS syntax for comments, strings, escapes and
// functions, so url(...), src(...), the strings of image-set(...) and the
// string form of @import are all found, however they are spelled.

#include <functional>
#include <string>
#include <string_view>

namespace leanbook::core::detail {

// What a URL in a style sheet is for, as far as the scan can tell.
enum class CssUrlUse { Any, Import };

using CssUrlRewriter = std::function<std::string(std::string_view url, CssUrlUse use)>;

std::string SanitizeCss(std::string_view css, const CssUrlRewriter& rewrite);

}  // namespace leanbook::core::detail
