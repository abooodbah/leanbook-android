// Tests of LeanBook's portable core: opening books, metadata, the reading
// order, the contents, paths inside a book, DRM and font obfuscation, every
// limit, text encodings, and a sweep of damaged books. Every book is built in
// memory by TestZip.

#include <array>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

#include "TestZip.h"
#include "core/Entities.h"
#include "core/Epub.h"
#include "core/Paths.h"
#include "core/Places.h"
#include "core/Sha1.h"
#include "core/Xml.h"

namespace {

namespace core = leanbook::core;
namespace detail = leanbook::core::detail;
using leanbook::tests::BuildZip;
using leanbook::tests::Chapter;
using leanbook::tests::Epub3;
using leanbook::tests::SimpleEpub3;
using leanbook::tests::TestEntry;

int failures = 0;
int checks = 0;

void Check(bool condition, const std::string& description) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL  " << description << '\n';
    }
}

// Keeps the bytes alive for the book that reads them.
struct Opened {
    std::string bytes;
    core::OpenResult result;
};

Opened Open(const std::vector<TestEntry>& entries, const core::Limits& limits = {}) {
    Opened opened;
    opened.bytes = BuildZip(entries);
    opened.result = core::OpenBookBytes(opened.bytes, limits);
    return opened;
}

std::string Hex(const std::array<std::uint8_t, 20>& digest) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string text;
    for (const std::uint8_t byte : digest) {
        text.push_back(kHex[byte >> 4]);
        text.push_back(kHex[byte & 0xF]);
    }
    return text;
}

std::string Utf16Le(const std::string& ascii, bool bom) {
    std::string output = bom ? std::string("\xFF\xFE", 2) : std::string();
    for (const char character : ascii) {
        output.push_back(character);
        output.push_back('\0');
    }
    return output;
}

std::string Utf16Be(const std::string& ascii) {
    std::string output("\xFE\xFF", 2);
    for (const char character : ascii) {
        output.push_back('\0');
        output.push_back(character);
    }
    return output;
}

// The manifest and spine of a one-chapter book whose chapter is Text/a.xhtml.
std::vector<TestEntry> OneChapter(const std::string& metadata, const std::vector<TestEntry>& extra = {},
                                  const std::string& spineAttributes = "") {
    std::vector<TestEntry> files{{"OEBPS/Text/a.xhtml", Chapter("A", "<p>Text.</p>"), true}};
    files.insert(files.end(), extra.begin(), extra.end());
    return Epub3(metadata, "<item id=\"a\" href=\"Text/a.xhtml\" media-type=\"application/xhtml+xml\"/>",
                 "<itemref idref=\"a\"/>", files, spineAttributes);
}

void TestSimpleBook() {
    const Opened opened = Open(SimpleEpub3());
    Check(opened.result.ok, "a simple EPUB 3 book opens: " + opened.result.errorMessage);
    if (!opened.result.ok) {
        return;
    }
    const core::BookInfo& info = opened.result.book->Info();
    Check(info.version == 3, "the version is 3");
    Check(info.title == "An Invented Title", "the title is read");
    Check(info.creator == "Ada Example", "the author is read");
    Check(info.language == "en", "the language is read");
    Check(info.identifier == "urn:uuid:12345678-1234-1234-1234-123456789abc", "the identifier is read");
    Check(info.coverPath == "OEBPS/Images/cover.png", "the cover comes from the cover-image property");
    Check(info.packagePath == "OEBPS/content.opf", "the package path is kept");
    Check(info.spine.size() == 2 && info.spine[0].path == "OEBPS/Text/one.xhtml" &&
              info.spine[1].path == "OEBPS/Text/two.xhtml",
          "the reading order follows the spine");
    Check(info.contents.size() == 3, "the navigation document gives three entries");
    if (info.contents.size() == 3) {
        Check(info.contents[0].title == "Chapter One" && info.contents[0].level == 1 &&
                  info.contents[0].spineIndex == 0,
              "the first entry names chapter one");
        Check(info.contents[1].title == "A Part" && info.contents[1].level == 2 &&
                  info.contents[1].fragment == "part" && info.contents[1].spineIndex == 0,
              "a nested entry keeps its level and fragment");
        Check(info.contents[2].spineIndex == 1, "the last entry names chapter two");
    }
    Check(!info.contentsFromSpine && info.notices.empty() && info.problems.empty(),
          "nothing to report for a well-formed book");
    Check(info.key.size() == 16, "the book key is 16 hex digits");

    core::PartResult part = opened.result.book->ReadPart("OEBPS/Text/two.xhtml");
    Check(part.ok && part.bytes.find("Chapter Two") != std::string::npos &&
              part.mediaType == "application/xhtml+xml",
          "a chapter is read on demand with its media type");
    part = opened.result.book->ReadPart("OEBPS/Images/cover.png");
    Check(part.ok && part.mediaType == "image/png" && part.bytes.size() == 8, "a stored image is read");
    part = opened.result.book->ReadPart("OEBPS/Text/none.xhtml");
    Check(!part.ok && part.errorCode == "missing-part", "a missing part is named");

    const std::string json = core::ReportToJson(opened.result);
    Check(json.find("\"title\":\"An Invented Title\"") != std::string::npos &&
              json.find("\"contents\":[{\"level\":1,\"title\":\"Chapter One\"") != std::string::npos &&
              json.find("\"spine\":[{\"path\":\"OEBPS/Text/one.xhtml\"") != std::string::npos,
          "the report holds the metadata, contents and spine");
}

