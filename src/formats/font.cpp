#include "formats/font.h"

#include <cstdio>

namespace hr::formats::font {

namespace {

int advanceOf(const Font2D& font, unsigned char c)
{
    const Glyph* g = font.glyph(c);
    return g ? g->width : 0;
}

} // namespace

std::optional<Font2D> loadFont2D(const core::Vfs& vfs, std::string_view dir, double scale, std::string& error)
{
    Font2D font;
    for (unsigned c = 0; c < 256; ++c) {
        if (!isLoadedCode(static_cast<unsigned char>(c))) continue;
        char name[16];
        std::snprintf(name, sizeof name, "/%03u.tga", c);
        const std::string path = std::string(dir) + name;
        const auto bytes = vfs.read(path);
        if (!bytes) {
            error = "font: missing " + path;
            return std::nullopt;
        }
        auto img = core::decodeImage(*bytes, path, error);
        if (!img) return std::nullopt;
        Glyph g;
        // ftol truncation, as cpFont2D::loadGlyph (0x413070) does for the resize.
        g.width = static_cast<int>(img->width * scale);
        g.height = static_cast<int>(img->height * scale);
        g.image = std::move(*img);
        font.glyphs[c] = std::move(g);
    }
    return font;
}

std::vector<PlacedGlyph> layoutText(const Font2D& font, std::string_view text, int x, int y)
{
    std::vector<PlacedGlyph> out;
    out.reserve(text.size());
    const int space = advanceOf(font, 't');
    for (unsigned char c : text) {
        if (c == ' ') {
            x += space;
        } else if (c == '\t') {
            x += space * 10;
        } else if (const Glyph* g = c == '\r' || c == '\n' ? nullptr : font.glyph(c)) {
            const bool descender = c == 'g' || c == 'j' || c == 'p' || c == 'q' || c == 'y';
            const int dy = descender ? static_cast<int>(g->height * kDescenderDrop) : 0;
            out.push_back({c, x, y + dy, g->width, g->height});
            x += g->width;
        }
    }
    return out;
}

int textWidth(const Font2D& font, std::string_view text)
{
    int w = 0;
    for (unsigned char c : text) {
        if (c == ' ') w += advanceOf(font, 'A');
        else if (c != '\r' && c != '\n') w += advanceOf(font, c);
    }
    return w;
}

} // namespace hr::formats::font
