// Reimplementation of the original cpTokenizer (dx.dll) used for every *.ini / *.cfg of the game.
//
// Original behaviour (dx.dll, Ghidra): cpTokenizer::tokenize @10002530, load(const char*) @10002020,
// token @10002210, intTokenVal @100022a0 (sscanf "%d"), floatTokenVal @10002420 (sscanf "%f"),
// hexTokenVal @10002350 ("0x"-prefixed, else 0). Constructor cpTokenizer::cpTokenizer @10001d30 takes the delimiter set and a
// lowercase flag. HotRod.exe constructs it with "\t" (s_Tab (0x488304), 15 call sites) and once with
// " \t" + lowercase (s_IniDelimSpaceTab (0x48f448), cfg/Tires.ini).
//  - Lines end at "\r\n", "\n" or a lone "\r"; line buffer is 4096 bytes.
//  - Tokens are split with strtok(delimiters): runs of delimiters collapse, so "A\t\tB" is two tokens
//    and spaces inside a tab-delimited token are kept verbatim (incl. trailing spaces).
//  - A token beginning with "//" ends the line (full-line and trailing comments).
//  - Only lines with >= 1 token are stored (blank/comment-only lines are dropped, @10002716).
//  - There are no [sections] and no key=value syntax in any shipped file.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hr::core {

class Tokenizer {
public:
    static constexpr std::string_view kTab = "\t";
    static constexpr std::string_view kSpaceTab = " \t";

    using Line = std::vector<std::string>;

    Tokenizer() = default;
    explicit Tokenizer(std::string_view text, std::string_view delimiters = kTab, bool lowercase = false)
    {
        parse(text, delimiters, lowercase);
    }

    void parse(std::string_view text, std::string_view delimiters = kTab, bool lowercase = false);

    std::size_t lineCount() const { return lines_.size(); }
    std::size_t tokenCount(std::size_t line) const { return line < lines_.size() ? lines_[line].size() : 0; }
    // Out-of-range => empty string (the original asserts).
    const std::string& token(std::size_t line, std::size_t tok) const;
    int intToken(std::size_t line, std::size_t tok) const;     // "%d" semantics; 0 when not a number
    float floatToken(std::size_t line, std::size_t tok) const; // "%f" semantics; 0 when not a number
    std::uint32_t hexToken(std::size_t line, std::size_t tok) const;

    const std::vector<Line>& lines() const { return lines_; }

    // Convenience: lines whose first token equals key (ASCII case-insensitive).
    const Line* find(std::string_view key) const;
    std::vector<const Line*> findAll(std::string_view key) const;
    // First value (token 1) of key.
    std::optional<std::string> value(std::string_view key, std::size_t index = 1) const;

private:
    std::vector<Line> lines_;
};

int parseIntToken(std::string_view s);
float parseFloatToken(std::string_view s);

} // namespace hr::core
