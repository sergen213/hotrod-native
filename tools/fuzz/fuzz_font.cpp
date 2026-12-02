// cpFont2D layout/width (formats/font.cpp) with a glyph decoded from the input TGA and arbitrary text;
// the real menu font is used for the text half when the game data is present.
#include "formats/font.h"
#include "fuzz_common.h"

using namespace hr::formats;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    static const bool quiet = (hr::core::log::setLevel(hr::core::log::Level::Off), true);
    (void)quiet;
    static const std::optional<font::Font2D> real = [] {
        std::string err;
        const auto* vfs = hr::fuzz::gameVfs();
        return vfs ? font::loadFont2D(*vfs, font::kMenuFontDir, font::kMenuScaleLarge, err) : std::nullopt;
    }();
    if (size < 2) return 0;
    const std::size_t split = std::min<std::size_t>(data[0], size - 1);
    const std::string_view text(reinterpret_cast<const char*>(data + 1), split);
    std::string err;
    font::Font2D f;
    if (auto img = hr::core::decodeTga(hr::fuzz::bytes(data + 1 + split, size - 1 - split), err)) {
        font::Glyph g;
        g.width = int(img->width);
        g.height = int(img->height);
        g.image = std::move(*img);
        for (int c = 0; c < 256; ++c)
            if (font::isLoadedCode(static_cast<unsigned char>(c))) f.glyphs[std::size_t(c)] = g;
    }
    (void)font::layoutText(f, text, 10, 20);
    (void)font::textWidth(f, text);
    if (real) {
        (void)font::layoutText(*real, text, -5, 7);
        (void)font::textWidth(*real, text);
    }
    return 0;
}
