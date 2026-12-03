#include "ui/text.h"

#include <format>

namespace hr::ui {

bool MenuFont::load(const core::Vfs& vfs, double scale, std::string& error)
{
    auto f = formats::font::loadFont2D(vfs, formats::font::kMenuFontDir, scale, error);
    if (!f) return false;
    font_ = std::move(*f);
    key_ = std::format("font{:.2f}_", scale);
    loaded_ = true;
    return true;
}

void MenuFont::draw(Painter& p, std::string_view text, int x, int y) const
{
    if (!loaded_) return;
    for (const auto& g : formats::font::layoutText(font_, text, x, y)) {
        const auto* glyph = font_.glyph(g.code);
        const Texture* t = p.texture(key_ + std::to_string(g.code), glyph->image);
        p.drawScaled(t, static_cast<float>(g.x), static_cast<float>(g.y), static_cast<float>(g.width),
                     static_cast<float>(g.height), true);
    }
}

} // namespace hr::ui

namespace hr::ui {

void MenuFont::draw(Painter& p, std::string_view text, int x, int y, glm::vec4 color) const
{
    if (!loaded_) return;
    if (!white_) { // white copies of the glyphs, made once
        white_ = std::make_unique<formats::font::Font2D>(font_);
        for (auto& g : white_->glyphs)
            if (g)
                for (std::size_t i = 0; i + 3 < g->image.rgba.size(); i += 4)
                    g->image.rgba[i] = g->image.rgba[i + 1] = g->image.rgba[i + 2] = 255;
    }
    for (const auto& g : formats::font::layoutText(font_, text, x, y)) {
        const Texture* t = p.texture(key_ + "w" + std::to_string(g.code), white_->glyph(g.code)->image);
        p.drawScaled(t, static_cast<float>(g.x), static_cast<float>(g.y), static_cast<float>(g.width),
                     static_cast<float>(g.height), true, color);
    }
}

} // namespace hr::ui
