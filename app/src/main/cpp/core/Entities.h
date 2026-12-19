#pragma once

// Internal to the core: the HTML named character references a book's XHTML
// may use without defining them, such as &nbsp; (docs/SPEC.md section 6).

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace leanbook::core::detail {

// The code point a name stands for, or 0 when the name is not an HTML 4.01
// entity. The five XML predefined entities are not in the table.
std::uint32_t HtmlEntityCodePoint(std::string_view name);
std::size_t HtmlEntityCount();

}  // namespace leanbook::core::detail
