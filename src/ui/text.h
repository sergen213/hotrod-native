// Menu text with cpFont2D (formats/font.h): glyph textures on the canvas, original layout quirks.
#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "formats/font.h"
#include "ui/painter.h"

namespace hr::ui {

class MenuFont {
public:
    // Loads menu/Font/HotRod01 at `scale` (0.53 menu fonts +0xb4/+0xbc, 0.35 small font +0xb8).
    bool load(const core::Vfs& vfs, double scale, std::string& error);
    bool loaded() const { return loaded_; }
    // cpFont2D::draw (0x413140): top-left of the first glyph at (x,y); no line breaks.
    void draw(Painter& p, std::string_view text, int x, int y) const;
    // Port: glyph shapes in `color` (the original glyphs are black; white labels need white glyphs).
    void draw(Painter& p, std::string_view text, int x, int y, glm::vec4 color) const;
    int width(std::string_view text) const { return formats::font::textWidth(font_, text); } // cpFont2D::width (0x413280)
    bool hasGlyph(unsigned char c) const { return font_.glyph(c) != nullptr; }                // Ui_FontHasGlyph (0x4134d0)

private:
    formats::font::Font2D font_;
    mutable std::unique_ptr<formats::font::Font2D> white_; // colour text glyphs, built on first use
    std::string key_;
    bool loaded_ = false;
};

} // namespace hr::ui
