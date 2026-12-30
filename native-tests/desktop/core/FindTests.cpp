// Tests of Find across a book (src/core/Find.h, docs/SPEC.md section 10):
// how a query is folded, which text of a chapter is searched, the order and
// numbering of matches, their context, the limits, and the message the
// reader receives. The folding cases are shared with the reader's own test
// (tests/fixtures/find-cases.txt). Find must see the text the reader
// shows, so its results are also compared with a plain search over each
// chapter as served, in a book of difficult chapters and in every book of a
// folder named on the command line.

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "TestZip.h"
#include "core/Epub.h"
#include "core/Find.h"
#include "core/Library.h"
#include "core/Serve.h"
#include "pugixml.hpp"

#ifndef LEANBOOK_FIND_CASES
#error "LEANBOOK_FIND_CASES must name tests/fixtures/find-cases.txt"
#endif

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

void AppendUtf8(std::string& output, unsigned value) {
    if (value < 0x80) {
        output += static_cast<char>(value);
    } else if (value < 0x800) {
        output += static_cast<char>(0xC0 | (value >> 6));
        output += static_cast<char>(0x80 | (value & 0x3F));
    } else {
        output += static_cast<char>(0xE0 | (value >> 12));
        output += static_cast<char>(0x80 | ((value >> 6) & 0x3F));
        output += static_cast<char>(0x80 | (value & 0x3F));
    }
}

std::string Unescape(const std::string& text) {
    std::string output;
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == '\\' && index + 1 < text.size()) {
            const char next = text[index + 1];
            if (next == 't') {
                output += '\t';
                ++index;
                continue;
            }
            if (next == '\\') {
                output += '\\';
                ++index;
                continue;
            }
            if (next == 'u' && index + 5 < text.size()) {
                AppendUtf8(output, static_cast<unsigned>(std::stoul(text.substr(index + 2, 4), nullptr, 16)));
                index += 5;
                continue;
            }
        }
        output += text[index];
    }
    return output;
}

void TestFolding() {
    std::ifstream file(LEANBOOK_FIND_CASES, std::ios::binary);
    Check(static_cast<bool>(file), "the folding cases can be read");
    std::string line;
    int cases = 0;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const std::size_t tab = line.find('\t');
        Check(tab != std::string::npos, "a folding case has a tab: " + line);
        if (tab == std::string::npos) {
            continue;
        }
        const std::string query = Unescape(line.substr(0, tab));
        const std::string expected = Unescape(line.substr(tab + 1));
        const std::string folded = core::FoldQueryForFind(query);
        Check(folded == expected, "folding " + line + " gives [" + folded + "]");
        ++cases;
    }
    Check(cases >= 15, "the folding cases are all read");
    Check(core::FoldForFind(U'Q') == U'q' && core::FoldForFind(0x130) == 0x130 &&
              core::FoldForFind(0x3A2) == 0x3A2 && core::FoldForFind(0xD7) == 0xD7,
          "single characters fold as listed, and gaps in the ranges do not");
}

struct Opened {
    std::string bytes;
    core::OpenResult result;
};

std::string Page(const std::string& title, const std::string& body) {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
           "<html xmlns=\"http://www.w3.org/1999/xhtml\" xml:lang=\"en\" lang=\"en\"><head><title>" +
           title + "</title><style>p.lantern { color: red; }</style></head><body>" + body + "</body></html>";
}

// Three chapters with the word, one without it, one non-linear chapter
// with it, and one the archive lacks.
Opened FindBook() {
    const std::vector<TestEntry> files = {
        {"OEBPS/Text/one.xhtml",
         Page("Lantern",
              "<h1>The Lantern</h1>\n<p class=\"lantern\" title=\"lantern\">A lantern by the harbour. "
              "Lanterns!</p>\n<p>LANTERN<span>s</span>   again</p>"
              "<style>.lantern { }</style><script>lantern();</script>"),
         true},
        {"OEBPS/Text/two.xhtml", Page("Two", "<p>Nothing to see here.</p>"), true},
        {"OEBPS/Text/three.xhtml",
         Page("Three", "<p>A lan&#173;tern with a soft hyphen, and further along the line, a &#8220;lantern&#8221; in quotes.</p>"
                       "<p>aaaa</p><svg xmlns=\"http://www.w3.org/2000/svg\"><title>lantern</title></svg>"),
         true},
        {"OEBPS/Text/notes.xhtml", Page("Notes", "<p>A note on the lantern.</p>"), true},
    };
    const std::string manifest =
        "<item id=\"one\" href=\"Text/one.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"two\" href=\"Text/two.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"gone\" href=\"Text/gone.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"three\" href=\"Text/three.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"notes\" href=\"Text/notes.xhtml\" media-type=\"application/xhtml+xml\"/>";
    const std::string spine =
        "<itemref idref=\"one\"/><itemref idref=\"two\"/><itemref idref=\"gone\"/>"
        "<itemref idref=\"three\"/><itemref idref=\"notes\" linear=\"no\"/>";
    Opened opened;
    opened.bytes = BuildZip(Epub3("<dc:title>Find</dc:title>", manifest, spine, files));
    opened.result = core::OpenBookBytes(opened.bytes);
    return opened;
}

