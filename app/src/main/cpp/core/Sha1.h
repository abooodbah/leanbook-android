#pragma once

// Internal to the core: SHA-1, used only to read fonts obfuscated by the
// published EPUB method (the key is the SHA-1 of the book's identifier). It
// protects nothing and is never used for security.

#include <array>
#include <cstdint>
#include <string_view>

namespace leanbook::core::detail {

std::array<std::uint8_t, 20> Sha1(std::string_view data);

}  // namespace leanbook::core::detail