void TestEpub2WithNcx() {
    const std::string opf =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\" unique-identifier=\"id\">"
        "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:opf=\"http://www.idpf.org/2007/opf\">"
        "<dc:title>Second &amp; Last</dc:title>"
        "<dc:creator opf:role=\"aut\">Bea Writer</dc:creator>"
        "<dc:creator opf:role=\"ill\">Cy Drawer</dc:creator>"
        "<dc:creator>Dee Coauthor</dc:creator>"
        "<dc:identifier id=\"id\">isbn-0000</dc:identifier>"
        "<dc:language>fr</dc:language>"
        "<meta name=\"cover\" content=\"img\"/></metadata>"
        "<manifest><item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>"
        "<item id=\"c1\" href=\"c1.html\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"img\" href=\"pic.jpg\" media-type=\"image/jpeg\"/></manifest>"
        "<spine toc=\"ncx\"><itemref idref=\"c1\"/></spine></package>";
    const std::string ncx =
        "<?xml version=\"1.0\"?><!DOCTYPE ncx PUBLIC \"-//NISO//DTD ncx 2005-1//EN\" "
        "\"http://www.daisy.org/z3986/2005/ncx-2005-1.dtd\">"
        "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\"><navMap>"
        "<navPoint id=\"p1\"><navLabel><text>Opening&nbsp;Words</text></navLabel><content src=\"c1.html\"/>"
        "<navPoint id=\"p2\"><navLabel><text>Deeper</text></navLabel><content src=\"c1.html#d\"/></navPoint>"
        "</navPoint></navMap></ncx>";
    const Opened opened = Open({{"mimetype", "application/epub+zip"},
                                {"META-INF/container.xml", leanbook::tests::Container("content.opf")},
                                {"content.opf", opf, true},
                                {"toc.ncx", ncx, true},
                                {"c1.html", Chapter("One", "<p>Hi</p>"), true},
                                {"pic.jpg", "jpeg"}});
    Check(opened.result.ok, "an EPUB 2 book opens: " + opened.result.errorMessage);
    if (!opened.result.ok) {
        return;
    }
    const core::BookInfo& info = opened.result.book->Info();
    Check(info.version == 2 && info.title == "Second & Last" && info.language == "fr",
          "EPUB 2 metadata is read");
    Check(info.creator == "Bea Writer, Dee Coauthor", "authors exclude creators with other roles");
    Check(info.coverPath == "pic.jpg", "the EPUB 2 cover meta names the image");
    Check(info.contents.size() == 2 && info.contents[0].title == "Opening\xC2\xA0Words" &&
              info.contents[1].level == 2 && info.contents[1].fragment == "d",
          "the NCX gives the contents, with &nbsp; read through its DOCTYPE");
}

void TestContentsFromSpine() {
    const Opened opened = Open(Epub3(
        "<dc:title>T</dc:title>",
        "<item id=\"a\" href=\"a.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"b\" href=\"b.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"c\" href=\"c.xhtml\" media-type=\"application/xhtml+xml\"/>",
        "<itemref idref=\"a\"/><itemref idref=\"b\" linear=\"no\"/><itemref idref=\"c\"/>",
        {{"OEBPS/a.xhtml", Chapter("A", "")}, {"OEBPS/b.xhtml", Chapter("B", "")},
         {"OEBPS/c.xhtml", Chapter("C", "")}}));
    Check(opened.result.ok, "a book without contents opens");
    if (!opened.result.ok) {
        return;
    }
    const core::BookInfo& info = opened.result.book->Info();
    Check(info.contentsFromSpine && info.contents.size() == 2 && info.contents[0].spineIndex == 0 &&
              info.contents[1].spineIndex == 2,
          "without nav or NCX the linear spine items are the contents");
    Check(!info.notices.empty() && info.notices[0].code == "contents-from-spine", "the fallback is noted");
    Check(!info.spine[1].linear, "a non-linear item is marked");
}

