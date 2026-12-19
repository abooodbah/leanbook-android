#include "core/Css.h"

#include <cstdint>
#include <vector>

#include "core/Xml.h"

namespace leanbook::core::detail {
namespace {

bool IsHex(char character) {
    return (character >= '0' && character <= '9') || (character >= 'a' && character <= 'f') ||
           (character >= 'A' && character <= 'F');
}

int HexValue(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }
    if (character >= 'a' && character <= 'f') {
        return character - 'a' + 10;
    }
    return character - 'A' + 10;
}

bool IsNewline(char character) {
    return character == '\n' || character == '\r' || character == '\f';
}

bool IsWhitespace(char character) {
    return character == ' ' || character == '\t' || IsNewline(character);
}

bool IsNameStart(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           character == '_' || static_cast<unsigned char>(character) >= 0x80;
}

bool IsNameCharacter(char character) {
    return IsNameStart(character) || (character >= '0' && character <= '9') || character == '-';
}

char LowerAscii(char character) {
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
}

class Scanner final {
public:
    Scanner(std::string_view css, const CssUrlRewriter& rewrite) : css_(css), rewrite_(rewrite) {}

    std::string Run();

private:
    enum class Paren { Other, ImageSet };

    bool At(std::size_t offset, char character) const {
        return index_ + offset < css_.size() && css_[index_ + offset] == character;
    }
    char Peek(std::size_t offset = 0) const {
        return index_ + offset < css_.size() ? css_[index_ + offset] : '\0';
    }
    bool ValidEscapeAt(std::size_t position) const {
        return position + 1 < css_.size() && css_[position] == '\\' && !IsNewline(css_[position + 1]);
    }
    bool StartsIdentifierAt(std::size_t position) const;

    // Reads one escape after its backslash, appending the decoded text.
    void ReadEscape(std::string& decoded);
    std::string ReadName();
    // Reads a quoted string from the quote; returns its decoded value.
    std::string ReadString();
    void SkipWhitespace();
    void CopyComment();
    void ReadUrlFunction(bool quotedOnly);
    // Skips the rest of a function, through the ")" that closes it.
    void SkipToClosingParenthesis();
    void WriteUrl(std::string_view url, CssUrlUse use, bool asFunction);

