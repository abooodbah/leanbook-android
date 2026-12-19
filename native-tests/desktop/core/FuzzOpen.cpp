// libFuzzer harness for OpenBook and ReadPart. Each input is used twice:
//
// 1. as a whole file, which exercises the ZIP reader and every check before
//    a book opens;
// 2. as the package document of an otherwise valid book, which reaches the
//    XML parser, the metadata, the spine and the contents directly (mutated
//    ZIP bytes rarely get past the CRC check).
//
// Every part a book names is then read. Build with -DLEANBOOK_ENABLE_FUZZ=ON
// using Clang.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "TestZip.h"
#include "core/Epub.h"

namespace {

namespace core = leanbook::core;

void OpenAndRead(std::string_view bytes, const core::Limits& limits) {
    const core::OpenResult result = core::OpenBookBytes(bytes, limits);
    (void)core::ReportToJson(result);
    if (!result.ok) {
        return;
    }
    for (const core::SpineItem& item : result.book->Info().spine) {
        (void)result.book->ReadPart(item.path);
    }
    for (const core::ContentsEntry& entry : result.book->Info().contents) {
        (void)result.book->ResolvePart(entry.path);
    }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    // Smaller limits keep each run fast without skipping any code path.
    core::Limits limits;
    limits.maximumPartBytes = 8ull * 1024ull * 1024ull;
    limits.maximumTotalUncompressedBytes = 32ull * 1024ull * 1024ull;
    const std::string_view bytes(reinterpret_cast<const char*>(data), size);
    OpenAndRead(bytes, limits);

    if (size <= 256 * 1024) {
        std::vector<leanbook::tests::TestEntry> entries = leanbook::tests::SimpleEpub3();
        entries[2].data = std::string(bytes);
        const std::string book = leanbook::tests::BuildZip(entries);
        OpenAndRead(book, limits);
    }
    return 0;
}