void TestFindInBook() {
    Opened opened = FindBook();
    Check(opened.result.ok, "the find book opens");
    if (!opened.result.ok) {
        return;
    }
    core::Book& book = *opened.result.book;

    const core::FindResult found = core::FindInBook(book, "  LANTERN ");
    Check(found.ok && !found.truncated, "a query with spaces around it is found");
    Check(found.matches.size() == 7, "seven matches: four, none, two, one; got " +
                                         std::to_string(found.matches.size()));
    Check(found.chapters == 3, "three chapters have a match");
    if (found.matches.size() == 7) {
        const auto& m = found.matches;
        Check(m[0].spineIndex == 0 && m[0].ordinal == 0 && m[0].match == "Lantern" && m[0].before == "The ",
              "the heading's word comes first, with the text before it");
        Check(m[1].ordinal == 1 && m[1].match == "lantern" && m[1].before == "The Lantern A ",
              "a line break counts as one space");
        Check(m[2].ordinal == 2 && m[2].match == "Lantern" && m[2].after.rfind("s! LANTERNs again", 0) == 0,
              "matches are numbered in order and keep the book's case");
        Check(m[3].ordinal == 3 && m[3].match == "LANTERN" && m[3].after == "s again",
              "text in a style or script element is not searched, and a run of spaces is one");
        Check(m[4].spineIndex == 3 && m[4].ordinal == 0 && m[4].match == "lantern",
              "a soft hyphen inside a word is left out; a missing chapter is skipped");
        Check(m[5].spineIndex == 3 && m[5].ordinal == 1 && m[5].before.rfind("\xE2\x80\xA6", 0) == 0,
              "context cut at 40 characters starts with an ellipsis");
        Check(m[6].spineIndex == 4 && m[6].ordinal == 0, "a non-linear chapter is searched too");
    }

    const core::FindResult across = core::FindInBook(book, "lanterns again");
    Check(across.matches.size() == 1 && across.matches[0].match == "LANTERNs again",
          "a match can cross elements");
    const core::FindResult quoted = core::FindInBook(book, "\"lantern\"");
    Check(quoted.matches.size() == 1 && quoted.matches[0].match == "\xE2\x80\x9C" "lantern" "\xE2\x80\x9D",
          "straight quotes find curly ones");
    const core::FindResult runs = core::FindInBook(book, "aa");
    Check(runs.matches.size() == 2, "matches do not overlap");
    Check(core::FindInBook(book, "lantern();").matches.empty(), "scripts are never searched");
    Check(core::FindInBook(book, "color").matches.empty(), "style sheets are never searched");
    Check(core::FindInBook(book, "harbour. lanterns").matches.size() == 1, "punctuation is kept");

    const core::FindResult limited = core::FindInBook(book, "lantern", 2);
    Check(limited.ok && limited.truncated && limited.matches.size() == 2 && limited.chapters == 1,
          "the result limit stops the search and says so");
    const core::FindResult exact = core::FindInBook(book, "lantern", 7);
    Check(!exact.truncated && exact.matches.size() == 7, "exactly the limit is not truncated");

    Check(!core::FindInBook(book, "").ok, "an empty query is refused");
    Check(!core::FindInBook(book, " \t\xC2\xAD ").ok, "a query of spaces and soft hyphens is refused");
    Check(core::FindInBook(book, std::string(200, 'a')).ok, "200 characters are allowed");
    Check(!core::FindInBook(book, std::string(201, 'a')).ok, "201 characters are refused");
    Check(!core::FindInBook(book, std::string(1001, ' ') + "a").ok, "more than 1,000 bytes are refused");
    Check(core::FindInBook(book, "\xFF\xFE").ok, "invalid UTF-8 in a query is searched as replacement characters");

    const std::string json = core::FindResultToJson(core::FindInBook(book, "\"lantern\""), 7);
    Check(Has(json, "{\"type\":\"findResults\",\"id\":7,\"ok\":true,\"truncated\":false,\"chapters\":1,\"results\":[{"
                    "\"spine\":3,\"ordinal\":0,"),
          "the message names the chapter by its spine index: " + json);
    Check(Has(json, "\"match\":\"\xE2\x80\x9C" "lantern" "\xE2\x80\x9D\""), "the message has the match");
    Check(Has(core::FindResultToJson(core::FindResult{}, 3),
              "{\"type\":\"findResults\",\"id\":3,\"ok\":false,\"truncated\":false,\"chapters\":0,\"results\":[]}"),
          "a refused query gives an empty message");

    core::Library library;
    const std::string message = library.Open(std::make_unique<core::MemorySource>(opened.bytes), "find.epub");
    Check(Has(message, "\"tab\":1"), "the library opens the find book as tab 1");
    Check(Has(library.Find(1, "lantern", 9), "\"id\":9,\"ok\":true,\"truncated\":false,\"chapters\":3"),
          "the library finds in a tab's book");
    Check(Has(library.Find(2, "lantern", 9), "\"ok\":false"), "an unknown tab finds nothing");
}

