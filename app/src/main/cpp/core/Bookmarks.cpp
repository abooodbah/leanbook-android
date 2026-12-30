#include "core/Bookmarks.h"

#include <algorithm>
#include <charconv>
#include <optional>

#include "core/Json.h"

namespace leanbook::core {
namespace {

constexpr unsigned kMaximumPermille = 1000;
constexpr std::uint64_t kMaximumSeconds = 999999999999;

// A decimal number of at most `maximum`, with no sign and no leading zero.
std::optional<std::uint64_t> ParseNumber(std::string_view digits, std::uint64_t maximum) {
    if (digits.empty() || digits.size() > 12 || (digits.size() > 1 && digits.front() == '0') ||
        digits.front() == '-') {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    if (error != std::errc() || end != digits.data() + digits.size() || value > maximum) {
        return std::nullopt;
    }
    return value;
}

// The text before the next separator, which is taken off `rest`.
std::string_view Take(std::string_view& rest, char separator) {
    const std::size_t end = rest.find(separator);
    const std::string_view part = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
    return part;
}

}  // namespace

std::string BookmarkStore::Line(const std::string& key, const Entry& entry) {
    return key + '\t' + entry.bookmark.place + '\t' + std::to_string(entry.bookmark.permille) + '\t' +
           std::to_string(entry.seconds) + '\n';
}

void BookmarkStore::Load(std::string_view text) {
    Clear();
    damaged_ = text.size() > kMaximumBookmarksFileBytes;
    text = text.substr(0, kMaximumBookmarksFileBytes);
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        if (end == std::string_view::npos) {
            damaged_ = true;  // the last line is cut short
            return;
        }
        std::string_view fields = text.substr(0, end);
        text.remove_prefix(end + 1);
        const bool four = std::count(fields.begin(), fields.end(), '\t') == 3;
        const std::string_view key = Take(fields, '\t');
        const std::string_view place = Take(fields, '\t');
        const std::optional<std::uint64_t> permille = ParseNumber(Take(fields, '\t'), kMaximumPermille);
        const std::optional<std::uint64_t> seconds = ParseNumber(fields, kMaximumSeconds);
        const BookmarkResult result = four && permille && seconds
                                          ? Add(key, place, static_cast<unsigned>(*permille), *seconds)
                                          : BookmarkResult::Invalid;
        if (result == BookmarkResult::Invalid || result == BookmarkResult::Full) {
            damaged_ = true;
        }
    }
}

std::string BookmarkStore::Serialize() const {
    std::string text;
    text.reserve(bytes_);
    for (const auto& [key, entries] : books_) {
        for (const Entry& entry : entries) {
            text += Line(key, entry);
        }
    }
    return text;
}

std::vector<Bookmark> BookmarkStore::Of(std::string_view key) const {
    std::vector<Bookmark> found;
    if (const auto book = books_.find(key); book != books_.end()) {
        for (const Entry& entry : book->second) {
            found.push_back(entry.bookmark);
        }
    }
    return found;
}

BookmarkResult BookmarkStore::Add(std::string_view key, std::string_view place, unsigned permille,
                                  std::uint64_t seconds) {
    if (!IsBookKey(key) || !IsPlace(place) || permille > kMaximumPermille || seconds > kMaximumSeconds) {
        return BookmarkResult::Invalid;
    }
    const auto book = books_.find(key);
    if (book != books_.end()) {
        for (const Entry& entry : book->second) {
            if (entry.bookmark.place == place) {
                return BookmarkResult::Exists;
            }
        }
    }
    const std::string name(key);
    Entry entry{{std::string(place), permille}, seconds};
    const std::size_t bytes = Line(name, entry).size();
    if ((book != books_.end() && book->second.size() >= kMaximumBookmarksPerBook) || size_ >= kMaximumBookmarks ||
        bytes_ + bytes > kMaximumBookmarksFileBytes) {
        return BookmarkResult::Full;
    }
    books_[name].push_back(std::move(entry));
    ++size_;
    bytes_ += bytes;
    return BookmarkResult::Added;
}

BookmarkResult BookmarkStore::Remove(std::string_view key, std::string_view place) {
    const auto book = books_.find(key);
    if (book == books_.end()) {
        return BookmarkResult::Missing;
    }
    std::vector<Entry>& entries = book->second;
    const auto found = std::find_if(entries.begin(), entries.end(),
                                    [place](const Entry& entry) { return entry.bookmark.place == place; });
    if (found == entries.end()) {
        return BookmarkResult::Missing;
    }
    --size_;
    bytes_ -= Line(book->first, *found).size();
    entries.erase(found);
    if (entries.empty()) {
        books_.erase(book);
    }
    return BookmarkResult::Removed;
}

void BookmarkStore::Clear() {
    books_.clear();
    size_ = 0;
    bytes_ = 0;
}

std::string BookmarksToJson(const std::vector<Bookmark>& bookmarks) {
    std::string json = "[";
    for (const Bookmark& bookmark : bookmarks) {
        json += json.size() > 1 ? ",{\"place\":\"" : "{\"place\":\"";
        AppendJsonString(json, bookmark.place);
        json += "\",\"permille\":" + std::to_string(bookmark.permille) + "}";
    }
    return json + "]";
}

std::string ChangeBookmarks(BookmarkStore& store, BookmarkChange change, std::string_view key,
                            std::string_view place, unsigned permille, std::uint64_t seconds,
                            const SaveBookmarks& save) {
    if (!IsBookKey(key) || !IsPlace(place)) {
        return {};
    }
    const BookmarkStore before = store;
    const char* name = "";
    switch (change == BookmarkChange::Add ? store.Add(key, place, permille, seconds) : store.Remove(key, place)) {
        case BookmarkResult::Added:
            name = "added";
            break;
        case BookmarkResult::Removed:
            name = "removed";
            break;
        case BookmarkResult::Exists:
            name = "exists";
            break;
        case BookmarkResult::Full:
            name = "full";
            break;
        case BookmarkResult::Missing:
            name = "missing";
            break;
        case BookmarkResult::Invalid:
            return {};
    }
    if (store.Size() != before.Size() && !save(store.Serialize())) {
        store = before;
        name = "notSaved";
    }
    std::string json = "{\"type\":\"bookmarks\",\"key\":\"";
    AppendJsonString(json, key);
    json += "\",\"result\":\"";
    json += name;
    json += "\",\"items\":" + BookmarksToJson(store.Of(key)) + "}";
    return json;
}

bool ClearBookmarks(BookmarkStore& store, const SaveBookmarks& save) {
    if (!save(std::string())) {
        return false;
    }
    store.Clear();
    return true;
}

}  // namespace leanbook::core
