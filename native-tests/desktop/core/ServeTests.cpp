// Tests of what the reader receives from a book (docs/SPEC.md section 4):
// chapters rewritten from the allow list, style sheets with their URLs
// rewritten, SVG images, fonts and pictures, the parts that are never
// served, and the Library that maps the reader's URLs to open books. Every
// book is built in memory by TestZip, and every chapter the core writes is
// parsed again to prove it is well-formed.

#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "TestZip.h"
#include "core/Epub.h"
#include "core/Library.h"
#include "core/Serve.h"
#include "pugixml.hpp"

namespace {

namespace core = leanbook::core;
using leanbook::tests::BuildZip;
using leanbook::tests::Chapter;
using leanbook::tests::Epub3;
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

bool Has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

constexpr char kPrefix[] = "/book/1/1/";

struct Opened {
    std::string bytes;
    core::OpenResult result;
};

Opened Open(const std::vector<TestEntry>& entries) {
    Opened opened;
    opened.bytes = BuildZip(entries);
    opened.result = core::OpenBookBytes(opened.bytes);
    return opened;
}

core::ServedPart Serve(Opened& opened, const std::string& path) {
    return core::ServePart(*opened.result.book, path, kPrefix);
}

bool WellFormed(const std::string& xml) {
    pugi::xml_document document;
    return static_cast<bool>(document.load_buffer(xml.data(), xml.size()));
}

// A book with one chapter whose body is `body`, and the parts it may name.
Opened BookWith(const std::string& body, const std::string& head = "",
                std::vector<TestEntry> extra = {}) {
    const std::string chapter =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\" "
        "xml:lang=\"en\" lang=\"en\"><head><title>T</title>" +
        head + "</head><body>" + body + "</body></html>";
    std::vector<TestEntry> files = {
        {"OEBPS/Text/one.xhtml", chapter, true},
        {"OEBPS/Text/two.xhtml", Chapter("Two", "<p id=\"end\">Two</p>"), true},
        {"OEBPS/Images/Odd Name.png", "\x89PNG\r\n\x1a\nfake", false},
        {"OEBPS/Styles/book.css", "p { color: red; }", true},
        {"OEBPS/Fonts/a.otf", "OTTOfont", false},
        {"OEBPS/Scripts/a.js", "alert(1)", true},
        {"OEBPS/Media/a.mp3", "ID3", false},
        {"OEBPS/Images/pic.svg",
         "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">"
         "<script>alert(1)</script><rect width=\"5\" height=\"5\" onclick=\"x()\"/>"
         "<image xlink:href=\"http://example.com/x.png\"/><image xlink:href=\"Odd%20Name.png\"/></svg>",
         true},
    };
    for (TestEntry& entry : extra) {
        files.push_back(std::move(entry));
    }
    return Open(Epub3("<dc:title>Serve</dc:title><dc:language>en</dc:language>",
                      "<item id=\"one\" href=\"Text/one.xhtml\" media-type=\"application/xhtml+xml\"/>"
                      "<item id=\"two\" href=\"Text/two.xhtml\" media-type=\"application/xhtml+xml\"/>"
                      "<item id=\"img\" href=\"Images/Odd%20Name.png\" media-type=\"image/png\"/>"
                      "<item id=\"css\" href=\"Styles/book.css\" media-type=\"text/css\"/>"
                      "<item id=\"font\" href=\"Fonts/a.otf\" media-type=\"application/vnd.ms-opentype\"/>"
                      "<item id=\"js\" href=\"Scripts/a.js\" media-type=\"application/javascript\"/>"
                      "<item id=\"mp3\" href=\"Media/a.mp3\" media-type=\"audio/mpeg\"/>"
                      "<item id=\"svg\" href=\"Images/pic.svg\" media-type=\"image/svg+xml\"/>",
                      "<itemref idref=\"one\"/><itemref idref=\"two\"/>", files));
}

std::string ServedChapter(const std::string& body, const std::string& head = "") {
    Opened opened = BookWith(body, head);
    if (!opened.result.ok) {
        return "(book did not open)";
    }
    const core::ServedPart served = Serve(opened, "OEBPS/Text/one.xhtml");
    Check(served.status == 200 && served.contentType == "application/xhtml+xml; charset=utf-8",
          "a chapter is served as XHTML");
    Check(WellFormed(served.body), "the served chapter is well-formed: " + body.substr(0, 60));
    return served.body;
}

void TestNothingRuns() {
    const std::string body = ServedChapter(
        "<p onclick=\"x()\" onmouseover=\"y()\" ONLOAD=\"z()\">Text</p>"
        "<script>alert(1)</script><script src=\"http://example.com/a.js\"></script>"
        "<iframe src=\"two.xhtml\"></iframe><frame src=\"x\"/><object data=\"x.swf\"><p>Fallback</p></object>"
        "<embed src=\"x.swf\"/><applet code=\"x\"></applet>"
        "<form action=\"http://example.com/\"><input name=\"q\"/><button>Go</button><label>Label</label></form>"
        "<a href=\"javascript:alert(1)\">J</a><a href=\"vbscript:x\">V</a><a href=\"data:text/html,x\">D</a>"
        "<template><p>T</p></template><noscript><p>No script</p></noscript>",
        "<meta http-equiv=\"refresh\" content=\"0; url=http://example.com/\"/>"
        "<base href=\"http://example.com/\"/><script>alert(2)</script>"
        "<link rel=\"stylesheet\" href=\"http://example.com/a.css\"/>"
        "<link rel=\"prefetch\" href=\"../Styles/book.css\"/>");
    Check(!Has(body, "<script") && !Has(body, "alert("), "scripts are removed with their text");
    Check(!Has(body, "onclick") && !Has(body, "onmouseover") && !Has(body, "ONLOAD") && !Has(body, "onload"),
          "event handler attributes are removed in any letter case");
    Check(!Has(body, "<iframe") && !Has(body, "<frame") && !Has(body, "<object") && !Has(body, "<embed") &&
              !Has(body, "<applet"),
          "frames, objects, embeds and applets are removed");
    Check(Has(body, "<p>Fallback</p>"), "an object's fallback content stays");
    Check(!Has(body, "<form") && !Has(body, "<input") && !Has(body, "<button") && Has(body, "Label"),
          "forms and their controls are removed; their text stays");
    Check(!Has(body, "javascript:") && !Has(body, "vbscript:") && !Has(body, "data:text/html"),
          "script and data links lose their href");
    Check(!Has(body, "<template") && Has(body, "No script"), "templates are removed; noscript content stays");
    Check(!Has(body, "http-equiv") && !Has(body, "<base") && !Has(body, "example.com"),
          "refresh, base and remote style sheets are removed");
    Check(!Has(body, "prefetch"), "only style sheet links stay in the head");
}

void TestLinksAndPictures() {
    const std::string body = ServedChapter(
        "<p><a href=\"two.xhtml#end\">In</a> <a href=\"#here\" id=\"here\">Here</a> "
        "<a href=\"https://example.org/page?q=1\">Web</a> <a href=\"mailto:a@example.org\">Mail</a> "
        "<a href=\"ftp://example.org/x\">Ftp</a> <a href=\"//example.org/x\">Net</a> "
        "<a href=\"missing.xhtml\">Missing</a> <a href=\"../../../../etc/passwd\">Out</a></p>"
        "<img src=\"../images/odd%20name.PNG\" alt=\"case\"/>"
        "<img src=\"http://example.com/x.png\" alt=\"remote\"/>"
        "<img src=\"data:image/png;base64,iVBORw0KGgo=\" alt=\"data\"/>"
        "<img src=\"data:text/html;base64,PGI+\" alt=\"html\"/>"
        "<img src=\"../../../outside.png\" alt=\"out\"/>"
        "<img src=\"../Scripts/a.js\" alt=\"script\"/>"
        "<img srcset=\"http://example.com/2x.png 2x\" alt=\"set\"/>");
    Check(Has(body, "href=\"/book/1/1/OEBPS/Text/two.xhtml#end\" data-leanbook-link=\"internal\""),
          "a link into the book names the part under the book's URL");
    Check(Has(body, "href=\"#here\" data-leanbook-link=\"fragment\""), "a link inside the chapter stays");
    Check(Has(body, "href=\"https://example.org/page?q=1\" data-leanbook-link=\"external\""),
          "a web link stays a link, marked for the browser");
    Check(Has(body, "href=\"mailto:a@example.org\" data-leanbook-link=\"external\""), "a mail link stays");
    Check(!Has(body, "ftp:") && !Has(body, "//example.org/x\""), "other schemes and network paths lose href");
    Check(!Has(body, "missing.xhtml") && !Has(body, "passwd"),
          "a link to a missing part or out of the book loses its href");
    Check(Has(body, "src=\"/book/1/1/OEBPS/Images/Odd%20Name.png\" alt=\"case\""),
          "a picture named in other letter case and encoding is found");
    Check(Has(body, "alt=\"remote\"") && !Has(body, "example.com"), "a remote picture loses its source");
    Check(Has(body, "src=\"data:image/png;base64,iVBORw0KGgo=\""), "a data: picture stays");
    Check(!Has(body, "data:text/html"), "a data: URL that is not a picture is dropped");
    Check(Has(body, "alt=\"out\"") && !Has(body, "outside.png"), "a picture outside the book is dropped");
    Check(!Has(body, "a.js"), "a script is never a picture");
    Check(!Has(body, "srcset=") && Has(body, "alt=\"set\""), "srcset is dropped");
}

void TestStyles() {
    const std::string body = ServedChapter(
        "<p style=\"background: url(http://example.com/x.png); color: blue\">Styled</p>"
        "<p style=\"background: u\\72 l(http://example.com/escaped.png)\">Escaped</p>",
        "<link rel=\"stylesheet\" type=\"text/css\" href=\"../Styles/book.css\"/>"
        "<style>@import \"http://example.com/i.css\"; @import url('../Styles/book.css');"
        "body { background-image: image-set(\"http://example.com/a.png\" 1x); }"
        "p { background: url( \"../Images/Odd Name.png\" ) }</style>");
    Check(Has(body, "<link rel=\"stylesheet\" type=\"text/css\" href=\"/book/1/1/OEBPS/Styles/book.css\"/>"),
          "the book's style sheet is linked under the book's URL");
    Check(Has(body, "color: blue") && !Has(body, "example.com"),
          "style attributes keep their rules but lose remote URLs, however escaped");
    Check(Has(body, "url(\"/book/1/1/OEBPS/Styles/book.css\")"), "@import of a book style sheet is rewritten");
    Check(Has(body, "url(\"/book/1/1/OEBPS/Images/Odd%20Name.png\")"), "a book picture in CSS is rewritten");
    Check(Has(body, "image-set(none 1x)"), "image-set strings are URLs too");
    Check(Has(body, "@import none;") && !Has(body, "url(\"\")"),
          "an unusable URL becomes none, never url(\"\"), which Chromium still records as a resource");

    Opened opened = BookWith("<p>x</p>", "",
                             {{"OEBPS/Styles/two.css",
                               "@font-face { font-family: A; src: url(../Fonts/a.otf), url(http://example.com/b.woff); }\n"
                               "@font-face { font-family: B; src: src(http://example.com/c.woff); }\n"
                               "/* url(http://example.com/comment) */ div { content: \"url(http://kept-as-text)\"; }",
                               true}});
    const core::ServedPart css = Serve(opened, "OEBPS/Styles/two.css");
    Check(css.status == 200 && css.contentType == "text/css; charset=utf-8", "a style sheet is served as CSS");
    Check(Has(css.body, "src: url(\"/book/1/1/OEBPS/Fonts/a.otf\"), none;"),
          "a style sheet's own URLs resolve from its folder; remote ones become none");
    Check(Has(css.body, "font-family: B; src: none;") && !Has(css.body, "c.woff"),
          "src() without a string is not a URL and becomes none");
    Check(Has(css.body, "\"url(http://kept-as-text)\""), "a string that only looks like a URL stays text");
}

void TestSvgAndMath() {
    const std::string body = ServedChapter(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 10 10\">"
        "<script>alert(1)</script><foreignObject><p>F</p></foreignObject>"
        "<animate attributeName=\"href\" to=\"javascript:alert(1)\"/>"
        "<rect width=\"5\" height=\"5\" fill=\"url(#g)\" onload=\"x()\"/>"
        "<rect width=\"5\" height=\"5\" fill=\"url(http://example.com/f.svg#g)\"/>"
        "<image xlink:href=\"../Images/Odd%20Name.png\" width=\"5\" height=\"5\"/>"
        "<use xlink:href=\"http://example.com/s.svg#x\"/><use xlink:href=\"#local\"/></svg>"
        "<math xmlns=\"http://www.w3.org/1998/Math/MathML\" href=\"http://example.com/\">"
        "<mi>x</mi><annotation-xml encoding=\"text/html\"><p>H</p></annotation-xml></math>");
    Check(!Has(body, "<script") && !Has(body, "foreignObject") && !Has(body, "animate"),
          "SVG scripts, foreign objects and animations are removed");
    Check(Has(body, "fill=\"url(#g)\"") && !Has(body, "example.com"),
          "SVG keeps references inside the document and loses remote ones");
    Check(Has(body, "xlink:href=\"/book/1/1/OEBPS/Images/Odd%20Name.png\""), "an SVG image in the book is rewritten");
    Check(Has(body, "<use xlink:href=\"#local\"/>"), "SVG use keeps a local reference only");
    Check(Has(body, "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>x</mi></math>"),
          "MathML stays, without href or annotation-xml");

    // MathML keeps most attributes, so its handlers need the event-handler
    // rule itself, not only an allow list.
    const std::string handlers = ServedChapter(
        "<math xmlns=\"http://www.w3.org/1998/Math/MathML\" onclick=\"x()\" display=\"block\">"
        "<mi onmouseover=\"y()\" ONFOCUS=\"z()\">x</mi></math>"
        "<svg xmlns=\"http://www.w3.org/2000/svg\" onload=\"x()\"><g onclick=\"y()\"/></svg>");
    Check(!Has(handlers, "onclick") && !Has(handlers, "onmouseover") && !Has(handlers, "ONFOCUS") &&
              !Has(handlers, "onload") && Has(handlers, "display=\"block\""),
          "MathML and SVG elements lose their event handlers and keep their other attributes");

    Opened opened = BookWith("<p>x</p>");
    const core::ServedPart svg = Serve(opened, "OEBPS/Images/pic.svg");
    Check(svg.status == 200 && svg.contentType == "image/svg+xml; charset=utf-8", "an SVG picture is served");
    Check(WellFormed(svg.body) && !Has(svg.body, "script") && !Has(svg.body, "onclick") &&
              !Has(svg.body, "example.com") && Has(svg.body, "/book/1/1/OEBPS/Images/Odd%20Name.png"),
          "an SVG picture is rewritten from the SVG allow list");
}

void TestTextAndStructure() {
    const std::string body = ServedChapter(
        "<p>A&nbsp;B&hellip; &custom; &amp; &lt;</p>"
        "<epub:switch><epub:case required-namespace=\"x\"><p>Case</p></epub:case>"
        "<epub:default><p>Default</p></epub:default></epub:switch>"
        "<section epub:type=\"chapter\" dir=\"rtl\" lang=\"ar\"><P>Upper</P></section>"
        "<p>\x01\x02" "Control</p>");
    Check(Has(body, "A\xC2\xA0" "B\xE2\x80\xA6"), "HTML named entities become their characters");
    Check(Has(body, "&amp;custom;"), "an entity the book defines stays as text");
    Check(Has(body, "<p>Default</p>") && !Has(body, "Case"), "epub:switch shows its default");
    Check(Has(body, "epub:type=\"chapter\"") && Has(body, "dir=\"rtl\"") && Has(body, "lang=\"ar\""),
          "epub:type, dir and lang stay");
    Check(Has(body, "<p>Upper</p>"), "upper-case element names are read as XHTML");
    Check(Has(body, "<p>Control</p>"), "control characters that XML cannot hold are dropped");
    Check(Has(body, "xml:lang=\"en\" lang=\"en\""), "the chapter's language stays on its root");

    const std::string vertical = ServedChapter(
        "<p>縦書き</p>", "<style>html { writing-mode: vertical-rl; -epub-writing-mode: vertical-rl; }</style>");
    Check(Has(vertical, "writing-mode: vertical-rl"), "vertical writing in a book's style stays");
}

void TestBrokenChapter() {
    const std::string broken =
        "<?xml version=\"1.0\"?><html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>B</title></head>"
        "<body><h1>Broken</h1><p>Before the break <b>bold<p>never closed";
    Opened opened = Open(Epub3("<dc:title>B</dc:title>",
                               "<item id=\"b\" href=\"b.xhtml\" media-type=\"application/xhtml+xml\"/>",
                               "<itemref idref=\"b\"/>", {{"OEBPS/b.xhtml", broken, true}}));
    Check(opened.result.ok, "a book with a broken chapter opens");
    if (!opened.result.ok) {
        return;
    }
    const core::ServedPart served = Serve(opened, "OEBPS/b.xhtml");
    Check(served.status == 200, "a broken chapter is still served");
    Check(WellFormed(served.body), "a broken chapter is served well-formed");
    Check(Has(served.body, "data-leanbook-broken=\"1\""), "a broken chapter is marked as broken");
    Check(Has(served.body, "<h1>Broken</h1>") && Has(served.body, "Before the break"),
          "a broken chapter shows what was read before the break");

    Opened garbage = Open(Epub3("<dc:title>G</dc:title>",
                                "<item id=\"g\" href=\"g.xhtml\" media-type=\"application/xhtml+xml\"/>",
                                "<itemref idref=\"g\"/>", {{"OEBPS/g.xhtml", "not xml at all <<<", true}}));
    const core::ServedPart empty = Serve(garbage, "OEBPS/g.xhtml");
    Check(empty.status == 200 && WellFormed(empty.body) && Has(empty.body, "data-leanbook-broken"),
          "a chapter with no XML at all is served as an empty, marked page");
}

void TestServedTypes() {
    Opened opened = BookWith("<p>x</p>");
    const core::ServedPart font = Serve(opened, "OEBPS/Fonts/a.otf");
    Check(font.status == 200 && font.contentType == "font/otf" && font.body == "OTTOfont",
          "a font with an old media type is served as font/otf");
    const core::ServedPart picture = Serve(opened, "OEBPS/Images/odd name.PNG");
    Check(picture.status == 200 && picture.contentType == "image/png", "a picture is served in any letter case");
    Check(Serve(opened, "OEBPS/Scripts/a.js").status == 404, "a script is never served");
    Check(Serve(opened, "OEBPS/Media/a.mp3").status == 404, "audio is not served");
    Check(Serve(opened, "OEBPS/content.opf").status == 404, "the package document is not served");
    Check(Serve(opened, "META-INF/container.xml").status == 404, "the container is not served");
    Check(Serve(opened, "../OEBPS/Text/one.xhtml").status == 404, "a path out of the archive is not served");
    Check(Serve(opened, "OEBPS/Text/none.xhtml").status == 404, "a missing part is 404");
}

void TestLibrary() {
    unsigned tab = 0;
    unsigned generation = 0;
    std::string path;
    Check(core::ParseBookPath("book/3/1/OEBPS/Text/ch%201.xhtml", &tab, &generation, &path) && tab == 3 &&
              generation == 1 && path == "OEBPS/Text/ch 1.xhtml",
          "a book URL path gives its tab, generation and decoded archive path");
    Check(!core::ParseBookPath("book/0/1/a", &tab, &generation, &path), "tab 0 is not a tab");
    Check(!core::ParseBookPath("book/01/1/a", &tab, &generation, &path), "numbers have no leading zero");
    Check(!core::ParseBookPath("book/1/1/", &tab, &generation, &path), "an empty archive path is refused");
    Check(!core::ParseBookPath("book/1/1/a%00b", &tab, &generation, &path), "an encoded NUL is refused");
    Check(!core::ParseBookPath("book/1/1/a%5Cb", &tab, &generation, &path), "an encoded backslash is refused");
    Check(!core::ParseBookPath("book/x/1/a", &tab, &generation, &path), "a tab must be a number");
    Check(!core::ParseBookPath("assets/1/1/a", &tab, &generation, &path), "only book/ paths are books");

    Opened first = BookWith("<p>First</p>");
    Opened second = BookWith("<p>Second</p>");
    core::Library library;
    const std::string message = library.Open(std::make_unique<core::MemorySource>(first.bytes), "first.epub");
    Check(Has(message, "{\"type\":\"book\",\"tab\":1,\"base\":\"/book/1/1/\",\"fileName\":\"first.epub\""),
          "opening a book gives the reader its tab and base URL");
    Check(library.Serve("book/1/1/OEBPS/Text/one.xhtml").status == 200, "the active tab is served");
    Check(library.Serve("book/1/2/OEBPS/Text/one.xhtml").status == 404, "another generation is not served");
    library.Open(std::make_unique<core::MemorySource>(second.bytes), "second.epub");
    Check(library.Serve("book/1/1/OEBPS/Text/one.xhtml").status == 404, "an inactive tab is not served");
    Check(library.Serve("book/2/1/OEBPS/Text/one.xhtml").status == 200, "the new book is the active tab");
    Check(library.Activate(1) && library.Serve("book/1/1/OEBPS/Text/one.xhtml").status == 200,
          "activating a tab serves it again");
    library.Close(1);
    Check(library.Serve("book/1/1/OEBPS/Text/one.xhtml").status == 404 && !library.Activate(1),
          "a closed book is never served again");

    const std::string notBook = library.Open(
        std::make_unique<core::MemorySource>(std::string_view("not a zip")), "x\"y.epub");
    Check(Has(notBook, "\"type\":\"bookError\"") && Has(notBook, "\"code\":\"not-a-book\"") && Has(notBook, "x\\\"y.epub"),
          "a file that is not a book gives an error message with its escaped name");
    Check(Has(core::Library::OpenFailedMessage("a.epub"), "\"code\":\"read-failed\""),
          "a file that cannot be read gives read-failed");
    Check(Has(library.Open(nullptr, "b.epub"), "\"code\":\"read-failed\""), "no source gives read-failed");

    // A saved place goes with its book, found by the book's key.
    core::PlaceStore places;
    places.Set(first.result.book->Info().key, "v1;0;0/1;12", 5);
    Check(Has(library.Open(std::make_unique<core::MemorySource>(first.bytes), "moved.epub", &places),
              "\"fileName\":\"moved.epub\",\"place\":\"v1;0;0/1;12\",\"report\""),
          "a saved place goes with its book, whatever the file is called");
    core::PlaceStore others;
    others.Set("0123456789abcdef", "v1;3;;0", 6);
    Check(!Has(library.Open(std::make_unique<core::MemorySource>(second.bytes), "second.epub", &others), "\"place\""),
          "a book with no saved place opens without one");
}

}  // namespace

int main() {
    TestNothingRuns();
    TestLinksAndPictures();
    TestStyles();
    TestSvgAndMath();
    TestTextAndStructure();
    TestBrokenChapter();
    TestServedTypes();
    TestLibrary();
    std::cout << checks << " serve checks, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