void TestDoctypeAndEntities() {
    // A billion-laughs DOCTYPE and an external DTD: accepted, never expanded,
    // never loaded. The book's own entity stays as text.
    std::string laughs = "<!DOCTYPE package [<!ENTITY a \"aaaaaaaaaa\">";
    std::string previous = "a";
    for (int level = 0; level < 9; ++level) {
        const std::string name = "e" + std::to_string(level);
        laughs += "<!ENTITY " + name + " \"";
        for (int copy = 0; copy < 10; ++copy) {
            laughs += "&" + previous + ";";
        }
        laughs += "\">";
        previous = name;
    }
    laughs += "<!ENTITY ext SYSTEM \"http://127.0.0.1:9/evil.dtd\">]>";
    std::vector<TestEntry> entries = OneChapter("<dc:title>Laugh &" + previous + "; &ext; caf&eacute;</dc:title>");
    std::string& opf = entries[2].data;
    opf.insert(opf.find("<package"), laughs);
    const Opened opened = Open(entries);
    Check(opened.result.ok, "a package with a DOCTYPE and its own entities opens: " + opened.result.errorMessage);
    if (opened.result.ok) {
        const std::string& title = opened.result.book->Info().title;
        Check(title == "Laugh &e8; &ext; caf\xC3\xA9", "book entities stay as text; HTML entities are read: " + title);
    }
    Check(detail::HtmlEntityCodePoint("nbsp") == 0xA0 && detail::HtmlEntityCodePoint("hellip") == 0x2026 &&
              detail::HtmlEntityCodePoint("amp") == 0 && detail::HtmlEntityCodePoint("e8") == 0 &&
              detail::HtmlEntityCount() == 248,
          "the HTML 4.01 entity table has its 248 names beyond XML's own");

    std::string source = "<p>&nbsp;<!-- &nbsp; --><![CDATA[&nbsp;]]>&amp;nbsp; &unknown; &#160;</p>";
    detail::PrepareXmlSource(source);
    Check(source == "<p>&#xA0;<!-- &nbsp; --><![CDATA[&nbsp;]]>&amp;nbsp; &unknown; &#160;</p>",
          "only content references are rewritten: " + source);
}

void TestEncodings() {
    const std::string chapterTitle = "<dc:title>Encoded</dc:title>";
    std::vector<TestEntry> entries = OneChapter(chapterTitle);
    std::string& opf = entries[2].data;
    // The package document as UTF-16 with a byte order mark, both orders.
    const std::string original = opf;
    opf = Utf16Le(original, true);
    Opened opened = Open(entries);
    Check(opened.result.ok && opened.result.book->Info().title == "Encoded",
          "a UTF-16LE package with a byte order mark opens");
    opf = Utf16Be(original);
    opened = Open(entries);
    Check(opened.result.ok && opened.result.book->Info().title == "Encoded",
          "a UTF-16BE package with a byte order mark opens");
    opf = Utf16Le(original, false);
    opened = Open(entries);
    Check(opened.result.ok, "a UTF-16LE package without a byte order mark opens");
    opf = "\xEF\xBB\xBF" + original;
    opened = Open(entries);
    Check(opened.result.ok, "a UTF-8 package with a byte order mark opens");

    std::string latin = original;
    latin.replace(latin.find("encoding=\"UTF-8\""), 16, "encoding=\"ISO-8859-1\"");
    latin.replace(latin.find("Encoded"), 7, "Caf\xE9 \x93q\x94");
    opf = latin;
    opened = Open(entries);
    Check(opened.result.ok &&
              opened.result.book->Info().title == "Caf\xC3\xA9 \xE2\x80\x9Cq\xE2\x80\x9D",
          "a declared ISO-8859-1 package is read as windows-1252");

    std::string broken = original;
    broken.replace(broken.find("Encoded"), 7, "Bad\xFF\xC3");
    opf = broken;
    opened = Open(entries);
    Check(opened.result.ok && opened.result.book->Info().title == "Bad\xEF\xBF\xBD\xEF\xBF\xBD",
          "invalid UTF-8 becomes U+FFFD, so the report is always valid UTF-8");

    std::string surrogate = std::string("\xFF\xFE", 2) + std::string("<\0a\0", 4) +
                            std::string("\x3D\xD8", 2) + std::string("\x00\xDE", 2) +  // U+1F600
                            std::string("\x00\xD8", 2) + std::string(">\0", 2);         // lone high
    detail::PrepareXmlSource(surrogate);
    Check(surrogate == "<a\xF0\x9F\x98\x80\xEF\xBF\xBD>", "UTF-16 surrogate pairs decode; lone ones become U+FFFD");
}

