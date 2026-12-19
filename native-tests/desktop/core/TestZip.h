#pragma once

// Builds ZIP archives in memory for the core tests. Unlike a real writer it
// can lie: declared sizes, CRCs, flags, and methods are all overridable.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace leanbook::tests {

struct TestEntry {
    std::string name;
    std::string data;
    bool deflate = false;
    // Overrides; negative or zero-flag values mean "use the real value".
    long long declaredSize = -1;
    long long crc32 = -1;
    int method = -1;
    std::uint16_t flags = 0;
};

std::string Deflate(std::string_view data);
std::uint32_t Crc32(std::string_view data);
std::string BuildZip(const std::vector<TestEntry>& entries);

// META-INF/container.xml naming one package document.
std::string Container(const std::string& packagePath);

// An XHTML chapter with a title and a body.
std::string Chapter(const std::string& title, const std::string& body);

// An EPUB 3 book: mimetype, container, and OEBPS/content.opf with the given
// metadata (inside <metadata>, after the unique identifier), manifest items,
// spine itemrefs and extra files.
std::vector<TestEntry> Epub3(const std::string& metadata, const std::string& manifest,
                             const std::string& spine, const std::vector<TestEntry>& files,
                             const std::string& spineAttributes = "");

// A two-chapter EPUB 3 book with a navigation document and a cover image.
std::vector<TestEntry> SimpleEpub3();

}  // namespace leanbook::tests
