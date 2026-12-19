#pragma once

// Internal to the core. A failure carries one of the stable error codes of
// docs/SPEC.md and the sentence the reader shows.

#include <string>

namespace leanbook::core::detail {

struct Failure {
    std::string code;
    std::string message;

    bool Failed() const { return !code.empty(); }
    void Set(const char* newCode, std::string newMessage) {
        if (code.empty()) {
            code = newCode;
            message = std::move(newMessage);
        }
    }
};

inline void FailCorruptZip(Failure& failure) {
    failure.Set("corrupt-zip", "This book's ZIP structure is damaged.");
}

inline void FailMalformedXml(Failure& failure) {
    failure.Set("xml-malformed", "This book contains XML that LeanBook cannot read.");
}

}  // namespace leanbook::core::detail
