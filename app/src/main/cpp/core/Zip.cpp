#include "core/Zip.h"

#include <algorithm>
#include <cstring>
#include <limits>

#include "miniz.h"

namespace leanbook::core::detail {
namespace {

constexpr std::uint64_t kRatioThresholdBytes = 1024ull * 1024ull;
constexpr std::size_t kMaximumNameBytes = 512;
constexpr std::uint32_t kLocalHeaderSignature = 0x04034b50u;
constexpr std::size_t kLocalHeaderSize = 30;

std::uint16_t ReadLe16(const unsigned char* data) {
    return static_cast<std::uint16_t>(data[0] | (data[1] << 8));
}

std::uint32_t ReadLe32(const unsigned char* data) {
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) |
           (static_cast<std::uint32_t>(data[3]) << 24);
}

std::string Megabytes(std::uint64_t bytes) {
    return std::to_string(bytes / (1024ull * 1024ull));
}

void FailPartTooLarge(Failure& failure, const Limits& limits) {
    failure.Set("part-too-large", "A part of this book expands past LeanBook's " +
                                      Megabytes(limits.maximumPartBytes) + " MB limit.");
}

void FailCompressionRatio(Failure& failure) {
    failure.Set("compression-ratio",
                "A part of this book is compressed more than LeanBook allows, as in a ZIP bomb.");
}

// Divided rather than multiplied, so a forged compressed size cannot overflow
// the comparison.
bool BreaksRatio(std::uint64_t declared, std::uint64_t compressed, std::uint32_t maximum) {
    const std::uint64_t ratio = maximum == 0 ? 1 : maximum;
    return declared > kRatioThresholdBytes &&
           (compressed == 0 || (declared - 1) / ratio >= compressed);
}

std::size_t ReadFromSource(void* opaque, mz_uint64 offset, void* buffer, std::size_t size) {
    auto* source = static_cast<ByteSource*>(opaque);
    const std::uint64_t total = source->Size();
    if (offset >= total) {
        return 0;
    }
    const auto available = static_cast<std::size_t>(std::min<mz_uint64>(total - offset, size));
    return source->ReadAt(offset, buffer, available) ? available : 0;
}

}  // namespace

std::string LowercaseAscii(std::string_view value) {
    std::string output(value);
    for (char& character : output) {
        if (character >= 'A' && character <= 'Z') {
            character = static_cast<char>(character - 'A' + 'a');
        }
    }
    return output;
}

bool IsSafeEntryName(std::string_view name) {
    if (name.empty() || name.size() > kMaximumNameBytes) {
        return false;
    }
    if (name.front() == '/' || name.find('\\') != std::string_view::npos ||
        name.find('\0') != std::string_view::npos) {
        return false;
    }
    std::size_t start = 0;
    while (start <= name.size()) {
        const std::size_t slash = name.find('/', start);
        const std::size_t end = slash == std::string_view::npos ? name.size() : slash;
        const std::string_view segment = name.substr(start, end - start);
        if (segment == "..") {
            return false;
        }
        // A drive letter such as "C:" at the start of any segment.
        if (segment.size() >= 2 && segment[1] == ':' &&
            ((segment[0] >= 'A' && segment[0] <= 'Z') || (segment[0] >= 'a' && segment[0] <= 'z'))) {
            return false;
        }
        if (slash == std::string_view::npos) {
            break;
        }
        start = slash + 1;
    }
    return true;
}

struct ZipReader::Archive {
    mz_zip_archive zip{};
    bool initialised = false;
};

ZipReader::ZipReader(const Limits& limits)
    : limits_(limits), archive_(std::make_unique<Archive>()) {}

ZipReader::~ZipReader() {
    if (archive_->initialised) {
        mz_zip_reader_end(&archive_->zip);
    }
}

bool ZipReader::Open(ByteSource& source, Failure& failure) {
    source_ = &source;
    mz_zip_archive& zip = archive_->zip;
    zip.m_pRead = ReadFromSource;
    zip.m_pIO_opaque = source_;
    if (!mz_zip_reader_init(&zip, source.Size(), MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY)) {
        failure.Set("not-a-book", "This file is not a ZIP archive, so it is not an EPUB book.");
        return false;
    }
    archive_->initialised = true;

    const mz_uint count = mz_zip_reader_get_num_files(&zip);
    if (count > limits_.maximumEntries) {
        failure.Set("too-many-entries", "This book has more than " +
                                            std::to_string(limits_.maximumEntries) +
                                            " files inside, which is over LeanBook's limit.");
        return false;
    }

    entries_.reserve(count);
    byName_.reserve(count);
    byKey_.reserve(count);
    std::uint64_t total = 0;
    std::string name;
    for (mz_uint index = 0; index < count; ++index) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip, index, &stat)) {
            FailCorruptZip(failure);
            return false;
        }
        const mz_uint required = mz_zip_reader_get_filename(&zip, index, nullptr, 0);
        if (required == 0 || required > kMaximumNameBytes + 1) {
            failure.Set("unsafe-entry-name", "This book contains a file with an unsafe name.");
            return false;
        }
        name.assign(required, '\0');
        mz_zip_reader_get_filename(&zip, index, name.data(), required);
        name.resize(required - 1);

        ZipEntry entry;
        entry.name = name;
        entry.key = LowercaseAscii(name);
        entry.index = index;
        entry.compressedSize = stat.m_comp_size;
        entry.uncompressedSize = stat.m_uncomp_size;
        entry.localHeaderOffset = stat.m_local_header_ofs;
        entry.crc32 = stat.m_crc32;
        entry.method = stat.m_method;
        entry.encrypted = stat.m_is_encrypted != 0 || (stat.m_bit_flag & (1u | 0x40u)) != 0;
        entry.directory = !name.empty() && name.back() == '/';
        entry.rawNameHasNul = name.find('\0') != std::string::npos;

        if (entry.rawNameHasNul || !IsSafeEntryName(entry.name)) {
            failure.Set("unsafe-entry-name", "This book contains a file with an unsafe name.");
            return false;
        }
        if (!byName_.emplace(entry.name, entries_.size()).second) {
            failure.Set("duplicate-entry", "This book contains the same file twice.");
            return false;
        }
        if (entry.uncompressedSize > limits_.maximumTotalUncompressedBytes - total) {
            failure.Set("book-too-large", "This book expands past LeanBook's " +
                                              Megabytes(limits_.maximumTotalUncompressedBytes) +
                                              " MB limit, as in a ZIP bomb.");
            return false;
        }
        total += entry.uncompressedSize;
        if (!entry.directory &&
            BreaksRatio(entry.uncompressedSize, entry.compressedSize, limits_.maximumCompressionRatio)) {
            FailCompressionRatio(failure);
            return false;
        }
        byKey_.emplace(entry.key, entries_.size());
        entries_.push_back(std::move(entry));
    }
    return true;
}

