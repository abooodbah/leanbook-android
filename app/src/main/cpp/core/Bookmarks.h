#pragma once

// The bookmarks a person adds (docs/SPEC.md section 7): one line per
// bookmark, with the book's key, the place (Places.h), how far through the
// chapter's text it is, and the time it was added. No text from the book is
// kept, so a bookmark is named by the open book's own contents. Unlike a
// remembered place, a bookmark is never dropped to make room: at a limit the
// new one is refused. Hosts read and write the file; this class keeps the
// rules in one place for all of them.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "core/Places.h"

namespace leanbook::core {

constexpr std::size_t kMaximumBookmarksPerBook = 200;
constexpr std::size_t kMaximumBookmarks = 5000;
constexpr std::size_t kMaximumBookmarksFileBytes = 1024 * 1024;

struct Bookmark {
    std::string place;
    unsigned permille = 0;  // of the chapter's text before the place, 0 to 1000
};

enum class BookmarkResult { Added, Exists, Full, Removed, Missing, Invalid };

class BookmarkStore final {
public:
    // Reads the file's text. Lines that do not follow the rules, and lines
    // past a limit, are left out, and Damaged() then says so: the host keeps
    // the old file before it writes a new one, so nothing is lost unseen.
    void Load(std::string_view text);
    bool Damaged() const { return damaged_; }
    void ForgetDamage() { damaged_ = false; }

    // The file's text: "<key>\t<place>\t<permille>\t<seconds>\n" for each
    // bookmark, a book's together and in the order they were added.
    std::string Serialize() const;

    // A book's bookmarks, in the order they were added.
    std::vector<Bookmark> Of(std::string_view key) const;

    // Added, Exists (the same place of the same book), Full, or Invalid for a
    // key, place or share that does not follow the rules. Only Added changes
    // anything.
    BookmarkResult Add(std::string_view key, std::string_view place, unsigned permille, std::uint64_t seconds);

    // Removed, or Missing.
    BookmarkResult Remove(std::string_view key, std::string_view place);

    void Clear();
    std::size_t Size() const { return size_; }

private:
    struct Entry {
        Bookmark bookmark;
        std::uint64_t seconds = 0;
    };
    static std::string Line(const std::string& key, const Entry& entry);
    std::map<std::string, std::vector<Entry>, std::less<>> books_;
    std::size_t size_ = 0;
    std::size_t bytes_ = 0;  // of Serialize()
    bool damaged_ = false;
};

// [{"place":str,"permille":N},...]
std::string BookmarksToJson(const std::vector<Bookmark>& bookmarks);

enum class BookmarkChange { Add, Remove };

// Writes the file and returns whether it is saved.
using SaveBookmarks = std::function<bool(const std::string& text)>;

// Carries out the reader's addBookmark or removeBookmark message: changes the
// store, saves it, and returns the answer for the reader, with the book's
// bookmarks as they now are:
//   {"type":"bookmarks","key":str,"result":str,"items":[...]}
// result is added, exists, full, removed, missing or notSaved. A change that
// could not be saved is undone. Returns nothing for a message that does not
// follow the rules.
std::string ChangeBookmarks(BookmarkStore& store, BookmarkChange change, std::string_view key,
                            std::string_view place, unsigned permille, std::uint64_t seconds,
                            const SaveBookmarks& save);

// Removes every bookmark of every book. Returns false, and changes nothing,
// when that could not be saved.
bool ClearBookmarks(BookmarkStore& store, const SaveBookmarks& save);

}  // namespace leanbook::core
