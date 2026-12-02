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
