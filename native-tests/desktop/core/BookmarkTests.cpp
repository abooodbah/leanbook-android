// The bookmark store (src/core/Bookmarks.h, docs/SPEC.md section 7).
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "TestZip.h"
#include "core/Bookmarks.h"
#include "core/Library.h"

namespace core = leanbook::core;

namespace {

int checks = 0;
int failures = 0;

void Check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cout << "FAIL: " << what << '\n';
    }
}

constexpr char kKey[] = "0123456789abcdef";
constexpr char kOther[] = "fedcba9876543210";

std::string Place(unsigned offset) {
    return "v1;2;0/1;" + std::to_string(offset);
}

void TestAddAndRemove() {
    core::BookmarkStore store;
    Check(store.Add(kKey, "v1;2;0/1;5", 250, 100) == core::BookmarkResult::Added, "a bookmark is added");
    Check(store.Add(kKey, "v1;2;0/1;5", 300, 101) == core::BookmarkResult::Exists && store.Size() == 1,
          "the same place is not added twice");
    Check(store.Add(kKey, "v1;0;;0", 0, 102) == core::BookmarkResult::Added &&
              store.Add(kOther, "v1;2;0/1;5", 1000, 103) == core::BookmarkResult::Added,
          "a book has several, and another book may have the same place");
    const std::vector<core::Bookmark> kept = store.Of(kKey);
    Check(kept.size() == 2 && kept[0].place == "v1;2;0/1;5" && kept[0].permille == 250 && kept[1].place == "v1;0;;0",
          "a book's own bookmarks are listed");
    Check(store.Add("not-a-key", "v1;0;;0", 0, 1) == core::BookmarkResult::Invalid &&
              store.Add(kKey, "words of the book", 0, 1) == core::BookmarkResult::Invalid &&
              store.Add(kKey, "v1;9;;0", 1001, 1) == core::BookmarkResult::Invalid && store.Size() == 3,
          "a bad key, place or share changes nothing");
    Check(store.Serialize() == "0123456789abcdef\tv1;2;0/1;5\t250\t100\n0123456789abcdef\tv1;0;;0\t0\t102\n"
                               "fedcba9876543210\tv1;2;0/1;5\t1000\t103\n",
          "the file has one line per bookmark and no text from the book");
    Check(store.Remove(kKey, "v1;2;0/1;5") == core::BookmarkResult::Removed && store.Of(kKey).size() == 1 &&
              store.Of(kOther).size() == 1,
          "removing one leaves the others");
    Check(store.Remove(kKey, "v1;2;0/1;5") == core::BookmarkResult::Missing, "removing it again changes nothing");
    store.Clear();
    Check(store.Size() == 0 && store.Serialize().empty(), "clearing removes every bookmark");
}

void TestLoad() {
    core::BookmarkStore store;
    store.Load("0123456789abcdef\tv1;2;0/1;5\t250\t100\nfedcba9876543210\tv1;0;;0\t0\t102\n");
    Check(store.Size() == 2 && !store.Damaged(), "a good file is read whole");
    const std::string text = store.Serialize();
    core::BookmarkStore again;
    again.Load(text);
    Check(again.Serialize() == text, "writing and reading gives the same file");
    store.Load("");
    Check(store.Size() == 0 && !store.Damaged(), "an empty file is not damaged");

    // Every good line of a damaged file is used, and the store says that it
    // left something out, so the host keeps the file before writing.
    for (const char* bad : {"junk\n", "0123456789abcdef\tv1;2;0/1;5\t250\n", "0123456789abcdef\tv1;2;0/1;5\t1001\t100\n",
                            "0123456789abcdef\tv1;2;0/1;5\t-1\t100\n", "0123456789abcdef\tv2;2;0/1;5\t250\t100\n",
                            "0123456789ABCDEF\tv1;2;0/1;5\t250\t100\n", "0123456789abcdef\tv1;2;0/1;5\t250\tsoon\n"}) {
        store.Load(std::string("0123456789abcdef\tv1;7;;0\t0\t1\n") + bad + "fedcba9876543210\tv1;8;;0\t0\t2\n");
        Check(store.Size() == 2 && store.Damaged(), "a bad line is left out and reported");
    }
    store.Load("0123456789abcdef\tv1;7;;0\t0\t1\nfedcba9876543210\tv1;8;;0\t0\t2");
    Check(store.Size() == 1 && store.Damaged(), "a last line cut short is left out and reported");
    store.Load(std::string("0123456789abcdef\tv1;7;;0\t0\t1\n") + std::string(5, '\0') + "\n");
    Check(store.Size() == 1 && store.Damaged(), "bytes that are not text are left out");

    std::string large = "0123456789abcdef\tv1;7;;0\t0\t1\n";
    large += std::string(core::kMaximumBookmarksFileBytes, 'x');
    store.Load(large);
    Check(store.Size() == 1 && store.Damaged(), "a file over the limit is cut and reported");

    // Bytes overwritten anywhere never crash the reader or make a bad entry.
    std::uint32_t seed = 4242;
    for (int round = 0; round < 3000; ++round) {
        std::string changed = text;
        for (int edit = 0; edit < 3; ++edit) {
            seed = seed * 1103515245u + 12345u;
            const std::size_t position = (seed >> 8) % changed.size();
            seed = seed * 1103515245u + 12345u;
            changed[position] = static_cast<char>(seed >> 16);
        }
        store.Load(changed);
        for (const char* key : {kKey, kOther}) {
            for (const core::Bookmark& bookmark : store.Of(key)) {
                if (!core::IsPlace(bookmark.place) || bookmark.permille > 1000) {
                    Check(false, "a damaged file gave a bad bookmark");
                }
            }
        }
    }
}

