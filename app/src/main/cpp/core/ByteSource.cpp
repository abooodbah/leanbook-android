#include "core/ByteSource.h"

#include <cstring>
#include <system_error>

namespace leanbook::core {

bool MemorySource::ReadAt(std::uint64_t offset, void* buffer, std::size_t size) {
    if (offset > bytes_.size() || bytes_.size() - offset < size) {
        return false;
    }
    if (size != 0) {
        std::memcpy(buffer, bytes_.data() + offset, size);
    }
    return true;
}

std::unique_ptr<FileSource> FileSource::Open(const std::filesystem::path& path) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        return nullptr;
    }
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error) {
        return nullptr;
    }
    auto source = std::unique_ptr<FileSource>(new FileSource());
    source->stream_.open(path, std::ios::in | std::ios::binary);
    if (!source->stream_) {
        return nullptr;
    }
    source->size_ = static_cast<std::uint64_t>(size);
    return source;
}

bool FileSource::ReadAt(std::uint64_t offset, void* buffer, std::size_t size) {
    if (offset > size_ || size_ - offset < size) {
        return false;
    }
    stream_.clear();
    stream_.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!stream_) {
        return false;
    }
    stream_.read(static_cast<char*>(buffer), static_cast<std::streamsize>(size));
    return static_cast<std::size_t>(stream_.gcount()) == size;
}

}  // namespace leanbook::core
