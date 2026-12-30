// JNI entry points for io.github.abooodbah.leanbook.BookCore. The book rules
// live in core/, shared unchanged with the desktop app; this file only moves
// bytes across the JNI boundary and reads the book through a file
// descriptor. Strings cross as UTF-8 byte arrays, so nothing is re-encoded.

#include <jni.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "core/Bookmarks.h"
#include "core/ByteSource.h"
#include "core/HostRules.h"
#include "core/Json.h"
#include "core/Library.h"
#include "core/Links.h"
#include "core/Places.h"
#include "core/ReaderSettings.h"
#include "core/Serve.h"

namespace {

namespace core = leanbook::core;
namespace host_rules = leanbook::host_rules;
namespace settings = leanbook::settings;

constexpr char kServedPartClass[] = "io/github/abooodbah/leanbook/ServedPart";
constexpr char kRoutedClass[] = "io/github/abooodbah/leanbook/Routed";

// The Windows host's origin: the page, its assets and the book parts live
// there (docs/SPEC.md section 3).
constexpr std::string_view kOrigin = host_rules::kWindowsOrigin;

// What Routed.kind says about a request (BookCore.kt).
constexpr jint kRefused = 0;    // not on the app origin: 403, never sent
constexpr jint kNotFound = 1;   // on the origin, but nothing to answer: 404
constexpr jint kAsset = 2;      // a reader file from the APK's assets
constexpr jint kBookPart = 3;   // a part of the open book, with the book CSP

// A book read through its own copy of a file descriptor that can seek.
// Never written.
class DescriptorSource final : public core::ByteSource {
public:
    static std::unique_ptr<DescriptorSource> Open(int descriptor) {
        struct stat info {};
        if (descriptor < 0 || fstat(descriptor, &info) != 0 || !S_ISREG(info.st_mode)) {
            return nullptr;
        }
        const int own = fcntl(descriptor, F_DUPFD_CLOEXEC, 0);
        if (own < 0) {
            return nullptr;
        }
        return std::unique_ptr<DescriptorSource>(
            new DescriptorSource(own, static_cast<std::uint64_t>(info.st_size)));
    }

    ~DescriptorSource() override { close(descriptor_); }

    std::uint64_t Size() const override { return size_; }

    bool ReadAt(std::uint64_t offset, void* buffer, std::size_t size) override {
        if (offset > size_ || size_ - offset < size) {
            return false;
        }
        auto* out = static_cast<char*>(buffer);
        while (size > 0) {
            const ssize_t read = pread(descriptor_, out, size, static_cast<off_t>(offset));
            if (read < 0 && errno == EINTR) {
                continue;
            }
            if (read <= 0) {
                return false;
            }
            out += read;
            offset += static_cast<std::uint64_t>(read);
            size -= static_cast<std::size_t>(read);
        }
        return true;
    }

private:
    DescriptorSource(int descriptor, std::uint64_t size) : descriptor_(descriptor), size_(size) {}
    int descriptor_;
    std::uint64_t size_;
};

// A book that is too large to copy, known only by its size. The core
// refuses it by its size before reading a byte, with its own words.
class SizeOnlySource final : public core::ByteSource {
public:
    explicit SizeOnlySource(std::uint64_t size) : size_(size) {}
    std::uint64_t Size() const override { return size_; }
    bool ReadAt(std::uint64_t, void*, std::size_t) override { return false; }

private:
    std::uint64_t size_;
};

// One reader's books, places and bookmarks. WebView threads serve parts while the main
// thread and the Find worker call in, so every call holds the lock.
struct Reader {
    std::mutex lock;
    core::Library library;
    core::PlaceStore places;
    core::BookmarkStore bookmarks;
    settings::Theme theme = settings::Theme::System;
    settings::Language language = settings::Language::System;
    settings::ReadingOptions reading;
};

Reader* ReaderOf(jlong handle) { return reinterpret_cast<Reader*>(handle); }

std::string Bytes(JNIEnv* env, jbyteArray array) {
    std::string bytes;
    if (array == nullptr) {
        return bytes;
    }
    const jsize length = env->GetArrayLength(array);
    bytes.resize(static_cast<std::size_t>(length));
    if (length > 0) {
        env->GetByteArrayRegion(array, 0, length, reinterpret_cast<jbyte*>(bytes.data()));
    }
    return bytes;
}

jbyteArray ToByteArray(JNIEnv* env, std::string_view value) {
    jbyteArray array = env->NewByteArray(static_cast<jsize>(value.size()));
    if (array != nullptr && !value.empty()) {
        env->SetByteArrayRegion(array, 0, static_cast<jsize>(value.size()),
                                reinterpret_cast<const jbyte*>(value.data()));
    }
    return array;
}

// Calls a method of the app's BookmarkFile that returns whether it saved.
template <typename... Arguments>
bool CallFile(JNIEnv* env, jobject file, const char* name, const char* signature, Arguments... arguments) {
    if (file == nullptr || env->ExceptionCheck()) {
        return false;
    }
    jmethodID method = env->GetMethodID(env->GetObjectClass(file), name, signature);
    if (method == nullptr) {
        return false;
    }
    const bool saved = env->CallBooleanMethod(file, method, arguments...) == JNI_TRUE;
    return !env->ExceptionCheck() && saved;
}

}  // namespace

