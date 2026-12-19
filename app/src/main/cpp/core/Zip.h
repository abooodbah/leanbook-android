#pragma once

// Internal to the core: a bounded ZIP reader on top of miniz's central
// directory parser. Parts are read from the byte source one at a time.

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/ByteSource.h"
#include "core/Failure.h"
#include "core/Limits.h"

namespace leanbook::core::detail {

struct ZipEntry {
    std::string name;  // as stored in the archive
    std::string key;   // ASCII-lowercased name
    std::uint32_t index = 0;
    std::uint64_t compressedSize = 0;
    std::uint64_t uncompressedSize = 0;
    std::uint64_t localHeaderOffset = 0;
    std::uint32_t crc32 = 0;
    std::uint16_t method = 0;
    bool encrypted = false;
    bool directory = false;
    bool rawNameHasNul = false;
};

enum class Lookup { Found, Missing, Ambiguous };

class ZipReader final {
public:
    explicit ZipReader(const Limits& limits);
    ~ZipReader();
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;

    // Parses the central directory and checks every entry before anything is
    // inflated: the entry count, names, exact duplicates, the total declared
    // size, and the compression ratio of large entries. The source must
    // outlive the reader.
    bool Open(ByteSource& source, Failure& failure);

    // An exact match first; otherwise a match that ignores ASCII letter case,
    // if exactly one entry matches. Two entries that differ only in case, with
    // neither matching exactly, make the lookup ambiguous.
    const ZipEntry* Find(std::string_view name, Lookup* result = nullptr) const;
    const std::vector<ZipEntry>& Entries() const { return entries_; }

    // Inflates one entry into a buffer of exactly its declared size, within
    // the part and ratio limits, and checks its CRC.
    bool Read(const ZipEntry& entry, std::string& output, Failure& failure);

private:
    struct Archive;
    const Limits& limits_;
    ByteSource* source_ = nullptr;
    std::unique_ptr<Archive> archive_;
    std::vector<ZipEntry> entries_;
    std::unordered_map<std::string, std::size_t> byName_;
    std::unordered_multimap<std::string, std::size_t> byKey_;
};

// Validates one archive entry name against docs/SPEC.md section 6.
bool IsSafeEntryName(std::string_view name);

std::string LowercaseAscii(std::string_view value);

std::uint32_t Crc32(std::string_view data);

}  // namespace leanbook::core::detail
