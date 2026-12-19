#pragma once

// Find across a whole book (docs/SPEC.md section 10). The core reads each
// chapter as the reader would receive it (Serve.h), one at a time, and keeps
// only the matches. The reader finds the same match again in the chapter it
// shows by counting with the same rules (assets/find.js), so both sides
// must fold and join text the same way:
//
// - The text of a chapter is the text of its body, in document order,
//   leaving out text directly inside style, script and title elements.
// - Each character is folded by FoldForFind. White space becomes one space,
//   and a run of white space counts as one space.
// - Matches do not overlap: the next search starts after the last match.

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/Epub.h"

namespace leanbook::core {

inline constexpr std::size_t kMaximumFindQueryBytes = 1000;
inline constexpr std::size_t kMaximumFindQueryCharacters = 200;
inline constexpr std::size_t kMaximumFindResults = 500;
// Characters of context on each side of a match.
inline constexpr std::size_t kFindContextCharacters = 40;

// One character as Find compares it. Upper case letters in Latin (Basic
// Latin, Latin-1, Latin Extended-A), Greek and Cyrillic become lower case,
// and final sigma becomes sigma. Curly quotes and the modifier apostrophe
// become ' and ". White space becomes ' '. The soft hyphen, zero width
// space, word joiner and byte order mark give 0: they are left out.
// Everything else is itself. Accents are not removed.
char32_t FoldForFind(char32_t character);

// A query as Find compares it, in UTF-8: folded, white space runs as one
// space, and no space at either end.
std::string FoldQueryForFind(std::string_view query);

struct FindMatch {
    int spineIndex = -1;
    std::size_t ordinal = 0;  // which match in its chapter, from 0
    std::string before;       // up to kFindContextCharacters, with "…" if cut
    std::string match;        // the matched text as the book has it
    std::string after;
};

struct FindResult {
    bool ok = false;         // false for a query that is empty or too long
    bool truncated = false;  // more matches than the limit
    std::size_t chapters = 0;
    std::vector<FindMatch> matches;
};

// Finds a query in every chapter of the spine, in spine order. Chapters that
// cannot be read are left out.
FindResult FindInBook(Book& book, std::string_view query,
                      std::size_t maximumResults = kMaximumFindResults);

// The message for the reader:
// {"type":"findResults","id":N,"ok":bool,"truncated":bool,"chapters":N,
//  "results":[{"spine":N,"ordinal":N,"before":str,"match":str,"after":str}]}
std::string FindResultToJson(const FindResult& result, unsigned id);

}  // namespace leanbook::core