extern "C" {

JNIEXPORT jlong JNICALL Java_io_github_abooodbah_leanbook_BookCore_create(JNIEnv*, jclass) {
    return reinterpret_cast<jlong>(new Reader());
}

JNIEXPORT void JNICALL Java_io_github_abooodbah_leanbook_BookCore_destroy(JNIEnv*, jclass, jlong handle) {
    delete ReaderOf(handle);
}

// Opens a book from a file descriptor the caller keeps owning; the core keeps
// its own copy. Returns the reader's "book" or "bookError" message.
JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_open(
    JNIEnv* env, jclass, jlong handle, jint descriptor, jbyteArray displayName) {
    Reader* reader = ReaderOf(handle);
    const std::string name = Bytes(env, displayName);
    std::unique_ptr<DescriptorSource> source = DescriptorSource::Open(descriptor);
    std::lock_guard<std::mutex> guard(reader->lock);
    const std::string message = source == nullptr
                                    ? core::Library::OpenFailedMessage(name)
                                    : reader->library.Open(std::move(source), name, &reader->places,
                                                           &reader->bookmarks);
    return ToByteArray(env, message);
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_openFailed(
    JNIEnv* env, jclass, jbyteArray displayName) {
    return ToByteArray(env, core::Library::OpenFailedMessage(Bytes(env, displayName)));
}

JNIEXPORT jboolean JNICALL Java_io_github_abooodbah_leanbook_BookCore_activate(
    JNIEnv*, jclass, jlong handle, jint tab) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    return tab > 0 && reader->library.Activate(static_cast<unsigned>(tab)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_io_github_abooodbah_leanbook_BookCore_close(
    JNIEnv*, jclass, jlong handle, jint tab) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    if (tab > 0) {
        reader->library.Close(static_cast<unsigned>(tab));
    }
}

JNIEXPORT jint JNICALL Java_io_github_abooodbah_leanbook_BookCore_count(JNIEnv*, jclass, jlong handle) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    return static_cast<jint>(reader->library.Count());
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_find(
    JNIEnv* env, jclass, jlong handle, jint tab, jbyteArray query, jint id) {
    Reader* reader = ReaderOf(handle);
    const std::string text = Bytes(env, query);
    std::lock_guard<std::mutex> guard(reader->lock);
    return ToByteArray(env, reader->library.Find(tab > 0 ? static_cast<unsigned>(tab) : 0, text,
                                                 id >= 0 ? static_cast<unsigned>(id) : 0));
}

// A request for a path on the app origin that starts with "book/". Returns a
// ServedPart; a refused part has status 404 and no body.
JNIEXPORT jobject JNICALL Java_io_github_abooodbah_leanbook_BookCore_serve(
    JNIEnv* env, jclass, jlong handle, jbyteArray pathOnOrigin) {
    Reader* reader = ReaderOf(handle);
    const std::string path = Bytes(env, pathOnOrigin);
    core::ServedPart part;
    {
        std::lock_guard<std::mutex> guard(reader->lock);
        part = reader->library.Serve(path);
    }
    jclass type = env->FindClass(kServedPartClass);
    if (type == nullptr) {
        return nullptr;
    }
    jmethodID constructor = env->GetMethodID(type, "<init>", "(I[B[B)V");
    if (constructor == nullptr) {
        return nullptr;
    }
    jbyteArray contentType = ToByteArray(env, part.contentType);
    jbyteArray body = ToByteArray(env, part.body);
    std::string().swap(part.body);
    if (contentType == nullptr || body == nullptr || env->ExceptionCheck()) {
        return nullptr;
    }
    return env->NewObject(type, constructor, static_cast<jint>(part.status), contentType, body);
}

// Places (docs/SPEC.md section 5): the app reads and writes the file; the
// core keeps the rules.
JNIEXPORT void JNICALL Java_io_github_abooodbah_leanbook_BookCore_loadPlaces(
    JNIEnv* env, jclass, jlong handle, jbyteArray text) {
    Reader* reader = ReaderOf(handle);
    const std::string bytes = Bytes(env, text);
    std::lock_guard<std::mutex> guard(reader->lock);
    reader->places.Load(bytes);
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_placesText(
    JNIEnv* env, jclass, jlong handle) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    return ToByteArray(env, reader->places.Serialize());
}

JNIEXPORT jboolean JNICALL Java_io_github_abooodbah_leanbook_BookCore_setPlace(
    JNIEnv* env, jclass, jlong handle, jbyteArray key, jbyteArray place, jlong seconds) {
    Reader* reader = ReaderOf(handle);
    const std::string bookKey = Bytes(env, key);
    const std::string bookPlace = Bytes(env, place);
    std::lock_guard<std::mutex> guard(reader->lock);
    return seconds >= 0 && reader->places.Set(bookKey, bookPlace, static_cast<std::uint64_t>(seconds))
               ? JNI_TRUE
               : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_io_github_abooodbah_leanbook_BookCore_clearPlaces(
    JNIEnv*, jclass, jlong handle) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    reader->places.Clear();
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_openOversized(
    JNIEnv* env, jclass, jlong handle, jbyteArray displayName, jlong size) {
    Reader* reader = ReaderOf(handle);
    const std::string name = Bytes(env, displayName);
    std::lock_guard<std::mutex> guard(reader->lock);
    return ToByteArray(env, reader->library.Open(std::make_unique<SizeOnlySource>(
                                                     static_cast<std::uint64_t>(size < 0 ? 0 : size)),
                                                 name, &reader->places, &reader->bookmarks));
}

// Bookmarks (docs/SPEC.md section 5), as the places: the core keeps the
// rules, and the app's BookmarkFile (BookmarkFile.kt) writes the file. A
// change that it could not save is undone.
JNIEXPORT void JNICALL Java_io_github_abooodbah_leanbook_BookCore_loadBookmarks(
    JNIEnv* env, jclass, jlong handle, jbyteArray text) {
    Reader* reader = ReaderOf(handle);
    const std::string bytes = Bytes(env, text);
    std::lock_guard<std::mutex> guard(reader->lock);
    reader->bookmarks.Load(bytes);
}

// The reader's answer to addBookmark or removeBookmark, or null for a
// message that breaks the rules.
JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_changeBookmarks(
    JNIEnv* env, jclass, jlong handle, jboolean add, jbyteArray key, jbyteArray place, jint permille,
    jlong seconds, jobject file) {
    Reader* reader = ReaderOf(handle);
    const std::string bookKey = Bytes(env, key);
    const std::string bookPlace = Bytes(env, place);
    if (permille < 0 || seconds < 0) {
        return nullptr;
    }
    std::lock_guard<std::mutex> guard(reader->lock);
    const std::string answer = core::ChangeBookmarks(
        reader->bookmarks, add ? core::BookmarkChange::Add : core::BookmarkChange::Remove, bookKey, bookPlace,
        static_cast<unsigned>(permille), static_cast<std::uint64_t>(seconds), [&](const std::string& text) {
            const bool saved = CallFile(env, file, "save", "([BZ)Z", ToByteArray(env, text),
                                        reader->bookmarks.Damaged() ? JNI_TRUE : JNI_FALSE);
            if (saved) {
                reader->bookmarks.ForgetDamage();
            }
            return saved;
        });
    return answer.empty() ? nullptr : ToByteArray(env, answer);
}

JNIEXPORT jboolean JNICALL Java_io_github_abooodbah_leanbook_BookCore_clearBookmarks(
    JNIEnv* env, jclass, jlong handle, jobject file) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    const bool cleared = core::ClearBookmarks(
        reader->bookmarks, [&](const std::string&) { return CallFile(env, file, "clear", "()Z"); });
    if (cleared) {
        reader->bookmarks.ForgetDamage();
    }
    return cleared ? JNI_TRUE : JNI_FALSE;
}

// Requests (docs/SPEC.md section 3), by the desktop's HostRules.h and the
// Windows host's order: off the origin is refused; book/ goes to the
// library; anything else must name a reader file of a known type.
JNIEXPORT jobject JNICALL Java_io_github_abooodbah_leanbook_BookCore_route(
    JNIEnv* env, jclass, jlong handle, jbyteArray urlBytes, jboolean isGet) {
    const std::string url = Bytes(env, urlBytes);
    jint kind = kNotFound;
    jint status = 404;
    std::string contentType;
    std::string body;
    std::string assetPath;
    const std::optional<std::string> path = host_rules::PathOnOrigin(url, kOrigin);
    if (!host_rules::IsAppRequest(url, kOrigin)) {
        kind = kRefused;
        status = 403;
    } else if (path && host_rules::StartsWithIgnoringCase(*path, host_rules::kBookPrefix)) {
        kind = kBookPart;
        if (isGet) {
            Reader* reader = ReaderOf(handle);
            core::ServedPart part;
            {
                std::lock_guard<std::mutex> guard(reader->lock);
                part = reader->library.Serve(*path);
            }
            if (part.status == 200) {
                status = 200;
                contentType = std::move(part.contentType);
                body = std::move(part.body);
            }
        }
    } else {
        const std::string asset = host_rules::AssetPath(url, kOrigin);
        const char* type = asset.empty() ? nullptr : host_rules::AssetContentType(asset);
        if (isGet && type != nullptr) {
            kind = kAsset;
            status = 200;
            contentType = type;
            assetPath = asset;
        }
    }
    jclass routed = env->FindClass(kRoutedClass);
    if (routed == nullptr) {
        return nullptr;
    }
    jmethodID constructor = env->GetMethodID(routed, "<init>", "(II[B[B[B)V");
    if (constructor == nullptr) {
        return nullptr;
    }
    jbyteArray typeArray = ToByteArray(env, contentType);
    jbyteArray bodyArray = ToByteArray(env, body);
    std::string().swap(body);
    jbyteArray assetArray = ToByteArray(env, assetPath);
    if (typeArray == nullptr || bodyArray == nullptr || assetArray == nullptr || env->ExceptionCheck()) {
        return nullptr;
    }
    return env->NewObject(routed, constructor, kind, status, typeArray, bodyArray, assetArray);
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_origin(JNIEnv* env, jclass) {
    return ToByteArray(env, kOrigin);
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_bookPartPolicy(JNIEnv* env, jclass) {
    return ToByteArray(env, core::kBookPartPolicy);
}

JNIEXPORT jboolean JNICALL Java_io_github_abooodbah_leanbook_BookCore_allowedNavigation(
    JNIEnv* env, jclass, jbyteArray url) {
    return host_rules::IsAllowedNavigation(Bytes(env, url), kOrigin) ? JNI_TRUE : JNI_FALSE;
}

// The link to hand to Android, or null when LeanBook must not open it.
JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_externalLink(
    JNIEnv* env, jclass, jbyteArray href) {
    const std::optional<std::string> link = core::NormalizeExternalLink(Bytes(env, href));
    return link ? ToByteArray(env, *link) : nullptr;
}

// The desktop's test line for a chapter the reader shows, or null for a
// cause the reader never sends.
JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_chapterLine(
    JNIEnv* env, jclass, jlong index, jbyteArray cause) {
    if (index < 0) {
        return nullptr;
    }
    const std::optional<std::string> line =
        host_rules::ChapterLine(static_cast<std::uint64_t>(index), Bytes(env, cause));
    return line ? ToByteArray(env, *line) : nullptr;
}

// Settings (docs/SPEC.md section 5), saved under the desktop's names:
// Theme, Language and the reading options. A name or value the desktop
// would not accept changes nothing.
JNIEXPORT jboolean JNICALL Java_io_github_abooodbah_leanbook_BookCore_setSetting(
    JNIEnv* env, jclass, jlong handle, jbyteArray nameBytes, jbyteArray valueBytes) {
    Reader* reader = ReaderOf(handle);
    const std::string name = Bytes(env, nameBytes);
    const std::string value = Bytes(env, valueBytes);
    std::lock_guard<std::mutex> guard(reader->lock);
    if (name == "Theme") {
        if (!settings::IsThemeName(value)) {
            return JNI_FALSE;
        }
        reader->theme = settings::ParseTheme(value);
        return JNI_TRUE;
    }
    if (name == "Language") {
        if (!settings::IsLanguageName(value)) {
            return JNI_FALSE;
        }
        reader->language = settings::ParseLanguage(value);
        return JNI_TRUE;
    }
    // Only the saved names here; the page's names come through setReading.
    for (const settings::ReadingOptionName& option : settings::kReadingOptionNames) {
        if (name == option.name) {
            return settings::SetReadingOption(&reader->reading, name, value) ? JNI_TRUE : JNI_FALSE;
        }
    }
    return JNI_FALSE;
}

// A reading option by the page's name (textSize) or the saved one.
JNIEXPORT jboolean JNICALL Java_io_github_abooodbah_leanbook_BookCore_setReading(
    JNIEnv* env, jclass, jlong handle, jbyteArray name, jbyteArray value) {
    Reader* reader = ReaderOf(handle);
    const std::string option = Bytes(env, name);
    const std::string choice = Bytes(env, value);
    std::lock_guard<std::mutex> guard(reader->lock);
    return settings::SetReadingOption(&reader->reading, option, choice) ? JNI_TRUE : JNI_FALSE;
}

// Every setting as "Name=value" lines, for the app's preferences.
JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_settingsText(
    JNIEnv* env, jclass, jlong handle) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    std::string text = "Theme=";
    text += settings::ThemeName(reader->theme);
    text += "\nLanguage=";
    text += settings::LanguageName(reader->language);
    text += '\n';
    for (const settings::ReadingOptionName& option : settings::kReadingOptionNames) {
        text += option.name;
        text += '=';
        text += reader->reading.*(option.member);
        text += '\n';
    }
    return ToByteArray(env, text);
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_themeName(
    JNIEnv* env, jclass, jlong handle) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    return ToByteArray(env, settings::ThemeName(reader->theme));
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_themeMessage(
    JNIEnv* env, jclass, jlong handle) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    std::string json = "{\"type\":\"theme\",\"theme\":\"";
    json += settings::ThemeName(reader->theme);
    json += "\"}";
    return ToByteArray(env, json);
}

JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_readingMessage(
    JNIEnv* env, jclass, jlong handle) {
    Reader* reader = ReaderOf(handle);
    std::lock_guard<std::mutex> guard(reader->lock);
    return ToByteArray(env, settings::ReadingOptionsJson(reader->reading));
}

// The host message, as the Windows host writes it, with platform android.
JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_hostMessage(
    JNIEnv* env, jclass, jlong handle, jbyteArray version, jbyteArray systemLanguage) {
    Reader* reader = ReaderOf(handle);
    const std::string versionText = Bytes(env, version);
    const std::string systemTag = Bytes(env, systemLanguage);
    std::lock_guard<std::mutex> guard(reader->lock);
    std::string json = "{\"type\":\"host\",\"platform\":\"android\",\"version\":\"";
    core::AppendJsonString(json, versionText);
    json += "\",\"language\":\"";
    json += settings::LanguageName(reader->language);
    json += "\",\"systemLanguage\":\"";
    core::AppendJsonString(json, systemTag);
    json += "\"}";
    return ToByteArray(env, json);
}

// The reader page in the interface language, for the first paint.
JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_readerUrl(
    JNIEnv* env, jclass, jlong handle, jbyteArray systemLanguage) {
    Reader* reader = ReaderOf(handle);
    const std::string systemTag = Bytes(env, systemLanguage);
    std::lock_guard<std::mutex> guard(reader->lock);
    std::string base(kOrigin);
    base += host_rules::kReaderPage;
    return ToByteArray(env, settings::ReaderUrl(base, reader->language, systemTag));
}

// The interface language the page shows: "en", "zh-CN", "ja" or "ru".
JNIEXPORT jbyteArray JNICALL Java_io_github_abooodbah_leanbook_BookCore_interfaceLanguage(
    JNIEnv* env, jclass, jlong handle, jbyteArray systemLanguage) {
    Reader* reader = ReaderOf(handle);
    const std::string systemTag = Bytes(env, systemLanguage);
    std::lock_guard<std::mutex> guard(reader->lock);
    return ToByteArray(env, settings::ResolveInterfaceLanguage(reader->language, systemTag));
}

}  // extern "C"