// A chapter's text by the rules in Find.h, read from what the reader is
// served, one character at a time. Slow and simple on purpose.
struct ServedText {
    std::u32string display;
    std::u32string folded;

    void Add(const char* text) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(text);
        while (*bytes != 0) {
            char32_t value = *bytes++;
            // A served chapter has whole UTF-8 sequences.
            const int more = value >= 0xF0 ? 3 : value >= 0xE0 ? 2 : value >= 0xC0 ? 1 : 0;
            if (more > 0) {
                value &= 0x3Fu >> more;
            }
            for (int index = 0; index < more; ++index) {
                value = (value << 6) | (*bytes++ & 0x3Fu);
            }
            if ((value >= 0xD800 && value <= 0xDFFF) || value > 0x10FFFF) {
                // A reference such as &#xD800; names no character, and each
                // of its bytes counts as one that cannot be read.
                for (int index = 0; index <= more; ++index) {
                    AddOne(0xFFFD);
                }
                continue;
            }
            AddOne(value);
        }
    }

    void AddOne(char32_t value) {
        const char32_t fold = core::FoldForFind(value);
        if (fold == 0 || (fold == U' ' && !folded.empty() && folded.back() == U' ')) {
            return;
        }
        display.push_back(fold == U' ' ? U' ' : value);
        folded.push_back(fold);
    }

    void Walk(pugi::xml_node parent) {
        const char* colon = std::strrchr(parent.name(), ':');
        const std::string name = colon != nullptr ? colon + 1 : parent.name();
        const bool skipped = name == "style" || name == "script" || name == "title";
        for (pugi::xml_node child : parent.children()) {
            if (child.type() == pugi::node_element) {
                Walk(child);
            } else if (!skipped && (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata)) {
                Add(child.value());
            }
        }
    }
};

std::string Utf8(const std::u32string& text) {
    std::string output;
    for (const char32_t character : text) {
        if (character < 0x10000) {
            AppendUtf8(output, static_cast<unsigned>(character));
        } else {
            output += static_cast<char>(0xF0 | (character >> 18));
            output += static_cast<char>(0x80 | ((character >> 12) & 0x3F));
            output += static_cast<char>(0x80 | ((character >> 6) & 0x3F));
            output += static_cast<char>(0x80 | (character & 0x3F));
        }
    }
    return output;
}

// Every match of an already folded query, with no limit.
core::FindResult FindInServed(core::Book& book, const std::u32string& query) {
    core::FindResult result;
    result.ok = true;
    const std::vector<core::SpineItem>& spine = book.Info().spine;
    for (std::size_t index = 0; index < spine.size(); ++index) {
        const core::ServedPart served = core::ServePart(book, spine[index].path, "/find/");
        if (spine[index].missing || served.contentType != "application/xhtml+xml; charset=utf-8") {
            continue;
        }
        pugi::xml_document document;
        document.load_buffer(served.body.data(), served.body.size(),
                             pugi::parse_default | pugi::parse_ws_pcdata, pugi::encoding_utf8);
        ServedText text;
        text.Walk(document.document_element().child("body"));
        std::size_t ordinal = 0;
        for (std::size_t at = text.folded.find(query); at != std::u32string::npos;
             at = text.folded.find(query, at + query.size())) {
            const std::size_t end = at + query.size();
            const std::size_t from = at > 40 ? at - 40 : 0;
            core::FindMatch match;
            match.spineIndex = static_cast<int>(index);
            match.ordinal = ordinal++;
            match.before = (from > 0 ? "\xE2\x80\xA6" : "") + Utf8(text.display.substr(from, at - from));
            match.match = Utf8(text.display.substr(at, query.size()));
            match.after = Utf8(text.display.substr(end, 40)) + (end + 40 < text.display.size() ? "\xE2\x80\xA6" : "");
            result.matches.push_back(std::move(match));
        }
        result.chapters += ordinal > 0 ? 1 : 0;
    }
    return result;
}

