#include "core/Sha1.h"

#include <cstring>
#include <string>

namespace leanbook::core::detail {
namespace {

std::uint32_t RotateLeft(std::uint32_t value, int bits) {
    return (value << bits) | (value >> (32 - bits));
}

}  // namespace

// FIPS 180-4, section 6.1.
std::array<std::uint8_t, 20> Sha1(std::string_view data) {
    std::uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
    std::string message(data);
    const std::uint64_t bitLength = static_cast<std::uint64_t>(data.size()) * 8u;
    message.push_back('\x80');
    while (message.size() % 64 != 56) {
        message.push_back('\0');
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        message.push_back(static_cast<char>((bitLength >> shift) & 0xFF));
    }
    for (std::size_t block = 0; block < message.size(); block += 64) {
        std::uint32_t w[80];
        for (int index = 0; index < 16; ++index) {
            const auto* bytes = reinterpret_cast<const unsigned char*>(message.data() + block + index * 4);
            w[index] = (static_cast<std::uint32_t>(bytes[0]) << 24) |
                       (static_cast<std::uint32_t>(bytes[1]) << 16) |
                       (static_cast<std::uint32_t>(bytes[2]) << 8) | static_cast<std::uint32_t>(bytes[3]);
        }
        for (int index = 16; index < 80; ++index) {
            w[index] = RotateLeft(w[index - 3] ^ w[index - 8] ^ w[index - 14] ^ w[index - 16], 1);
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int index = 0; index < 80; ++index) {
            std::uint32_t f = 0;
            std::uint32_t k = 0;
            if (index < 20) {
                f = (b & c) | (~b & d);
                k = 0x5A827999u;
            } else if (index < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (index < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            const std::uint32_t temp = RotateLeft(a, 5) + f + e + k + w[index];
            e = d;
            d = c;
            c = RotateLeft(b, 30);
            b = a;
            a = temp;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }
    std::array<std::uint8_t, 20> digest{};
    for (int index = 0; index < 5; ++index) {
        digest[index * 4] = static_cast<std::uint8_t>(h[index] >> 24);
        digest[index * 4 + 1] = static_cast<std::uint8_t>(h[index] >> 16);
        digest[index * 4 + 2] = static_cast<std::uint8_t>(h[index] >> 8);
        digest[index * 4 + 3] = static_cast<std::uint8_t>(h[index]);
    }
    return digest;
}

}  // namespace leanbook::core::detail