void TestPaths() {
    using detail::ResolveHref;
    const auto resolved = [](std::string_view base, std::string_view href) {
        const auto result = ResolveHref(base, href);
        return result ? result->path + (result->fragment.empty() ? "" : "#" + result->fragment) : "<none>";
    };
    Check(resolved("OEBPS/Text/a.xhtml", "b.xhtml") == "OEBPS/Text/b.xhtml", "a sibling resolves");
    Check(resolved("OEBPS/Text/a.xhtml", "../Images/c%20d.png") == "OEBPS/Images/c d.png",
          "parent segments and percent-encoding resolve");
    Check(resolved("OEBPS/Text/a.xhtml", "#note-1") == "OEBPS/Text/a.xhtml#note-1",
          "a fragment alone names the same file");
    Check(resolved("OEBPS/Text/a.xhtml", "./x/./y.xhtml?q=1#f%C3%A9") == "OEBPS/Text/x/y.xhtml#f\xC3\xA9",
          "dot segments and queries are dropped; fragments decode");
    Check(resolved("OEBPS/a.xhtml", "/root.css") == "root.css", "a leading slash starts at the archive root");
    Check(resolved("OEBPS/a.xhtml", "../../etc/passwd") == "<none>", "climbing out of the archive is refused");
    Check(resolved("a.xhtml", "../x") == "<none>", "one level above the root is refused");
    Check(resolved("OEBPS/a.xhtml", "%2E%2E/%2E%2E/x") == "<none>", "encoded dot segments cannot climb out");
    Check(resolved("OEBPS/a.xhtml", "http://example.com/x") == "<none>" &&
              resolved("OEBPS/a.xhtml", "mailto:a@b") == "<none>" &&
              resolved("OEBPS/a.xhtml", "data:image/png;base64,AA") == "<none>" &&
              resolved("OEBPS/a.xhtml", "//example.com/x") == "<none>" &&
              resolved("OEBPS/a.xhtml", "javascript:x") == "<none>",
          "references with a scheme never name a part");
    Check(resolved("OEBPS/a.xhtml", "a%2Fb.xhtml") == "<none>" && resolved("OEBPS/a.xhtml", "a%00b") == "<none>" &&
              resolved("OEBPS/a.xhtml", "a%zz") == "<none>" && resolved("OEBPS/a.xhtml", "a%2") == "<none>" &&
              resolved("OEBPS/a.xhtml", "dir/") == "<none>",
          "encoded slashes, NULs, bad escapes and folders are refused");
    Check(resolved("OEBPS/a.xhtml", "  b.xhtml\n") == "OEBPS/b.xhtml", "white space around a reference is ignored");
    Check(detail::EncodePathForUrl("OEBPS/Text/c d#\xC3\xA9.xhtml") == "OEBPS/Text/c%20d%23%C3%A9.xhtml",
          "archive paths are percent-encoded for URLs");
    Check(detail::DecodeUrlPath("OEBPS/c%20d%C3%A9.xhtml") == std::optional<std::string>("OEBPS/c d\xC3\xA9.xhtml") &&
              !detail::DecodeUrlPath("a%00") && !detail::DecodeUrlPath("a%5Cb") && !detail::DecodeUrlPath("a%Z"),
          "URL paths decode, refusing NUL and backslash");

    // In a book: letter case, percent-encoding, and two names that differ
    // only in case.
    const Opened opened = Open(Epub3(
        "<dc:title>Paths</dc:title>",
        "<item id=\"a\" href=\"text/CHAPTER%201.XHTML\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"b\" href=\"Twin.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"c\" href=\"../../outside.xhtml\" media-type=\"application/xhtml+xml\"/>",
        "<itemref idref=\"a\"/><itemref idref=\"b\"/><itemref idref=\"c\"/>",
        {{"OEBPS/Text/Chapter 1.xhtml", Chapter("A", "")},
         {"OEBPS/twin.xhtml", Chapter("1", "")},
         {"OEBPS/TWIN.xhtml", Chapter("2", "")}}));
    Check(opened.result.ok, "a book with odd paths opens");
    if (!opened.result.ok) {
        return;
    }
    const core::BookInfo& info = opened.result.book->Info();
    Check(info.spine.size() == 2 && info.spine[0].path == "OEBPS/Text/Chapter 1.xhtml" && !info.spine[0].missing,
          "a path that differs only in letter case and encoding finds its entry; one that climbs out is dropped");
    Check(info.spine.size() == 2 && info.spine[1].missing && !info.problems.empty() &&
              info.problems[0].code == "ambiguous-part",
          "two entries that differ only in case make the reference ambiguous");
    Check(opened.result.book->ReadPart("oebps/text/chapter 1.XHTML").ok &&
              !opened.result.book->ReadPart("OEBPS/Twin.xhtml").ok &&
              opened.result.book->ReadPart("OEBPS/twin.xhtml").ok,
          "parts are read by exact name, or by the one name that matches ignoring case");
}

std::string Obfuscate(std::string font, const std::string& key, std::size_t length) {
    for (std::size_t index = 0; index < std::min(length, font.size()); ++index) {
        font[index] = static_cast<char>(font[index] ^ key[index % key.size()]);
    }
    return font;
}

