#pragma once

// The hosts' own strings: dialog titles, the file type name and the messages
// shown when the reader cannot start. They are the host.* keys of
// assets/text.js, built into the hosts by scripts/host-text.mjs, so the
// interface and the hosts share one string table (docs/SPEC.md section 8).

#include <string_view>

namespace leanbook::host_text {

struct Row {
    const char* language;
    const char* key;
    const char* text;
};

inline constexpr Row kRows[] = {
#include "HostText.inc"
};

// The text of a key in a language ("en", "zh-CN", "ja" or "ru"), the English text
// when the language lacks it, or the key itself when no language has it.
inline std::string_view Text(std::string_view language, std::string_view key) {
    const char* english = nullptr;
    for (const Row& row : kRows) {
        if (key == row.key) {
            if (language == row.language) {
                return row.text;
            }
            if (std::string_view(row.language) == "en") {
                english = row.text;
            }
        }
    }
    return english != nullptr ? std::string_view(english) : key;
}

}  // namespace leanbook::host_text