std::size_t CompareWithServed(core::Book& book, const std::string& name) {
    // Single letters and a space meet nearly every character of a book in a
    // match or its context.
    static const std::u32string kQueries[] = {U"e", U"a", U" ", U"the ", U"\u0627", U"\u3002", U"\uFFFD", U"zzqqxx"};
    std::size_t matches = 0;
    for (const std::u32string& query : kQueries) {
        std::string text = Utf8(query);
        if (query == U" ") {
            continue;  // Find refuses a query of spaces
        }
        if (query == U"the ") {
            text = "THE";  // spaces at the ends of a query are dropped
        }
        const core::FindResult expected = FindInServed(book, query == U"the " ? U"the" : query);
        const core::FindResult found = core::FindInBook(book, text, 100000000);
        Check(core::FindResultToJson(found, 1) == core::FindResultToJson(expected, 1),
              name + ": searching [" + text + "] gives what the served chapters hold (" +
                  std::to_string(found.matches.size()) + " and " + std::to_string(expected.matches.size()) + ")");
        matches += expected.matches.size();
    }
    return matches;
}

std::string Nested(int depth, const std::string& text) {
    std::string output;
    for (int index = 0; index < depth; ++index) {
        output += "<div>";
    }
    output += text;
    for (int index = 0; index < depth; ++index) {
        output += "</div>";
    }
    return output;
}

std::string Utf16(const std::string& ascii) {
    std::string output = "\xFF\xFE";
    for (const char character : ascii) {
        output += character;
        output += '\0';
    }
    return output;
}

