#pragma once

// The bounds the core checks before committing memory (docs/SPEC.md
// section 5). A book that breaks one fails fast with a named error.

#include <cstdint>

namespace leanbook::core {

struct Limits {
    std::uint64_t maximumBookBytes = 2ull * 1024ull * 1024ull * 1024ull;
    std::uint32_t maximumEntries = 20000;
    std::uint64_t maximumPartBytes = 64ull * 1024ull * 1024ull;
    // The sum of every entry's declared size, from the central directory.
    std::uint64_t maximumTotalUncompressedBytes = 4ull * 1024ull * 1024ull * 1024ull;
    // Applies to entries whose uncompressed size exceeds 1 MiB.
    std::uint32_t maximumCompressionRatio = 100;
    std::uint32_t maximumXmlDepth = 256;
    std::uint32_t maximumSpineItems = 10000;
    std::uint32_t maximumContentsEntries = 20000;
    std::uint32_t maximumContentsDepth = 16;
};

}  // namespace leanbook::core
