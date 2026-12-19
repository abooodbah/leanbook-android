#pragma once

// Small helpers every host and the core share: JSON string escaping for the
// messages sent to the reader page, and a containment check for files served
// from the assets folder. Header only and free of platform headers.

#include <filesystem>
#include <string>
#include <string_view>

namespace leanbook::core {

// Whether candidate, once resolved, lies inside root.
inline bool IsPathWithin(
    const std::filesystem::path& root,
    const std::filesystem::path& candidate) {
    std::error_code rootError;
    std::error_code candidateError;
    const auto canonicalRoot = std::filesystem::canonical(root, rootError);
    const auto canonicalCandidate = std::filesystem::canonical(candidate, candidateError);
    if (rootError || candidateError) {
        return false;
    }

    auto rootPart = canonicalRoot.begin();
    auto candidatePart = canonicalCandidate.begin();
    for (; rootPart != canonicalRoot.end(); ++rootPart, ++candidatePart) {
        if (candidatePart == canonicalCandidate.end() || *rootPart != *candidatePart) {
            return false;
        }
    }
    return true;
}

// Appends value as the inside of a JSON string literal. U+2028 and U+2029
// are escaped too, so the result is also a valid JavaScript literal.
inline void AppendJsonString(std::string& output, std::string_view value) {
    static constexpr char kHex[] = "0123456789abcdef";
    // Characters that need no escaping are copied a run at a time.
    std::size_t runStart = 0;
    for (std::size_t index = 0; index < value.size(); ++index) {
        const auto character = static_cast<unsigned char>(value[index]);
        char control[] = "\\u0000";
        const char* replacement = nullptr;
        std::size_t consumed = 1;
        switch (character) {
            case '"': replacement = "\\\""; break;
            case '\\': replacement = "\\\\"; break;
            case '\b': replacement = "\\b"; break;
            case '\f': replacement = "\\f"; break;
            case '\n': replacement = "\\n"; break;
            case '\r': replacement = "\\r"; break;
            case '\t': replacement = "\\t"; break;
            default:
                if (character < 0x20) {
                    control[4] = kHex[(character >> 4) & 0xF];
                    control[5] = kHex[character & 0xF];
                    replacement = control;
                } else if (
                    character == 0xE2 && index + 2 < value.size() &&
                    static_cast<unsigned char>(value[index + 1]) == 0x80 &&
                    (static_cast<unsigned char>(value[index + 2]) == 0xA8 ||
                     static_cast<unsigned char>(value[index + 2]) == 0xA9)) {
                    replacement = static_cast<unsigned char>(value[index + 2]) == 0xA8
                                      ? "\\u2028"
                                      : "\\u2029";
                    consumed = 3;
                }
                break;
        }
        if (replacement == nullptr) {
            continue;
        }
        output.append(value.data() + runStart, index - runStart);
        output += replacement;
        index += consumed - 1;
        runStart = index + 1;
    }
    output.append(value.data() + runStart, value.size() - runStart);
}

inline std::string EscapeJsonString(std::string_view value) {
    std::string output;
    output.reserve(value.size() + 16);
    AppendJsonString(output, value);
    return output;
}

}  // namespace leanbook::core
