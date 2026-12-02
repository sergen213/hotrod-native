#include "core/ini.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace hr::core {

namespace {

bool iequals(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

const std::string kEmpty;

} // namespace

void Tokenizer::parse(std::string_view text, std::string_view delimiters, bool lowercase)
{
    lines_.clear();
    constexpr std::size_t kLineMax = 4095; // original 4096-byte stack buffer incl. NUL
    std::size_t i = 0;
    while (i < text.size()) {
        std::size_t end = i;
        while (end < text.size() && text[end] != '\r' && text[end] != '\n') ++end;
        std::string_view raw = text.substr(i, std::min(end - i, kLineMax));
        i = end;
        if (i < text.size()) {
            if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            ++i;
        }
        Line line;
        std::size_t p = 0;
        while (p < raw.size()) {
            p = raw.find_first_not_of(delimiters, p);
            if (p == std::string_view::npos) break;
            std::size_t q = raw.find_first_of(delimiters, p);
            if (q == std::string_view::npos) q = raw.size();
            std::string_view tok = raw.substr(p, q - p);
            p = q;
            if (tok.starts_with("//")) break;
            std::string& t = line.emplace_back(tok);
            if (lowercase)
                for (char& c : t)
                    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        if (!line.empty()) lines_.push_back(std::move(line));
    }
}

const std::string& Tokenizer::token(std::size_t line, std::size_t tok) const
{
    if (line >= lines_.size() || tok >= lines_[line].size()) return kEmpty;
    return lines_[line][tok];
}

int parseIntToken(std::string_view s)
{
    const std::string z(s);
    int v = 0;
    return std::sscanf(z.c_str(), "%d", &v) == 1 ? v : 0;
}

float parseFloatToken(std::string_view s)
{
    const std::string z(s);
    float v = 0;
    return std::sscanf(z.c_str(), "%f", &v) == 1 ? v : 0.0f;
}

int Tokenizer::intToken(std::size_t line, std::size_t tok) const { return parseIntToken(token(line, tok)); }
float Tokenizer::floatToken(std::size_t line, std::size_t tok) const { return parseFloatToken(token(line, tok)); }

std::uint32_t Tokenizer::hexToken(std::size_t line, std::size_t tok) const
{
    // Mirrors hexTokenVal @10002350: only "0x"/"0X" prefixed; non-hex characters contribute 0.
    std::string s = token(line, tok).substr(0, 39);
    if (s.size() < 2 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return 0;
    std::uint32_t v = 0;
    for (std::size_t k = 2; k < s.size(); ++k) {
        char c = s[k];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        v *= 16;
        if (c >= '0' && c <= '9') v += static_cast<std::uint32_t>(c - '0');
        else if (c >= 'A' && c <= 'F') v += static_cast<std::uint32_t>(c - 'A' + 10);
    }
    return v;
}

const Tokenizer::Line* Tokenizer::find(std::string_view key) const
{
    for (const auto& l : lines_)
        if (iequals(l[0], key)) return &l;
    return nullptr;
}

std::vector<const Tokenizer::Line*> Tokenizer::findAll(std::string_view key) const
{
    std::vector<const Line*> out;
    for (const auto& l : lines_)
        if (iequals(l[0], key)) out.push_back(&l);
    return out;
}

std::optional<std::string> Tokenizer::value(std::string_view key, std::size_t index) const
{
    const Line* l = find(key);
    if (!l || index >= l->size()) return std::nullopt;
    return (*l)[index];
}

} // namespace hr::core
