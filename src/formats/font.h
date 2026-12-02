// cpFont2D: menu bitmap font (menu/Font/HotRod01/NNN.tga, one RGBA TGA per ASCII code). Spec: docs/re/ui.md §5.
//
// Glyphs keep their original pixels; each has a display size = trunc(src * scale) (cpFont2D::loadGlyph (0x413070)
// resizes the surface; the resampling filter is unknown, so the renderer stretches the source).
// Layout reproduces cpFont2D::draw (0x413140) (draw) and cpFont2D::width (0x413280) (width) including their quirks.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/image.h"
#include "core/vfs.h"

namespace hr::formats::font {

inline constexpr std::string_view kMenuFontDir = "menu/Font/HotRod01";
inline constexpr double kMenuScaleLarge = 0.53; // cpMenuSystem fonts +0xb4 and +0xbc
inline constexpr double kMenuScaleSmall = 0.35; // cpMenuSystem font +0xb8
inline constexpr double kDescenderDrop = 0.15;  // g j p q y drawn lower by trunc(0.15 * height)

struct Glyph {
    core::Image image; // original TGA pixels
    int width = 0;     // display size after scaling (= advance)
    int height = 0;
};

// Codes cpFont2D loads: 0x21..0x7e except '<' '=' '>' '\\' (cpFont2D::load (0x4132e0)).
constexpr bool isLoadedCode(unsigned char c)
{
    return c >= 0x21 && c <= 0x7e && c != '<' && c != '=' && c != '>' && c != '\\';
}

struct Font2D {
    std::array<std::optional<Glyph>, 256> glyphs;
    const Glyph* glyph(unsigned char c) const { return glyphs[c] ? &*glyphs[c] : nullptr; }
};

// Loads "<dir>/NNN.tga" for every loaded code. Fails if any glyph is missing or undecodable.
std::optional<Font2D> loadFont2D(const core::Vfs& vfs, std::string_view dir, double scale, std::string& error);

struct PlacedGlyph {
    unsigned char code = 0;
    int x = 0, y = 0; // top-left on the 800x600 canvas
    int width = 0, height = 0;
};

// Draw layout of `text` with its first glyph's top-left at (x,y): space advances width('t'),
// tab 10*width('t'), CR/LF and unloaded codes are skipped without advance (no line breaks).
std::vector<PlacedGlyph> layoutText(const Font2D& font, std::string_view text, int x, int y);
// Original width metric (cpFont2D::width (0x413280)): space counts width('A'), tab/unloaded count 0.
int textWidth(const Font2D& font, std::string_view text);

} // namespace hr::formats::font
