#include "core/Places.h"

#include <algorithm>

namespace leanbook::core {
namespace {

constexpr std::uint64_t kMaximumNumber = 1000000;
constexpr std::size_t kMaximumPathDepth = 64;
constexpr std::size_t kMaximumPlaceBytes = 600;

// A decimal number with no sign, no leading zero (except 0 itself) and at
// most kMaximumNumber.
bool IsSmallNumber(std::string_view digits) {
    if (digits.empty() || digits.size() > 7 || (digits.size() > 1 && digits[0] == '0')) {
        return false;
    }
    std::uint64_t value = 0;
    for (const char digit : digits) {
        if (digit < '0' || digit > '9') {
            return false;
        }
        value = value * 10 + static_cast<std::uint64_t>(digit - '0');
    }
    return value <= kMaximumNumber;
}

std::optional<std::uint64_t> ParseSeconds(std::string_view digits) {
    if (digits.empty() || digits.size() > 12) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (const char digit : digits) {
        if (digit < '0' || digit > '9') {
            return std::nullopt;
        }
        value = value * 10 + static_cast<std::uint64_t>(digit - '0');
    }
    return value;
}

std::vector<std::string_view> Split(std::string_view text, char separator) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = text.find(separator, start);
        parts.push_back(text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
        if (end == std::string_view::npos) {
            return parts;
        }
        start = end + 1;
    }
}

}  // namespace

bool IsBookKey(std::string_view key) {
    if (key.size() != 16) {
        return false;
    }
    for (const char character : key) {
        if (!((character >= '0' && character <= '9') || (character >= 'a' && character <= 'f'))) {
            return false;
        }
    }
    return true;
}

bool IsPlace(std::string_view place) {
    if (place.size() > kMaximumPlaceBytes) {
        return false;
    }
    const std::vector<std::string_view> parts = Split(place, ';');
    if (parts.size() != 4 || parts[0] != "v1" || !IsSmallNumber(parts[1]) || !IsSmallNumber(parts[3])) {
        return false;
    }
    if (parts[2].empty()) {
        return true;  // the body itself
    }
    const std::vector<std::string_view> path = Split(parts[2], '/');
    if (path.size() > kMaximumPathDepth) {
        return false;
    }
    return std::all_of(path.begin(), path.end(), IsSmallNumber);
}

void PlaceStore::Load(std::string_view text) {
    entries_.clear();
    text = text.substr(0, kMaximumPlacesFileBytes);
    for (const std::string_view line : Split(text, '\n')) {
        const std::vector<std::string_view> fields = Split(line, '\t');
        if (fields.size() != 3) {
            continue;
        }
        const std::optional<std::uint64_t> seconds = ParseSeconds(fields[2]);
        if (!seconds || !IsBookKey(fields[0]) || !IsPlace(fields[1])) {
            continue;
        }
        Set(fields[0], fields[1], *seconds);
    }
}

std::string PlaceStore::Serialize() const {
    std::string text;
    for (const Entry& entry : entries_) {
        text += entry.key;
        text += '\t';
        text += entry.place;
        text += '\t';
        text += std::to_string(entry.seconds);
        text += '\n';
    }
    return text;
}

std::optional<std::string> PlaceStore::Get(std::string_view key) const {
    for (const Entry& entry : entries_) {
        if (entry.key == key) {
            return entry.place;
        }
    }
    return std::nullopt;
}

bool PlaceStore::Set(std::string_view key, std::string_view place, std::uint64_t seconds) {
    if (!IsBookKey(key) || !IsPlace(place)) {
        return false;
    }
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [key](const Entry& entry) { return entry.key == key; }),
                   entries_.end());
    // Kept in the order they were saved, so the oldest is first; a time
    // earlier than the newest entry's still counts as the newest save.
    entries_.push_back({std::string(key), std::string(place), seconds});
    Trim();
    return true;
}

void PlaceStore::Trim() {
    if (entries_.size() > kMaximumPlaces) {
        entries_.erase(entries_.begin(), entries_.begin() + static_cast<std::ptrdiff_t>(entries_.size() - kMaximumPlaces));
    }
}

}  // namespace leanbook::core
