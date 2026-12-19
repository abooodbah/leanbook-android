#pragma once

// The remembered places (docs/SPEC.md section 7): one line per book, its key,
// its place and the time it was saved, at most kMaximumPlaces books, the
// oldest dropped first. Only the key and the place are kept; nothing from
// the book's text. Hosts read and write the file; this class keeps its rules
// in one place for both, and the core tests check them.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace leanbook::core {

constexpr std::size_t kMaximumPlaces = 1000;
constexpr std::size_t kMaximumPlacesFileBytes = 256 * 1024;

// A book key: 16 lowercase hexadecimal digits (Epub.h, BookInfo::key).
bool IsBookKey(std::string_view key);

// A place: "v1;<spine index>;<element path>;<character offset>", where the
// element path is up to 64 child indexes joined by "/" (or empty for the
// body itself). Every number is at most 1,000,000 and the place at most 600
// characters.
bool IsPlace(std::string_view place);

class PlaceStore final {
public:
    // Reads the file's text. Lines that do not follow the rules are dropped,
    // a later line for the same book wins, and only the newest
    // kMaximumPlaces are kept. Text past kMaximumPlacesFileBytes is ignored.
    void Load(std::string_view text);

    // The file's text: one "<key>\t<place>\t<seconds>\n" line per book,
    // oldest first.
    std::string Serialize() const;

    std::optional<std::string> Get(std::string_view key) const;

    // Saves a place for a book at a time in seconds. Returns false, and
    // changes nothing, for a key or place that does not follow the rules.
    bool Set(std::string_view key, std::string_view place, std::uint64_t seconds);

    void Clear() { entries_.clear(); }
    std::size_t Size() const { return entries_.size(); }

private:
    struct Entry {
        std::string key;
        std::string place;
        std::uint64_t seconds = 0;
    };
    void Trim();
    std::vector<Entry> entries_;  // oldest first
};

}  // namespace leanbook::core
