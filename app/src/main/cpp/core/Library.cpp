#include "core/Library.h"

#include <charconv>

#include "core/Find.h"
#include "core/Json.h"
#include "core/Paths.h"

namespace leanbook::core {
namespace {

bool ParseNumber(std::string_view text, unsigned* value) {
    if (text.empty() || text.size() > 9 || (text.size() > 1 && text.front() == '0')) {
        return false;
    }
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), *value);
    return error == std::errc() && end == text.data() + text.size() && *value != 0;
}

std::string ErrorMessage(std::string_view displayName, std::string_view code, std::string_view message) {
    std::string json = "{\"type\":\"bookError\",\"fileName\":\"";
    AppendJsonString(json, displayName);
    json += "\",\"code\":\"";
    AppendJsonString(json, code);
    json += "\",\"message\":\"";
    AppendJsonString(json, message);
    json += "\"}";
    return json;
}

}  // namespace

bool ParseBookPath(std::string_view path, unsigned* tab, unsigned* generation, std::string* archivePath) {
    constexpr std::string_view kPrefix = "book/";
    if (path.substr(0, kPrefix.size()) != kPrefix) {
        return false;
    }
    path.remove_prefix(kPrefix.size());
    const std::size_t first = path.find('/');
    if (first == std::string_view::npos || !ParseNumber(path.substr(0, first), tab)) {
        return false;
    }
    path.remove_prefix(first + 1);
    const std::size_t second = path.find('/');
    if (second == std::string_view::npos || !ParseNumber(path.substr(0, second), generation)) {
        return false;
    }
    path.remove_prefix(second + 1);
    if (path.empty()) {
        return false;
    }
    std::optional<std::string> decoded = detail::DecodeUrlPath(path);
    if (!decoded || decoded->empty()) {
        return false;
    }
    *archivePath = std::move(*decoded);
    return true;
}

std::string Library::OpenFailedMessage(std::string_view displayName) {
    return ErrorMessage(displayName, "read-failed", "LeanBook could not read this file.");
}

std::string Library::Open(std::unique_ptr<ByteSource> source, std::string_view displayName,
                          const PlaceStore* places, const BookmarkStore* bookmarks) {
    if (source == nullptr) {
        return OpenFailedMessage(displayName);
    }
    OpenResult result = OpenBook(std::move(source));
    if (!result.ok) {
        return ErrorMessage(displayName, result.errorCode, result.errorMessage);
    }
    const unsigned tab = nextTab_++;
    std::string json = "{\"type\":\"book\",\"tab\":" + std::to_string(tab) + ",\"base\":\"/book/" +
                       std::to_string(tab) + "/1/\",\"fileName\":\"";
    AppendJsonString(json, displayName);
    json += "\"";
    // The place saved for this book, if any: the reader opens there.
    if (places != nullptr) {
        if (const std::optional<std::string> place = places->Get(result.book->Info().key)) {
            json += ",\"place\":\"";
            AppendJsonString(json, *place);
            json += "\"";
        }
    }
    if (bookmarks != nullptr) {
        const std::vector<Bookmark> kept = bookmarks->Of(result.book->Info().key);
        if (!kept.empty()) {
            json += ",\"bookmarks\":" + BookmarksToJson(kept);
        }
    }
    json += ",\"report\":";
    json += ReportToJson(result);
    json += "}";
    Entry entry;
    entry.book = std::move(result.book);
    books_.emplace(tab, std::move(entry));
    activeTab_ = tab;
    return json;
}

bool Library::Activate(unsigned tab) {
    if (books_.count(tab) == 0) {
        return false;
    }
    activeTab_ = tab;
    return true;
}

void Library::Close(unsigned tab) {
    books_.erase(tab);
    if (activeTab_ == tab) {
        activeTab_ = 0;
    }
}

std::string Library::Find(unsigned tab, std::string_view query, unsigned id) {
    const auto found = books_.find(tab);
    if (found == books_.end()) {
        return FindResultToJson(FindResult{}, id);
    }
    return FindResultToJson(FindInBook(*found->second.book, query), id);
}

ServedPart Library::Serve(std::string_view pathOnOrigin) {
    unsigned tab = 0;
    unsigned generation = 0;
    std::string archivePath;
    if (!ParseBookPath(pathOnOrigin, &tab, &generation, &archivePath) || tab != activeTab_) {
        return {};
    }
    const auto found = books_.find(tab);
    if (found == books_.end() || found->second.generation != generation) {
        return {};
    }
    const std::string prefix = "/book/" + std::to_string(tab) + "/" + std::to_string(generation) + "/";
    return ServePart(*found->second.book, archivePath, prefix);
}

}  // namespace leanbook::core