void TestLimits() {
    core::BookmarkStore store;
    for (unsigned index = 0; index < core::kMaximumBookmarksPerBook; ++index) {
        store.Add(kKey, Place(index), 0, index);
    }
    const std::string before = store.Serialize();
    Check(store.Size() == core::kMaximumBookmarksPerBook &&
              store.Add(kKey, "v1;0;;0", 0, 1) == core::BookmarkResult::Full && store.Serialize() == before,
          "a full book refuses another bookmark and keeps every one it has");
    Check(store.Add(kOther, "v1;0;;0", 0, 1) == core::BookmarkResult::Added, "another book still has room");

    core::BookmarkStore all;
    char key[17] = {};
    for (unsigned index = 0; index < core::kMaximumBookmarks; ++index) {
        std::snprintf(key, sizeof key, "%016x", index / 100);
        all.Add(key, Place(index), 0, index);
    }
    Check(all.Size() == core::kMaximumBookmarks && all.Add(kOther, "v1;0;;0", 0, 1) == core::BookmarkResult::Full &&
              all.Of("0000000000000000").size() == 100,
          "a full store refuses another bookmark and drops none");

    // Long places: the file's size is a limit of its own.
    core::BookmarkStore wide;
    std::string path = "0";
    for (int level = 0; level < 63; ++level) {
        path += "/1000000";
    }
    unsigned added = 0;
    for (; added < core::kMaximumBookmarks; ++added) {
        std::snprintf(key, sizeof key, "%016x", added / 100);
        if (wide.Add(key, "v1;0;" + path + ";" + std::to_string(added), 0, 1) != core::BookmarkResult::Added) {
            break;
        }
    }
    Check(added > 1000 && added < core::kMaximumBookmarks && wide.Serialize().size() <= core::kMaximumBookmarksFileBytes,
          "the file never grows past its limit");
    core::BookmarkStore back;
    back.Load(wide.Serialize());
    Check(back.Size() == wide.Size() && !back.Damaged(), "a file at the limit is read whole");
}

// What a host does with the reader's message: change, save, answer.
void TestChange() {
    core::BookmarkStore store;
    std::string file;
    const auto save = [&file](const std::string& text) {
        file = text;
        return true;
    };
    const auto refuse = [](const std::string&) { return false; };
    Check(core::ChangeBookmarks(store, core::BookmarkChange::Add, kKey, "v1;2;0/1;5", 250, 100, save) ==
              "{\"type\":\"bookmarks\",\"key\":\"0123456789abcdef\",\"result\":\"added\",\"items\":"
              "[{\"place\":\"v1;2;0/1;5\",\"permille\":250}]}" &&
              file == store.Serialize(),
          "an added bookmark is saved and the book's list goes back to the reader");
    Check(core::ChangeBookmarks(store, core::BookmarkChange::Add, kKey, "v1;3;;0", 0, 101, refuse).find(
              "\"result\":\"notSaved\",\"items\":[{\"place\":\"v1;2;0/1;5\",\"permille\":250}]") != std::string::npos &&
              store.Size() == 1,
          "an add that could not be saved is undone and said");
    Check(core::ChangeBookmarks(store, core::BookmarkChange::Remove, kKey, "v1;2;0/1;5", 0, 0, refuse).find(
              "\"result\":\"notSaved\"") != std::string::npos &&
              store.Size() == 1,
          "a removal that could not be saved keeps the bookmark");
    Check(core::ChangeBookmarks(store, core::BookmarkChange::Remove, kKey, "v1;2;0/1;5", 0, 0, save).find(
              "\"result\":\"removed\",\"items\":[]") != std::string::npos &&
              file.empty(),
          "a removal is saved");
    Check(core::ChangeBookmarks(store, core::BookmarkChange::Add, "\"key", "v1;3;;0", 0, 0, save).empty(),
          "a message with a bad key gets no answer");
    store.Add(kKey, "v1;0;;0", 0, 1);
    Check(!core::ClearBookmarks(store, refuse) && store.Size() == 1 && core::ClearBookmarks(store, save) &&
              store.Size() == 0,
          "clearing is undone when it could not be saved");
}

void TestBookMessage() {
    const std::string bytes = leanbook::tests::BuildZip(leanbook::tests::SimpleEpub3());
    const core::OpenResult opened = core::OpenBookBytes(bytes);
    if (!opened.ok) {
        Check(false, "the test book opens");
        return;
    }
    core::BookmarkStore bookmarks;
    bookmarks.Add(opened.book->Info().key, "v1;0;0;3", 120, 1);
    bookmarks.Add(kOther, "v1;0;0;4", 130, 1);
    core::Library library;
    const std::string message = library.Open(std::make_unique<core::MemorySource>(bytes), "a.epub", nullptr, &bookmarks);
    Check(message.find(",\"bookmarks\":[{\"place\":\"v1;0;0;3\",\"permille\":120}],\"report\":") != std::string::npos,
          "an opened book comes with its own bookmarks");
}

}  // namespace

int main() {
    TestAddAndRemove();
    TestLoad();
    TestLimits();
    TestChange();
    TestBookMessage();
    std::cout << checks << " bookmark checks, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
