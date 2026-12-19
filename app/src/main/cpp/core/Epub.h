#pragma once

// LeanBook's portable core: the contract between the core, the native hosts
// and the leanbook-inspect tool. Hosts never parse a book themselves: they
// open it here, send the report to the reader, and ask for parts by archive
// path as the reader needs them.
//
// The core reads only the one book file, never writes it, never unpacks it
// to disk, never fetches anything, and never runs anything.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/ByteSource.h"
#include "core/Limits.h"

namespace leanbook::core {

enum class Direction { Default, LeftToRight, RightToLeft };

struct SpineItem {
    std::string path;       // archive path of the content document
    std::string mediaType;  // from the manifest
    bool linear = true;
    bool missing = false;   // the manifest names a file the archive lacks
};

struct ContentsEntry {
    unsigned level = 1;     // 1 for the top level
    std::string title;      // plain text, may be empty for a spine fallback
    std::string path;       // archive path, empty for an entry without a link
    std::string fragment;   // decoded, without '#'
    int spineIndex = -1;    // the spine item the path names, or -1
};

// Things the reader tells the user once, such as "fixed-layout".
struct Notice {
    std::string code;
};

// A part that cannot be shown, named so the reader can say which one.
struct Problem {
    std::string code;     // "missing-part", "not-content", "ambiguous-part"
    std::string path;
    int spineIndex = -1;
};

struct BookInfo {
    unsigned version = 0;  // 2 or 3, from the package document; 0 if unknown
    std::string title;
    std::string creator;   // the authors, joined with ", "
    std::string language;  // the first dc:language
    std::string identifier;
    std::string coverPath;  // archive path of the cover image, may be empty
    Direction direction = Direction::Default;
    bool fixedLayout = false;
    bool contentsFromSpine = false;
    std::string packagePath;
    // FNV-1a 64-bit hash of the unique identifier, a newline and the package
    // document's bytes, as 16 hex digits (docs/SPEC.md section 7).
    std::string key;
    std::vector<SpineItem> spine;
    std::vector<ContentsEntry> contents;
    std::vector<Notice> notices;
    std::vector<Problem> problems;
};

struct PartResult {
    bool ok = false;
    std::string errorCode;
    std::string errorMessage;
    std::string path;       // the archive entry that was read
    std::string mediaType;  // from the manifest, or from the file's extension
    std::string bytes;      // obfuscated fonts already restored
};

class Book;

struct OpenResult {
    // Stable error codes: "too-large", "read-failed", "not-a-book",
    // "too-many-entries", "unsafe-entry-name", "duplicate-entry",
    // "book-too-large", "compression-ratio", "part-too-large",
    // "missing-container", "missing-package", "xml-malformed",
    // "xml-too-deep", "drm", "spine-too-long", "empty-spine".
    bool ok = false;
    std::string errorCode;
    std::string errorMessage;  // one plain sentence for the reader
    std::uint64_t sourceBytes = 0;
    std::unique_ptr<Book> book;  // set when ok
};

class Book final {
public:
    ~Book();
    Book(const Book&) = delete;
    Book& operator=(const Book&) = delete;

    const BookInfo& Info() const;

    // Reads one part by archive path (an exact name, or the one entry that
    // matches it without regard to ASCII case), within the part limits.
    PartResult ReadPart(std::string_view path);

    // The archive entry a path names, as ReadPart would find it, or "".
    std::string ResolvePart(std::string_view path) const;

    // The media type of an archive entry: the manifest's, or one from the
    // file name's extension. Lower case, without parameters.
    std::string MediaTypeOf(std::string_view entryName) const;

    // Internal to the core.
    struct State;
    explicit Book(std::unique_ptr<State> state);

private:
    std::unique_ptr<State> state_;
};

OpenResult OpenBook(std::unique_ptr<ByteSource> source, const Limits& limits = {});

// Opens a regular file read-only (no directories, devices or FIFOs).
OpenResult OpenBookFile(const std::filesystem::path& path, const Limits& limits = {});

// Opens bytes in memory, which must outlive the book.
OpenResult OpenBookBytes(std::string_view bytes, const Limits& limits = {});

// The report as one JSON object, for the reader and leanbook-inspect. All
// keys are always present:
// {"ok":bool,"errorCode":str,"errorMessage":str,"version":num,"title":str,
//  "creator":str,"language":str,"direction":"ltr"|"rtl"|"default",
//  "fixedLayout":bool,"contentsFromSpine":bool,"key":str,"cover":str,
//  "spine":[{"path":str,"mediaType":str,"linear":bool,"missing":bool}],
//  "contents":[{"level":num,"title":str,"path":str,"fragment":str,"spine":num}],
//  "notices":[str],"problems":[{"code":str,"path":str,"spine":num}]}
std::string ReportToJson(const OpenResult& result);

// The .epub extension, ignoring ASCII case.
bool IsSupportedBookPath(const std::filesystem::path& path);

}  // namespace leanbook::core