    std::string_view css_;
    const CssUrlRewriter& rewrite_;
    std::size_t index_ = 0;
    std::string output_;
    std::vector<Paren> parens_;
    bool pendingImport_ = false;
};

bool Scanner::StartsIdentifierAt(std::size_t position) const {
    if (position >= css_.size()) {
        return false;
    }
    const char first = css_[position];
    if (first == '-') {
        if (position + 1 >= css_.size()) {
            return false;
        }
        const char second = css_[position + 1];
        return IsNameStart(second) || second == '-' || ValidEscapeAt(position + 1);
    }
    return IsNameStart(first) || ValidEscapeAt(position);
}

void Scanner::ReadEscape(std::string& decoded) {
    // index_ is just past the backslash.
    if (index_ >= css_.size()) {
        AppendUtf8(decoded, 0xFFFD);
        return;
    }
    if (IsHex(css_[index_])) {
        std::uint32_t value = 0;
        std::size_t digits = 0;
        while (digits < 6 && index_ < css_.size() && IsHex(css_[index_])) {
            value = value * 16 + static_cast<std::uint32_t>(HexValue(css_[index_]));
            ++index_;
            ++digits;
        }
        if (index_ < css_.size() && IsWhitespace(css_[index_])) {
            if (css_[index_] == '\r' && At(1, '\n')) {
                ++index_;
            }
            ++index_;
        }
        if (value == 0 || (value >= 0xD800 && value <= 0xDFFF) || value > 0x10FFFF) {
            value = 0xFFFD;
        }
        AppendUtf8(decoded, value);
        return;
    }
    decoded.push_back(css_[index_]);
    ++index_;
}

std::string Scanner::ReadName() {
    std::string decoded;
    while (index_ < css_.size()) {
        const char character = css_[index_];
        if (IsNameCharacter(character)) {
            decoded.push_back(character);
            ++index_;
        } else if (ValidEscapeAt(index_)) {
            ++index_;
            ReadEscape(decoded);
        } else {
            break;
        }
    }
    return decoded;
}

std::string Scanner::ReadString() {
    const char quote = css_[index_];
    ++index_;
    std::string decoded;
    while (index_ < css_.size()) {
        const char character = css_[index_];
        if (character == quote) {
            ++index_;
            break;
        }
        if (IsNewline(character)) {
            break;  // a bad string ends at the line; the newline is not part of it
        }
        if (character == '\\') {
            ++index_;
            if (index_ < css_.size() && IsNewline(css_[index_])) {
                if (css_[index_] == '\r' && At(1, '\n')) {
                    ++index_;
                }
                ++index_;
                continue;
            }
            ReadEscape(decoded);
            continue;
        }
        decoded.push_back(character);
        ++index_;
    }
    return decoded;
}

void Scanner::SkipWhitespace() {
    while (index_ < css_.size() && IsWhitespace(css_[index_])) {
        ++index_;
    }
}

void Scanner::CopyComment() {
    const std::size_t end = css_.find("*/", index_ + 2);
    const std::size_t stop = end == std::string_view::npos ? css_.size() : end + 2;
    output_.append(css_.substr(index_, stop - index_));
    index_ = stop;
}

void Scanner::SkipToClosingParenthesis() {
    int depth = 0;
    while (index_ < css_.size()) {
        const char character = css_[index_];
        if (character == '/' && At(1, '*')) {
            const std::size_t end = css_.find("*/", index_ + 2);
            index_ = end == std::string_view::npos ? css_.size() : end + 2;
        } else if (character == '"' || character == '\'') {
            ReadString();
        } else if (character == '\\' && ValidEscapeAt(index_)) {
            index_ += 2;
        } else if (character == '(') {
            ++depth;
            ++index_;
        } else if (character == ')') {
            ++index_;
            if (depth-- == 0) {
                return;
            }
        } else {
            ++index_;
        }
    }
}

void Scanner::WriteUrl(std::string_view url, CssUrlUse use, bool asFunction) {
    const std::string target = rewrite_(url, use);
    if (target.empty()) {
        // A URL that names no usable part of the book becomes the keyword
        // none: a browser never requests it and records nothing. Where none
        // is not allowed, the browser drops that value or declaration.
        output_ += "none";
        return;
    }
    if (asFunction) {
        output_ += "url(";
    }
    output_.push_back('"');
    for (const char character : target) {
        // The rewriter returns percent-encoded paths; these never occur, but
        // a string must stay a string whatever it is given.
        if (character == '"' || character == '\\' || IsNewline(character)) {
            output_ += "%22";
        } else {
            output_.push_back(character);
        }
    }
    output_.push_back('"');
    if (asFunction) {
        output_.push_back(')');
    }
}

void Scanner::ReadUrlFunction(bool quotedOnly) {
    // index_ is just past "(".
    SkipWhitespace();
    if (At(0, '"') || At(0, '\'')) {
        const std::string url = ReadString();
        // A valid url() holds only its string; anything else before the ")"
        // goes with it.
        SkipToClosingParenthesis();
        WriteUrl(url, CssUrlUse::Any, true);
        return;
    }
    if (quotedOnly) {
        // src() takes only a string; any other src() is not a URL.
        SkipToClosingParenthesis();
        WriteUrl(std::string_view(), CssUrlUse::Any, true);
        return;
    }
    // An unquoted URL token, up to ")". Quotes, "(" and control characters
    // make it a bad URL, which is consumed to the next ")".
    std::string url;
    bool bad = false;
    while (index_ < css_.size()) {
        const char character = css_[index_];
        if (character == ')') {
            ++index_;
            break;
        }
        if (IsWhitespace(character)) {
            SkipWhitespace();
            if (At(0, ')')) {
                ++index_;
                break;
            }
            bad = true;
            continue;
        }
        if (character == '"' || character == '\'' || character == '(' ||
            static_cast<unsigned char>(character) < 0x20 || character == 0x7F) {
            bad = true;
            ++index_;
            continue;
        }
        if (character == '\\') {
            if (ValidEscapeAt(index_)) {
                ++index_;
                ReadEscape(url);
            } else {
                bad = true;
                ++index_;
            }
            continue;
        }
        url.push_back(character);
        ++index_;
    }
    WriteUrl(bad ? std::string_view() : std::string_view(url), CssUrlUse::Any, true);
}

std::string Scanner::Run() {
    output_.reserve(css_.size() + css_.size() / 8);
    while (index_ < css_.size()) {
        const char character = css_[index_];
        if (character == '/' && At(1, '*')) {
            CopyComment();
            continue;
        }
        if (character == '"' || character == '\'') {
            const std::size_t start = index_;
            const std::string value = ReadString();
            const bool inImageSet = !parens_.empty() && parens_.back() == Paren::ImageSet;
            if (inImageSet) {
                WriteUrl(value, CssUrlUse::Any, false);
            } else if (pendingImport_) {
                WriteUrl(value, CssUrlUse::Import, false);
            } else {
                output_.append(css_.substr(start, index_ - start));
            }
            continue;
        }
        if (character == '@' && StartsIdentifierAt(index_ + 1)) {
            const std::size_t start = index_;
            ++index_;
            std::string name = ReadName();
            for (char& letter : name) {
                letter = LowerAscii(letter);
            }
            if (name == "import") {
                pendingImport_ = true;
            }
            output_.append(css_.substr(start, index_ - start));
            continue;
        }
        if (StartsIdentifierAt(index_)) {
            const std::size_t start = index_;
            std::string name = ReadName();
            for (char& letter : name) {
                letter = LowerAscii(letter);
            }
            if (At(0, '(')) {
                ++index_;
                if (name == "url") {
                    ReadUrlFunction(false);
                } else if (name == "src") {
                    ReadUrlFunction(true);
                } else {
                    output_.append(css_.substr(start, index_ - start));
                    const bool imageSet = name == "image-set" || name == "-webkit-image-set";
                    parens_.push_back(imageSet ? Paren::ImageSet : Paren::Other);
                }
                continue;
            }
            output_.append(css_.substr(start, index_ - start));
            continue;
        }
        if (character == '\\') {
            // A backslash that starts no escape stands for itself.
            output_.push_back(character);
            ++index_;
            continue;
        }
        if (character == '(' || character == '[' || character == '{') {
            parens_.push_back(Paren::Other);
        } else if ((character == ')' || character == ']' || character == '}') && !parens_.empty()) {
            parens_.pop_back();
        }
        if (character == ';' || character == '{' || character == '}') {
            pendingImport_ = false;
        }
        output_.push_back(character);
        ++index_;
    }
    return std::move(output_);
}

}  // namespace

std::string SanitizeCss(std::string_view css, const CssUrlRewriter& rewrite) {
    return Scanner(css, rewrite).Run();
}

}  // namespace leanbook::core::detail
