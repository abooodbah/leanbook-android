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

#include "core/ByteSource.h"
#include "core/Library.h"
#include "core/Places.h"
#include "core/Serve.h"

namespace {

namespace core = leanbook::core;

constexpr char kServedPartClass[] = "io/github/abooodbah/leanbook/ServedPart";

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

// One reader's books and places. WebView threads serve parts while the main
// thread and the Find worker call in, so every call holds the lock.
struct Reader {
    std::mutex lock;
    core::Library library;
    core::PlaceStore places;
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
                                    : reader->library.Open(std::move(source), name, &reader->places);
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

}  // extern "C"
