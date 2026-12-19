// book-dump: what the core gives the reader for each book in a folder, as
// lines of lengths and SHA-256 sums, for the core-output comparison
// (docs/SPEC.md section 2). The instrumented test CoreOutputTest writes the
// same lines from the core built for Android, through the app's JNI layer,
// and both are compared with desktop-core-output.txt, written by this tool
// built from the desktop repository itself.
//
//   book-dump BOOK_DIR FIND_CASES QUERIES > output.txt
//
// For each .epub file, in byte order of the names:
//   book <name>
//   open <bytes> <sha256>                       Library::Open's message
//   serve <spine index> <status> <type> <bytes> <sha256>   each spine item
//   cover <status> <type> <bytes> <sha256>      the cover, when there is one
//   find <number> <bytes> <sha256>              Library::Find, each query
// A book that does not open has its open line only.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "core/ByteSource.h"
#include "core/Epub.h"
#include "core/Library.h"

namespace {

namespace core = leanbook::core;

// SHA-256 (FIPS 180-4), for the dump only.
std::string Sha256(const std::string& data) {
    static constexpr std::uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    std::uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                          0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string message = data;
    const std::uint64_t bits = static_cast<std::uint64_t>(data.size()) * 8;
    message.push_back(static_cast<char>(0x80));
    while (message.size() % 64 != 56) {
        message.push_back('\0');
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        message.push_back(static_cast<char>((bits >> shift) & 0xff));
    }
    const auto rotate = [](std::uint32_t value, int count) { return (value >> count) | (value << (32 - count)); };
    for (std::size_t block = 0; block < message.size(); block += 64) {
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            const auto* p = reinterpret_cast<const unsigned char*>(message.data() + block + i * 4);
            w[i] = (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t s1 = rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25);
            const std::uint32_t ch = (e & f) ^ (~e & g);
            const std::uint32_t t1 = hh + s1 + ch + k[i] + w[i];
            const std::uint32_t s0 = rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = s0 + maj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    std::string hex;
    char digits[9];
    for (const std::uint32_t value : h) {
        std::snprintf(digits, sizeof digits, "%08x", value);
        hex += digits;
    }
    return hex;
}

std::string Measure(const std::string& bytes) {
    return std::to_string(bytes.size()) + " " + Sha256(bytes);
}

// Every byte outside A-Z, a-z, 0-9, "-._~" and "/" as %XX.
std::string EncodePath(const std::string& path) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : path) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
            c == '.' || c == '_' || c == '~' || c == '/') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 15]);
        }
    }
    return out;
}

void AppendUtf8(std::string& output, unsigned value) {
    if (value < 0x80) {
        output += static_cast<char>(value);
    } else if (value < 0x800) {
        output += static_cast<char>(0xC0 | (value >> 6));
        output += static_cast<char>(0x80 | (value & 0x3F));
    } else {
        output += static_cast<char>(0xE0 | (value >> 12));
        output += static_cast<char>(0x80 | ((value >> 6) & 0x3F));
        output += static_cast<char>(0x80 | (value & 0x3F));
    }
}

// find-cases.txt's escapes: \t, \\ and \uXXXX.
std::string Unescape(const std::string& text) {
    std::string output;
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == '\\' && index + 1 < text.size()) {
            const char next = text[index + 1];
            if (next == 't') {
                output += '\t';
                ++index;
                continue;
            }
            if (next == '\\') {
                output += '\\';
                ++index;
                continue;
            }
            if (next == 'u' && index + 5 < text.size()) {
                AppendUtf8(output, static_cast<unsigned>(std::stoul(text.substr(index + 2, 4), nullptr, 16)));
                index += 5;
                continue;
            }
        }
        output += text[index];
    }
    return output;
}

std::vector<std::string> Lines(const char* path) {
    std::ifstream file(path, std::ios::binary);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty() && line[0] != '#') {
            lines.push_back(line);
        }
    }
    return lines;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Usage: book-dump BOOK_DIR FIND_CASES QUERIES\n";
        return 2;
    }
    std::vector<std::string> queries;
    for (const std::string& line : Lines(argv[2])) {
        queries.push_back(Unescape(line.substr(0, line.find('\t'))));
    }
    for (const std::string& line : Lines(argv[3])) {
        queries.push_back(line);
    }
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(argv[1])) {
        if (entry.is_regular_file() && entry.path().extension() == ".epub") {
            names.push_back(entry.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) {
        const std::filesystem::path path = std::filesystem::path(argv[1]) / name;
        std::cout << "book " << name << "\n";
        core::Library library;
        const std::string message = library.Open(core::FileSource::Open(path), name);
        std::cout << "open " << Measure(message) << "\n";
        const core::OpenResult opened = core::OpenBookFile(path);
        if (!opened.ok || message.rfind("{\"type\":\"book\",\"tab\":1,", 0) != 0) {
            continue;
        }
        const core::BookInfo& info = opened.book->Info();
        for (std::size_t index = 0; index < info.spine.size(); ++index) {
            const core::ServedPart part = library.Serve("book/1/1/" + EncodePath(info.spine[index].path));
            std::cout << "serve " << index << " " << part.status << " " << part.contentType << " "
                      << Measure(part.body) << "\n";
        }
        if (!info.coverPath.empty()) {
            const core::ServedPart part = library.Serve("book/1/1/" + EncodePath(info.coverPath));
            std::cout << "cover " << part.status << " " << part.contentType << " " << Measure(part.body) << "\n";
        }
        for (std::size_t index = 0; index < queries.size(); ++index) {
            std::cout << "find " << index << " "
                      << Measure(library.Find(1, queries[index], static_cast<unsigned>(index))) << "\n";
        }
    }
    return 0;
}
