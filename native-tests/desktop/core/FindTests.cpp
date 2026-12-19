// Tests of Find across a book (src/core/Find.h, docs/SPEC.md section 10):
// how a query is folded, which text of a chapter is searched, the order and
// numbering of matches, their context, the limits, and the message the
// reader receives. The folding cases are shared with the reader's own test
// (tests/fixtures/find-cases.txt).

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

}  // namespace

int main() {
    TestFolding();
    TestFindInBook();
    std::cout << checks << " find checks, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
