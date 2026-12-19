#pragma once

// Where the core reads a book from. The core never holds the whole book: it
// reads the ZIP's central directory and then one part at a time, when a part
// is needed. Hosts may supply their own source (the Windows host opens files
// so that they can still be renamed while open).

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>

namespace leanbook::core {

class ByteSource {
public:
    virtual ~ByteSource() = default;
    virtual std::uint64_t Size() const = 0;
    // Reads exactly size bytes at offset, or returns false.
    virtual bool ReadAt(std::uint64_t offset, void* buffer, std::size_t size) = 0;
};

// Bytes in memory, for tests and the fuzz harness. The bytes must outlive the
// source.
class MemorySource final : public ByteSource {
public:
    explicit MemorySource(std::string_view bytes) : bytes_(bytes) {}
    std::uint64_t Size() const override { return bytes_.size(); }
    bool ReadAt(std::uint64_t offset, void* buffer, std::size_t size) override;

private:
    std::string_view bytes_;
};

// A regular file, opened read-only. Never written.
class FileSource final : public ByteSource {
public:
    // Returns nothing when the path is not a regular file that can be read.
    static std::unique_ptr<FileSource> Open(const std::filesystem::path& path);
    std::uint64_t Size() const override { return size_; }
    bool ReadAt(std::uint64_t offset, void* buffer, std::size_t size) override;

private:
    std::ifstream stream_;
    std::uint64_t size_ = 0;
};

}  // namespace leanbook::core