void TestFindSeesWhatIsServed() {
    const std::string html = "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\">";
    const std::vector<std::pair<const char*, std::string>> chapters = {
        {"markup", Page("Markup", "text e<!-- comment e -->e<![CDATA[ cdata e < & > ]]>e<?target e?>e&amp;e&lt;e&#101;&#x65;"
                                  "&eacute;&nbsp;e&unknown;e<br/>e<b>E</b><i> e </i>\r\n\t e")},
        {"removed", Page("Removed", "<form><p>e form</p><input value=\"e\"/><button>e button</button><select><option>e</option>"
                                    "</select></form><script>e</script><style>e{}</style><title>e title</title>"
                                    "<iframe>e frame</iframe><object>e object</object><video>e video<p>e</p></video>"
                                    "<noscript>e noscript</noscript><template>e template</template><custom>e custom</custom>")},
        {"svg", Page("Svg", "<svg xmlns=\"http://www.w3.org/2000/svg\"><title>e</title><desc>e desc</desc><text>e <tspan>e</tspan>"
                            "</text><style>e</style><script>e</script><foreignObject>e</foreignObject></svg><svg><text>e</text></svg>"
                            "<s:svg xmlns:s=\"http://www.w3.org/2000/svg\"><s:title>e</s:title><s:text>e</s:text></s:svg>")},
        {"math", Page("Math", "<math xmlns=\"http://www.w3.org/1998/Math/MathML\"><mi>e</mi><unknown>e</unknown><semantics>"
                              "<annotation>e</annotation><annotation-xml>e</annotation-xml></semantics></math>")},
        {"switch", html + "<head/><body>e<epub:switch><epub:case>e case</epub:case><epub:default>e default</epub:default>"
                          "</epub:switch><epub:trigger>e</epub:trigger><epub:other>e other</epub:other>"
                          "<x:p xmlns:x=\"http://www.w3.org/1999/xhtml\">e</x:p><x:p xmlns:x=\"urn:x\">e</x:p></body></html>"},
        {"upper", "<HTML><HEAD><TITLE>e</TITLE></HEAD><BODY><P>E e</P><STYLE>e</STYLE><SCRIPT>e</SCRIPT></BODY></HTML>"},
        {"bodies", html + "<body>e one</body><p>e between</p><body>e two</body></html>"},
        {"bare", "<div>e with no html</div>"},
        {"broken", Page("Broken", "<p>e before</p><p>e open <b>e</p><p>e after</p>")},
        {"twice", Page("Twice", "<p id=\"a\" id=\"b\">e</p><p>e</p>")},
        {"empty", ""},
        {"noroot", "e e e"},
        {"deep", Page("Deep", Nested(250, "e") + Nested(260, "e") + Nested(400, "e") + "<p>e</p>")},
        {"latin", "<?xml version=\"1.0\" encoding=\"iso-8859-1\"?>" + html + "<body>\xC9t\xE9 e \x93 e \x81</body></html>"},
        {"utf16", Utf16(html + "<body>e utf 16 e</body></html>")},
        {"invalid", Page("Invalid", "e\xFF" "e\xC3" "e\xED\xA0\x80" "e\xF0\x9F\x8F\xAE" "e\x01\x0B\x1F" "e\xEF\xBF\xBE" "e\xEF\xBF\xBF" "e"
                                    "\xEF\xBF\xBD\xC0\x80\xE2\x82")},
        {"spaces", Page("Spaces", "  <p> \n e \t</p> \xE3\x80\x80<p> \xC2\xA0 e</p>\xC2\xAD\xE2\x80\x8B <p>\xC2\xAD e</p>  ")},
        {"scripts", Page("Scripts", "\xD8\xA7\xD9\x84\xD8\xA7 \xD0\x9F\xD1\x80\xD0\x98 \xCE\xA3\xCF\x82 "
                                    "\xE5\x90\xBE\xE8\xBC\xA9\xE3\x80\x82\xE3\x80\x82 \xC4\xB0\xC5\xB8 e")},
        {"nul", Page("Nul", "<p>e&#0;e</p><p>e&#1;e&#xFFFE;e&#xD800;e&#x1F3EE;e</p>")},
    };
    std::vector<TestEntry> files;
    std::string manifest;
    std::string spine;
    for (const auto& [id, text] : chapters) {
        const std::string name = id;
        files.push_back({"OEBPS/" + name + ".xhtml", text, true});
        manifest += "<item id=\"" + name + "\" href=\"" + name + ".xhtml\" media-type=\"application/xhtml+xml\"/>";
        spine += "<itemref idref=\"" + name + "\"/>";
    }
    files.push_back({"OEBPS/old.html", "<html><body>e as text/html</body></html>", true});
    files.push_back({"OEBPS/plain.txt", "e as plain text", true});
    files.push_back({"OEBPS/pic.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\"><text>e in a picture</text></svg>", true});
    manifest += "<item id=\"old\" href=\"old.html\" media-type=\"text/html\"/>"
                "<item id=\"plain\" href=\"plain.txt\" media-type=\"text/plain\"/>"
                "<item id=\"pic\" href=\"pic.svg\" media-type=\"image/svg+xml\"/>";
    spine += "<itemref idref=\"old\"/><itemref idref=\"plain\"/><itemref idref=\"pic\"/>";
    const std::string bytes = BuildZip(Epub3("<dc:title>Hard</dc:title>", manifest, spine, files));
    core::OpenResult opened = core::OpenBookBytes(bytes);
    Check(opened.ok, "the book of difficult chapters opens");
    if (opened.ok) {
        const std::size_t matches = CompareWithServed(*opened.book, "difficult chapters");
        Check(matches > 60, "the difficult chapters have text to find; got " + std::to_string(matches));
    }
}

void TestFindInFolder(const char* folder) {
    std::vector<std::filesystem::path> paths;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() == ".epub") {
            paths.push_back(entry.path());
        }
    }
    std::sort(paths.begin(), paths.end());
    std::size_t books = 0;
    for (const std::filesystem::path& path : paths) {
        core::OpenResult opened = core::OpenBookFile(path);
        if (opened.ok) {
            CompareWithServed(*opened.book, path.filename().string());
            ++books;
        }
    }
    Check(books >= 10, "the folder has books to search; got " + std::to_string(books));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        TestFindInFolder(argv[1]);
        std::cout << checks << " find checks, " << failures << " failed\n";
        return failures == 0 ? 0 : 1;
    }
    TestFolding();
    TestFindInBook();
    TestFindSeesWhatIsServed();
    std::cout << checks << " find checks, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