void TestProtectionAndFonts() {
    Check(Hex(detail::Sha1("abc")) == "a9993e364706816aba3e25717850c26c9cd0d89d" &&
              Hex(detail::Sha1("")) == "da39a3ee5e6b4b0d3255bfef95601890afd80709" &&
              Hex(detail::Sha1(std::string(1000, 'a'))) == "291e9a6c66994949b57ba5e650361e98fc36b1ba",
          "SHA-1 matches the published test vectors");

    const auto encryption = [](const std::string& algorithm, const std::string& uri) {
        return "<encryption xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\" "
               "xmlns:enc=\"http://www.w3.org/2001/04/xmlenc#\"><enc:EncryptedData>"
               "<enc:EncryptionMethod Algorithm=\"" +
               algorithm + "\"/><enc:CipherData><enc:CipherReference URI=\"" + uri +
               "\"/></enc:CipherData></enc:EncryptedData></encryption>";
    };
    Opened opened = Open(OneChapter(
        "<dc:title>Locked</dc:title>",
        {{"META-INF/encryption.xml", encryption("http://www.w3.org/2001/04/xmlenc#aes128-cbc", "OEBPS/Text/a.xhtml")}}));
    Check(!opened.result.ok && opened.result.errorCode == "drm" &&
              opened.result.errorMessage.find("protected") != std::string::npos,
          "content encrypted with AES is DRM, with a plain message");
    opened = Open(OneChapter("<dc:title>LCP</dc:title>", {{"META-INF/license.lcpl", "{}"}}));
    Check(!opened.result.ok && opened.result.errorCode == "drm", "an LCP licence is DRM");
    opened = Open(OneChapter("<dc:title>FairPlay</dc:title>", {{"META-INF/sinf.xml", "<sinf/>"}}));
    Check(!opened.result.ok && opened.result.errorCode == "drm", "Apple's sinf.xml is DRM");
    opened = Open({{"META-INF/encryption.xml", encryption("http://www.w3.org/2001/04/xmlenc#aes256-cbc", "x")}});
    Check(!opened.result.ok && opened.result.errorCode == "drm", "a protected book with no container is still named DRM");

    std::string font;
    for (int index = 0; index < 3000; ++index) {
        font.push_back(static_cast<char>((index * 7 + 3) & 0xFF));
    }
    // IDPF: SHA-1 of the identifier with white space removed, 1040 bytes.
    const auto idpf = detail::Sha1("urn:uuid:12345678-1234-1234-1234-123456789abc");
    const std::string idpfKey(reinterpret_cast<const char*>(idpf.data()), idpf.size());
    opened = Open(OneChapter(
        "<dc:title>Fonts</dc:title>",
        {{"META-INF/encryption.xml", encryption("http://www.idpf.org/2008/embedding", "OEBPS/Fonts/a.otf")},
         {"OEBPS/Fonts/a.otf", Obfuscate(font, idpfKey, 1040), true}}));
    Check(opened.result.ok, "a book with IDPF-obfuscated fonts opens: " + opened.result.errorMessage);
    if (opened.result.ok) {
        const core::PartResult part = opened.result.book->ReadPart("OEBPS/Fonts/a.otf");
        Check(part.ok && part.bytes == font, "an IDPF-obfuscated font is restored");
        Check(!opened.result.book->Info().notices.empty() &&
                  opened.result.book->Info().notices[0].code == "obfuscated-fonts",
              "obfuscated fonts are noted");
    }
    // Adobe: the identifier's UUID as 16 bytes, 1024 bytes.
    const std::string adobeKey("\x12\x34\x56\x78\x12\x34\x12\x34\x12\x34\x12\x34\x56\x78\x9a\xbc", 16);
    opened = Open(OneChapter(
        "<dc:title>Adobe fonts</dc:title>",
        {{"META-INF/encryption.xml", encryption("http://ns.adobe.com/pdf/enc#RC", "OEBPS/Fonts/b.ttf")},
         {"OEBPS/Fonts/b.ttf", Obfuscate(font, adobeKey, 1024)}}));
    Check(opened.result.ok && opened.result.book->ReadPart("OEBPS/Fonts/b.ttf").bytes == font,
          "an Adobe-obfuscated font is restored");
    opened = Open(OneChapter("<dc:title>Bad list</dc:title>", {{"META-INF/encryption.xml", "<not xml"}}));
    Check(opened.result.ok, "an unreadable encryption list does not stop the book");
}

