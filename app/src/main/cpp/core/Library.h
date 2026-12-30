#pragma once

// The books open in one LeanBook window, shared by both hosts so they treat
// books the same way (docs/SPEC.md section 3). A host opens a file through
// its own byte source, sends the returned message to the reader page, and
// passes every request under book/ to Serve.
//
// Each book gets a tab number that is never reused in the process. Only the
// active tab's parts are served; a request for another tab, an older
// generation, or a closed book gets 404.

#include <map>
#include <memory>
#include <string>
#include <string_view>

#include "core/Bookmarks.h"
#include "core/ByteSource.h"
#include "core/Epub.h"
#include "core/Places.h"
#include "core/Serve.h"

namespace leanbook::core {

class Library final {
public:
    // Opens a book and makes it the active tab. displayName is the file's
    // name for the reader, in UTF-8. With places, a place saved for the book
    // goes with it, and with bookmarks, the book's own. Returns the message
    // for the reader:
    //   {"type":"book","tab":N,"base":"/book/N/G/","fileName":str,["place":str,]
    //    ["bookmarks":[{"place":str,"permille":N},...],]"report":{...}}
    // or, when the book cannot be opened,
    //   {"type":"bookError","fileName":str,"code":str,"message":str}
    // where code is one of the core's error codes (or "read-failed" when no
    // source could be made) and message is the core's English sentence.
    std::string Open(std::unique_ptr<ByteSource> source, std::string_view displayName,
                     const PlaceStore* places = nullptr, const BookmarkStore* bookmarks = nullptr);

    // The message for a file that could not even be opened for reading.
    static std::string OpenFailedMessage(std::string_view displayName);

    // Makes a tab active, so its parts are served. False for an unknown tab.
    bool Activate(unsigned tab);
    void Close(unsigned tab);
    std::size_t Count() const { return books_.size(); }

    // Finds a query in a tab's book (Find.h). Returns the findResults
    // message for the reader, with ok false for an unknown tab.
    std::string Find(unsigned tab, std::string_view query, unsigned id);

    // Answers a request for a path on the app origin that starts with
    // "book/", such as "book/3/1/OEBPS/Text/ch%201.xhtml".
    ServedPart Serve(std::string_view pathOnOrigin);

private:
    struct Entry {
        std::unique_ptr<Book> book;
        unsigned generation = 1;
    };
    std::map<unsigned, Entry> books_;
    unsigned nextTab_ = 1;
    unsigned activeTab_ = 0;
};

// Splits a path under book/ into its tab, generation and archive path, or
// returns false. Exposed for the host tests.
bool ParseBookPath(std::string_view pathOnOrigin, unsigned* tab, unsigned* generation,
                   std::string* archivePath);

}  // namespace leanbook::core