const ZipEntry* ZipReader::Find(std::string_view name, Lookup* result) const {
    const auto exact = byName_.find(std::string(name));
    if (exact != byName_.end()) {
        if (result != nullptr) {
            *result = Lookup::Found;
        }
        return &entries_[exact->second];
    }
    const auto range = byKey_.equal_range(LowercaseAscii(name));
    const ZipEntry* found = nullptr;
    std::size_t matches = 0;
    for (auto it = range.first; it != range.second; ++it) {
        found = &entries_[it->second];
        ++matches;
    }
    if (result != nullptr) {
        *result = matches == 0 ? Lookup::Missing : matches == 1 ? Lookup::Found : Lookup::Ambiguous;
    }
    return matches == 1 ? found : nullptr;
}

bool ZipReader::Read(const ZipEntry& entry, std::string& output, Failure& failure) {
    output.clear();
    if (source_ == nullptr || entry.directory) {
        FailCorruptZip(failure);
        return false;
    }
    if (entry.encrypted) {
        failure.Set("encrypted-entry", "A file in this book is encrypted.");
        return false;
    }
    if (entry.method != 0 && entry.method != MZ_DEFLATED) {
        failure.Set("corrupt-zip", "This book uses a compression method LeanBook does not support.");
        return false;
    }
    const std::uint64_t declared = entry.uncompressedSize;
    if (declared > limits_.maximumPartBytes || declared > std::numeric_limits<std::size_t>::max()) {
        FailPartTooLarge(failure, limits_);
        return false;
    }
    if (BreaksRatio(declared, entry.compressedSize, limits_.maximumCompressionRatio)) {
        FailCompressionRatio(failure);
        return false;
    }
    if ((entry.method == 0 && entry.compressedSize != declared) ||
        (entry.compressedSize == 0 && declared != 0) ||
        entry.compressedSize > limits_.maximumPartBytes + kRatioThresholdBytes) {
        FailCorruptZip(failure);
        return false;
    }

    // Locate the data through the local header, with every offset checked
    // against the archive size.
    const std::uint64_t size = source_->Size();
    unsigned char header[kLocalHeaderSize];
    if (entry.localHeaderOffset > size || size - entry.localHeaderOffset < kLocalHeaderSize ||
        !source_->ReadAt(entry.localHeaderOffset, header, kLocalHeaderSize) ||
        ReadLe32(header) != kLocalHeaderSignature) {
        FailCorruptZip(failure);
        return false;
    }
    const std::uint64_t dataOffset = entry.localHeaderOffset + kLocalHeaderSize +
                                     ReadLe16(header + 26) + ReadLe16(header + 28);
    if (dataOffset > size || size - dataOffset < entry.compressedSize) {
        FailCorruptZip(failure);
        return false;
    }

    output.resize(static_cast<std::size_t>(declared));
    if (entry.method == 0) {
        if (declared != 0 && !source_->ReadAt(dataOffset, output.data(), output.size())) {
            output.clear();
            FailCorruptZip(failure);
            return false;
        }
    } else {
        std::string compressed(static_cast<std::size_t>(entry.compressedSize), '\0');
        if (!compressed.empty() &&
            !source_->ReadAt(dataOffset, compressed.data(), compressed.size())) {
            output.clear();
            FailCorruptZip(failure);
            return false;
        }
        // The output buffer is exactly the declared size. A stream that tries
        // to produce more stops with HAS_MORE_OUTPUT and fails.
        auto inflator = std::make_unique<tinfl_decompressor>();
        tinfl_init(inflator.get());
        std::size_t inputSize = compressed.size();
        std::size_t outputSize = output.size();
        auto* out = reinterpret_cast<mz_uint8*>(output.data());
        const tinfl_status status = tinfl_decompress(
            inflator.get(), reinterpret_cast<const mz_uint8*>(compressed.data()), &inputSize, out,
            out, &outputSize, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        if (status == TINFL_STATUS_HAS_MORE_OUTPUT) {
            output.clear();
            FailPartTooLarge(failure, limits_);
            return false;
        }
        if (status != TINFL_STATUS_DONE || outputSize != output.size()) {
            output.clear();
            FailCorruptZip(failure);
            return false;
        }
    }
    if (Crc32(output) != entry.crc32) {
        output.clear();
        FailCorruptZip(failure);
        return false;
    }
    return true;
}

std::uint32_t Crc32(std::string_view data) {
    return static_cast<std::uint32_t>(mz_crc32(
        MZ_CRC32_INIT, reinterpret_cast<const mz_uint8*>(data.data()), data.size()));
}

}  // namespace leanbook::core::detail