void TestLimits() {
    std::vector<TestEntry> book = SimpleEpub3();
    core::Limits limits;
    limits.maximumEntries = 5;
    Opened opened = Open(book, limits);
    Check(!opened.result.ok && opened.result.errorCode == "too-many-entries", "the entry count is limited");

    limits = {};
    limits.maximumBookBytes = 100;
    opened = Open(book, limits);
    Check(!opened.result.ok && opened.result.errorCode == "too-large", "the file size is limited");

    // A forged entry claims 5 GiB uncompressed: refused at open, from the
    // central directory, before anything is inflated.
    std::vector<TestEntry> bomb = SimpleEpub3();
    bomb.push_back({"OEBPS/bomb.bin", std::string(100, 'x'), false, 0xFFFFFFFFll});
    bomb.push_back({"OEBPS/bomb2.bin", std::string(100, 'x'), false, 0xFFFFFFFFll});
    opened = Open(bomb);
    Check(!opened.result.ok && opened.result.errorCode == "book-too-large",
          "a total uncompressed size over 4 GiB fails at open");

    // A real deflate bomb: 20 MiB of zeros in a few KB.
    std::vector<TestEntry> ratio = SimpleEpub3();
    ratio.push_back({"OEBPS/zeros.bin", std::string(20u * 1024u * 1024u, '\0'), true});
    opened = Open(ratio);
    Check(!opened.result.ok && opened.result.errorCode == "compression-ratio",
          "a part compressed more than 100 to 1 fails at open");

    limits = {};
    limits.maximumPartBytes = 1000;
    std::vector<TestEntry> big = SimpleEpub3();
    big.push_back({"OEBPS/big.bin", std::string(5000, 'y')});
    opened = Open(big, limits);
    Check(opened.result.ok, "a book with one large part still opens");
    if (opened.result.ok) {
        const core::PartResult part = opened.result.book->ReadPart("OEBPS/big.bin");
        Check(!part.ok && part.errorCode == "part-too-large", "the large part alone is refused when read");
    }

    for (const char* name : {"../evil.xhtml", "/abs.xhtml", "C:/x.xhtml", "a\\b.xhtml", "a/../../b"}) {
        std::vector<TestEntry> unsafe = SimpleEpub3();
        unsafe.push_back({name, "x"});
        opened = Open(unsafe);
        Check(!opened.result.ok && opened.result.errorCode == "unsafe-entry-name",
              std::string("an unsafe entry name is refused: ") + name);
    }
    std::vector<TestEntry> twice = SimpleEpub3();
    twice.push_back({"OEBPS/Text/one.xhtml", "again"});
    opened = Open(twice);
    Check(!opened.result.ok && opened.result.errorCode == "duplicate-entry", "an exact duplicate name is refused");

    std::string deep = "<dc:title>Deep</dc:title>";
    for (int level = 0; level < 300; ++level) {
        deep += "<x>";
    }
    for (int level = 0; level < 300; ++level) {
        deep += "</x>";
    }
    opened = Open(OneChapter(deep));
    Check(!opened.result.ok && opened.result.errorCode == "xml-too-deep", "XML depth is limited");

    limits = {};
    limits.maximumSpineItems = 1;
    opened = Open(SimpleEpub3(), limits);
    Check(!opened.result.ok && opened.result.errorCode == "spine-too-long", "the spine length is limited");

    limits = {};
    limits.maximumContentsEntries = 2;
    opened = Open(SimpleEpub3(), limits);
    Check(opened.result.ok && opened.result.book->Info().contents.size() == 2 &&
              opened.result.book->Info().notices.size() == 1 &&
              opened.result.book->Info().notices[0].code == "contents-truncated",
          "contents past the limit are dropped and noted");
    limits = {};
    limits.maximumContentsDepth = 1;
    opened = Open(SimpleEpub3(), limits);
    Check(opened.result.ok && opened.result.book->Info().contents.size() == 2,
          "contents deeper than the limit are dropped");

    // Corrupt data in a part: the book opens, the part fails with a CRC error.
    std::vector<TestEntry> crc = SimpleEpub3();
    crc.push_back({"OEBPS/bad.css", "p{}", false, -1, 1234});
    opened = Open(crc);
    Check(opened.result.ok && opened.result.book->ReadPart("OEBPS/bad.css").errorCode == "corrupt-zip",
          "a part whose CRC does not match is refused");
    std::vector<TestEntry> encrypted = SimpleEpub3();
    encrypted.push_back({"OEBPS/enc.css", "p{}", false, -1, -1, -1, 1});
    opened = Open(encrypted);
    Check(opened.result.ok && opened.result.book->ReadPart("OEBPS/enc.css").errorCode == "encrypted-entry",
          "a ZIP-encrypted part is refused");
    std::vector<TestEntry> method = SimpleEpub3();
    method.push_back({"OEBPS/bz.css", "p{}", false, -1, -1, 12});
    opened = Open(method);
    Check(opened.result.ok && opened.result.book->ReadPart("OEBPS/bz.css").errorCode == "corrupt-zip",
          "an unsupported compression method is refused");
}

