#include "TestZip.h"

#include "miniz.h"

namespace leanbook::tests {
namespace {

void Le16(std::string& output, std::uint32_t value) {
    output += static_cast<char>(value & 0xFF);
    output += static_cast<char>((value >> 8) & 0xFF);
}

void Le32(std::string& output, std::uint32_t value) {
    Le16(output, value & 0xFFFF);
    Le16(output, value >> 16);
}

}  // namespace

std::string Deflate(std::string_view data) {
    std::size_t size = 0;
    void* compressed = tdefl_compress_mem_to_heap(
        data.data(), data.size(), &size, TDEFL_DEFAULT_MAX_PROBES);
    std::string output(static_cast<const char*>(compressed), size);
    mz_free(compressed);
    return output;
}

std::uint32_t Crc32(std::string_view data) {
    return static_cast<std::uint32_t>(mz_crc32(
        MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(data.data()), data.size()));
}

std::string BuildZip(const std::vector<TestEntry>& entries) {
    std::string output;
    std::string central;
    for (const TestEntry& entry : entries) {
        const std::string payload = entry.deflate ? Deflate(entry.data) : entry.data;
        const std::uint32_t crc =
            entry.crc32 >= 0 ? static_cast<std::uint32_t>(entry.crc32) : Crc32(entry.data);
        const std::uint32_t declared = entry.declaredSize >= 0
                                           ? static_cast<std::uint32_t>(entry.declaredSize)
                                           : static_cast<std::uint32_t>(entry.data.size());
        const std::uint32_t method =
            entry.method >= 0 ? static_cast<std::uint32_t>(entry.method) : (entry.deflate ? 8u : 0u);
        const auto offset = static_cast<std::uint32_t>(output.size());

        Le32(output, 0x04034b50u);
        Le16(output, 20);
        Le16(output, entry.flags);
        Le16(output, method);
        Le16(output, 0);
        Le16(output, 0x21);
        Le32(output, crc);
        Le32(output, static_cast<std::uint32_t>(payload.size()));
        Le32(output, declared);
        Le16(output, static_cast<std::uint32_t>(entry.name.size()));
        Le16(output, 0);
        output += entry.name;
        output += payload;

        Le32(central, 0x02014b50u);
        Le16(central, 20);
        Le16(central, 20);
        Le16(central, entry.flags);
        Le16(central, method);
        Le16(central, 0);
        Le16(central, 0x21);
        Le32(central, crc);
        Le32(central, static_cast<std::uint32_t>(payload.size()));
        Le32(central, declared);
        Le16(central, static_cast<std::uint32_t>(entry.name.size()));
        Le16(central, 0);
        Le16(central, 0);
        Le16(central, 0);
        Le16(central, 0);
        Le32(central, 0);
        Le32(central, offset);
        central += entry.name;
    }
    const auto directoryOffset = static_cast<std::uint32_t>(output.size());
    output += central;
    Le32(output, 0x06054b50u);
    Le16(output, 0);
    Le16(output, 0);
    Le16(output, static_cast<std::uint32_t>(entries.size()));
    Le16(output, static_cast<std::uint32_t>(entries.size()));
    Le32(output, static_cast<std::uint32_t>(central.size()));
    Le32(output, directoryOffset);
    Le16(output, 0);
    return output;
}

std::string Container(const std::string& packagePath) {
    return "<?xml version=\"1.0\"?>"
           "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
           "<rootfiles><rootfile full-path=\"" +
           packagePath +
           "\" media-type=\"application/oebps-package+xml\"/></rootfiles></container>";
}

std::string Chapter(const std::string& title, const std::string& body) {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
           "<html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>" +
           title + "</title></head><body>" + body + "</body></html>";
}

std::vector<TestEntry> Epub3(const std::string& metadata, const std::string& manifest,
                             const std::string& spine, const std::vector<TestEntry>& files,
                             const std::string& spineAttributes) {
    std::vector<TestEntry> entries;
    entries.push_back({"mimetype", "application/epub+zip"});
    entries.push_back({"META-INF/container.xml", Container("OEBPS/content.opf")});
    entries.push_back(
        {"OEBPS/content.opf",
         "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
         "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" unique-identifier=\"uid\">"
         "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
         "<dc:identifier id=\"uid\">urn:uuid:12345678-1234-1234-1234-123456789abc</dc:identifier>" +
             metadata + "</metadata><manifest>" + manifest + "</manifest><spine" + spineAttributes +
             ">" + spine + "</spine></package>",
         true});
    for (const TestEntry& file : files) {
        entries.push_back(file);
    }
    return entries;
}

std::vector<TestEntry> SimpleEpub3() {
    return Epub3(
        "<dc:title>An Invented Title</dc:title><dc:creator>Ada Example</dc:creator>"
        "<dc:language>en</dc:language>",
        "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/>"
        "<item id=\"c1\" href=\"Text/one.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"c2\" href=\"Text/two.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"cover\" href=\"Images/cover.png\" media-type=\"image/png\" properties=\"cover-image\"/>",
        "<itemref idref=\"c1\"/><itemref idref=\"c2\"/>",
        {{"OEBPS/nav.xhtml",
          "<?xml version=\"1.0\"?><html xmlns=\"http://www.w3.org/1999/xhtml\" "
          "xmlns:epub=\"http://www.idpf.org/2007/ops\"><body>"
          "<nav epub:type=\"toc\"><h1>Contents</h1><ol>"
          "<li><a href=\"Text/one.xhtml\">Chapter One</a>"
          "<ol><li><a href=\"Text/one.xhtml#part\">A Part</a></li></ol></li>"
          "<li><a href=\"Text/two.xhtml\">Chapter Two</a></li></ol></nav></body></html>",
          true},
         {"OEBPS/Text/one.xhtml", Chapter("One", "<h1>Chapter One</h1><p id=\"part\">First.</p>"), true},
         {"OEBPS/Text/two.xhtml", Chapter("Two", "<h1>Chapter Two</h1><p>Second.</p>"), true},
         {"OEBPS/Images/cover.png", std::string("\x89PNG\r\n\x1a\n", 8)}});
}

}  // namespace leanbook::tests