void TestStructureErrors() {
    std::string notZip = "plain text, not a book";
    core::OpenResult result = core::OpenBookBytes(notZip);
    Check(!result.ok && result.errorCode == "not-a-book", "a file that is not a ZIP is not a book");
    Opened opened = Open({{"mimetype", "application/epub+zip"}, {"x.txt", "x"}});
    Check(!opened.result.ok && opened.result.errorCode == "missing-container", "a ZIP without a container is named");
    opened = Open({{"META-INF/container.xml", leanbook::tests::Container("missing.opf")}});
    Check(!opened.result.ok && opened.result.errorCode == "missing-package", "a missing package is named");
    opened = Open({{"META-INF/container.xml", "<container><nothing/></container>"}});
    Check(!opened.result.ok && opened.result.errorCode == "missing-package", "a container without a rootfile is named");
    opened = Open({{"META-INF/container.xml", "<container"}});
    Check(!opened.result.ok && opened.result.errorCode == "xml-malformed", "a malformed container is named");
    opened = Open(Epub3("<dc:title>Empty</dc:title>", "", ""  , {}));
    Check(!opened.result.ok && opened.result.errorCode == "empty-spine", "an empty spine has nothing to show");
    result = core::OpenBookFile("/nonexistent/book.epub");
    Check(!result.ok && result.errorCode == "read-failed", "a missing file cannot be read");
    result = core::OpenBookFile(".");
    Check(!result.ok && result.errorCode == "read-failed", "a folder is not a book");
    Check(core::IsSupportedBookPath("a/B.EPUB") && !core::IsSupportedBookPath("a.epub.zip") &&
              !core::IsSupportedBookPath("a.mobi"),
          "only .epub files are offered");

    // A broken chapter does not stop the book: chapters are read when shown.
    std::vector<TestEntry> broken = SimpleEpub3();
    broken[4].data = "<html><body><p>unclosed";
    opened = Open(broken);
    Check(opened.result.ok, "a book with one malformed chapter opens");

    // Missing and non-content spine items are listed as problems.
    opened = Open(Epub3("<dc:title>Gaps</dc:title>",
                        "<item id=\"a\" href=\"a.xhtml\" media-type=\"application/xhtml+xml\"/>"
                        "<item id=\"b\" href=\"gone.xhtml\" media-type=\"application/xhtml+xml\"/>"
                        "<item id=\"c\" href=\"p.png\" media-type=\"image/png\"/>"
                        "<item id=\"d\" href=\"q.png\" media-type=\"image/png\" fallback=\"a\"/>",
                        "<itemref idref=\"a\"/><itemref idref=\"b\"/><itemref idref=\"c\"/>"
                        "<itemref idref=\"d\"/><itemref idref=\"nothing\"/>",
                        {{"OEBPS/a.xhtml", Chapter("A", "")}, {"OEBPS/p.png", "png"}, {"OEBPS/q.png", "png"}}));
    Check(opened.result.ok, "a book with gaps in its spine opens");
    if (opened.result.ok) {
        const core::BookInfo& info = opened.result.book->Info();
        Check(info.spine.size() == 4 && info.problems.size() == 2 && info.problems[0].code == "missing-part" &&
                  info.problems[0].spineIndex == 1 && info.problems[1].code == "not-content" &&
                  info.problems[1].spineIndex == 2,
              "a missing part and a non-content part are named with their places");
        Check(info.spine.size() == 4 && info.spine[3].path == "OEBPS/a.xhtml",
              "a non-content item uses its fallback");
    }
}

void TestLayoutAndDirection() {
    Opened opened = Open(OneChapter("<dc:title>Fixed</dc:title><meta property=\"rendition:layout\">pre-paginated</meta>"));
    Check(opened.result.ok && opened.result.book->Info().fixedLayout &&
              core::ReportToJson(opened.result).find("\"notices\":[\"contents-from-spine\",\"fixed-layout\"]") !=
                  std::string::npos,
          "an EPUB 3 fixed-layout book opens with a notice");
    opened = Open(OneChapter(
        "<dc:title>Apple</dc:title>",
        {{"META-INF/com.apple.ibooks.display-options.xml",
          "<display_options><platform name=\"*\"><option name=\"fixed-layout\">true</option></platform></display_options>"}}));
    Check(opened.result.ok && opened.result.book->Info().fixedLayout, "Apple's fixed-layout option is read");
    opened = Open(OneChapter("<dc:title>Right</dc:title><dc:language>ar</dc:language>", {},
                             " page-progression-direction=\"rtl\""));
    Check(opened.result.ok && opened.result.book->Info().direction == core::Direction::RightToLeft &&
              core::ReportToJson(opened.result).find("\"direction\":\"rtl\"") != std::string::npos,
          "page-progression-direction rtl is read");
}

void TestBookKey() {
    const std::string first = BuildZip(SimpleEpub3());
    std::vector<TestEntry> renamed = SimpleEpub3();
    renamed.push_back({"OEBPS/extra.css", "p{}"});
    const std::string second = BuildZip(renamed);
    const core::OpenResult a = core::OpenBookBytes(first);
    const core::OpenResult b = core::OpenBookBytes(second);
    Check(a.ok && b.ok && a.book->Info().key == b.book->Info().key,
          "the key depends on the package, not on other files or the file name");
    std::vector<TestEntry> changed = SimpleEpub3();
    changed[2].data.replace(changed[2].data.find("An Invented Title"), 17, "Another Title");
    const std::string third = BuildZip(changed);
    const core::OpenResult c = core::OpenBookBytes(third);
    Check(c.ok && c.book->Info().key != a.book->Info().key, "a changed package is another book");
}

void TestPlaces() {
    Check(core::IsBookKey("0123456789abcdef") && !core::IsBookKey("0123456789ABCDEF") &&
              !core::IsBookKey("0123456789abcde") && !core::IsBookKey("0123456789abcdeg"),
          "a book key is 16 lowercase hexadecimal digits");
    Check(core::IsPlace("v1;0;;0") && core::IsPlace("v1;12;3/0/7;245") && core::IsPlace("v1;1000000;0;1000000"),
          "a place names the spine index, the element path and the offset");
    Check(!core::IsPlace("v2;0;;0") && !core::IsPlace("v1;0;0") && !core::IsPlace("v1;01;0;0") &&
              !core::IsPlace("v1;1000001;0;0") && !core::IsPlace("v1;0;1//2;0") && !core::IsPlace("v1;-1;0;0") &&
              !core::IsPlace("v1;0;a;0") && !core::IsPlace("v1;0;0;0;0") && !core::IsPlace("v1;0;0;0\n"),
          "anything else is not a place");
    std::string deep = "v1;0;0";
    for (int level = 0; level < 64; ++level) {
        deep += "/0";
    }
    Check(!core::IsPlace(deep + ";0"), "an element path deeper than 64 is refused");

    core::PlaceStore store;
    Check(store.Set("0123456789abcdef", "v1;2;0/1;5", 100) && store.Get("0123456789abcdef") == "v1;2;0/1;5",
          "a place is kept for its book");
    Check(!store.Set("not-a-key", "v1;2;0/1;5", 100) && !store.Set("0123456789abcdef", "my text", 100) &&
              store.Get("0123456789abcdef") == "v1;2;0/1;5",
          "a bad key or place changes nothing");
    store.Set("fedcba9876543210", "v1;0;;0", 101);
    store.Set("0123456789abcdef", "v1;3;;9", 102);
    Check(store.Serialize() == "fedcba9876543210\tv1;0;;0\t101\n0123456789abcdef\tv1;3;;9\t102\n",
          "the file has one line per book, the latest save last");

    core::PlaceStore loaded;
    loaded.Load("fedcba9876543210\tv1;0;;0\t101\njunk line\n0123456789abcdef\tv1;3;;9\t102\n"
                "0123456789abcdef\tv1;4;;1\t103\nabcdefabcdefabcd\tv1;0;;0\tnot-a-time\n");
    Check(loaded.Size() == 2 && loaded.Get("0123456789abcdef") == "v1;4;;1" &&
              loaded.Get("fedcba9876543210") == "v1;0;;0",
          "reading the file drops bad lines and keeps the last place for a book");

    core::PlaceStore many;
    char key[17] = {};
    for (unsigned book = 0; book < core::kMaximumPlaces + 5; ++book) {
        std::snprintf(key, sizeof key, "%016x", book);
        many.Set(key, "v1;0;;0", book);
    }
    Check(many.Size() == core::kMaximumPlaces && !many.Get("0000000000000000") && !many.Get("0000000000000004") &&
              many.Get("0000000000000005") && many.Get("00000000000003ec"),
          "at most 1,000 books are kept, the oldest dropped first");
    many.Clear();
    Check(many.Size() == 0 && many.Serialize().empty(), "clearing forgets every place");
}

// A large set of damaged books: every truncation length in steps, and bytes
// overwritten across the whole file. Opening must never crash, and every
// part of a book that opens must be readable or refused cleanly.
void TestDamagedBooks() {
    std::vector<TestEntry> entries = SimpleEpub3();
    entries.push_back({"META-INF/encryption.xml",
                       "<encryption xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\" "
                       "xmlns:enc=\"http://www.w3.org/2001/04/xmlenc#\"><enc:EncryptedData>"
                       "<enc:EncryptionMethod Algorithm=\"http://www.idpf.org/2008/embedding\"/>"
                       "<enc:CipherData><enc:CipherReference URI=\"OEBPS/f.otf\"/></enc:CipherData>"
                       "</enc:EncryptedData></encryption>",
                       true});
    entries.push_back({"OEBPS/f.otf", std::string(2000, 'f'), true});
    const std::string good = BuildZip(entries);
    std::size_t variants = 0;
    std::size_t opened = 0;
    const auto exercise = [&](const std::string& bytes) {
        ++variants;
        const core::OpenResult result = core::OpenBookBytes(bytes);
        (void)core::ReportToJson(result);
        if (!result.ok) {
            return;
        }
        ++opened;
        for (const core::SpineItem& item : result.book->Info().spine) {
            (void)result.book->ReadPart(item.path);
        }
        (void)result.book->ReadPart("OEBPS/f.otf");
        (void)result.book->ReadPart(result.book->Info().coverPath);
    };
    for (std::size_t length = 0; length < good.size(); length += 3) {
        exercise(good.substr(0, length));
    }
    std::uint32_t seed = 12345;
    for (int round = 0; round < 3000; ++round) {
        std::string bytes = good;
        for (int edit = 0; edit < 1 + round % 4; ++edit) {
            seed = seed * 1103515245u + 12345u;
            const std::size_t position = (seed >> 8) % bytes.size();
            seed = seed * 1103515245u + 12345u;
            bytes[position] = static_cast<char>(seed >> 16);
        }
        exercise(bytes);
    }
    Check(variants > 3000, "the damaged set has over 3,000 books");
    Check(opened > 0 && opened < variants, "some damaged books open and some do not");
    std::cout << "damaged books: " << variants << " tried, " << opened << " opened\n";
}

}  // namespace

int main() {
    TestSimpleBook();
    TestEpub2WithNcx();
    TestContentsFromSpine();
    TestDoctypeAndEntities();
    TestEncodings();
    TestPaths();
    TestProtectionAndFonts();
    TestLimits();
    TestStructureErrors();
    TestLayoutAndDirection();
    TestBookKey();
    TestPlaces();
    TestDamagedBooks();
    std::cout << checks << " core checks, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
