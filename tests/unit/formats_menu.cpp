// REF/HIT menu maps and cpFont2D layout: synthetic cases plus a sweep over the original data.
#include <gtest/gtest.h>

#include "core/vfs.h"
#include "core_test_util.h"
#include "formats/font.h"
#include "formats/menumap.h"

namespace mm = hr::formats::menumap;
namespace ft = hr::formats::font;

namespace {

hr::core::Image blank(std::uint32_t w, std::uint32_t h)
{
    return {w, h, std::vector<std::uint8_t>(std::size_t(w) * h * 4, 0)};
}

void fill(hr::core::Image& img, int x0, int y0, int x1, int y1, std::uint8_t r, std::uint8_t g, std::uint8_t b)
{
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            auto* p = &img.rgba[(std::size_t(y) * img.width + x) * 4];
            p[0] = r, p[1] = g, p[2] = b, p[3] = 255;
        }
}

ft::Glyph glyph(int w, int h) { return {{}, w, h}; }

} // namespace

TEST(FormatsMenu, ScanFindsRectsRowMajorWithValue)
{
    auto img = blank(40, 30);
    fill(img, 20, 2, 29, 5, 0xfc, 0xfc, 0xfc);
    fill(img, 3, 10, 12, 20, 0x10, 0x20, 0x30);
    fill(img, 30, 25, 30, 25, 0xff, 0xff, 0xff); // 1x1: not a corner (needs right+below neighbours)
    const auto rects = mm::scanColourMap(img);
    ASSERT_EQ(rects.size(), 2u);
    EXPECT_EQ(rects[0], (mm::Rect{20, 2, 29, 5, 0xfcfcfc00u}));
    EXPECT_EQ(rects[1], (mm::Rect{3, 10, 12, 20, 0x10203000u}));
    EXPECT_EQ(mm::pickKey(rects[0].value), 0xfc000000u);
    EXPECT_EQ(mm::pickKey(0x10203000u), 0x20000000u);
}

TEST(FormatsMenu, ParseSerializeHitTest)
{
    const std::vector<mm::Rect> rects{{10, 10, 20, 20, 0xffffff00u}, {15, 15, 30, 30, 0xf8f8f800u}};
    std::string err;
    auto back = mm::parse(mm::serialize(rects), err);
    ASSERT_TRUE(back) << err;
    EXPECT_EQ(*back, rects);
    EXPECT_EQ(mm::hitTest(rects, 20, 20), 0xffffff00u); // inclusive bounds, first match wins
    EXPECT_EQ(mm::hitTest(rects, 21, 20), 0xf8f8f800u);
    EXPECT_EQ(mm::hitTest(rects, 31, 31), 0u);
    std::vector<std::uint8_t> bad(19);
    EXPECT_FALSE(mm::parse(bad, err));
    EXPECT_EQ(mm::companionPath("menu\\main\\main_hit.tga", mm::Kind::Hit), "menu\\main\\main_hit.HIT");
}

TEST(FormatsMenu, FontLayoutQuirks)
{
    ft::Font2D f;
    f.glyphs['t'] = glyph(8, 17);
    f.glyphs['A'] = glyph(13, 17);
    f.glyphs['g'] = glyph(11, 17);
    const auto placed = ft::layoutText(f, "A t\tg\n<A", 100, 50);
    ASSERT_EQ(placed.size(), 4u);
    EXPECT_EQ(placed[0].x, 100);
    EXPECT_EQ(placed[1].x, 100 + 13 + 8);              // space = width('t')
    EXPECT_EQ(placed[2].x, 121 + 8 + 80);              // tab = 10 * width('t')
    EXPECT_EQ(placed[2].y, 50 + int(17 * 0.15));       // descender drop
    EXPECT_EQ(placed[3].x, 209 + 11);                  // '\n' and unloaded '<' do not advance
    EXPECT_EQ(ft::textWidth(f, "A t"), 13 + 13 + 8);   // width() counts a space as 'A'
    EXPECT_FALSE(ft::isLoadedCode('\\'));
    EXPECT_TRUE(ft::isLoadedCode('~'));
}

TEST(FormatsMenu, OriginalMapsMatchTheirColourMaps)
{
    const auto dir = hr::test::gameDir();
    if (!dir) GTEST_SKIP() << "original game data not found";
    std::string err;
    hr::core::Vfs vfs;
    auto rod = hr::core::openRodArchive(*dir / "resource.rod", err);
    ASSERT_TRUE(rod) << err;
    vfs.mount(std::move(rod));
    int maps = 0, checked = 0;
    for (const auto& fi : vfs.list("menu")) {
        const bool isRef = fi.path.ends_with(".ref"), isHit = fi.path.ends_with(".hit");
        if (!isRef && !isHit) continue;
        ++maps;
        auto bytes = vfs.read(fi.path);
        ASSERT_TRUE(bytes) << fi.path;
        auto rects = mm::parse(*bytes, err);
        ASSERT_TRUE(rects) << fi.path << ": " << err;
        EXPECT_FALSE(rects->empty()) << fi.path;
        const auto tga = vfs.read(fi.path.substr(0, fi.path.size() - 4) + ".tga");
        if (!tga) continue; // stale CONTROL_* and SPLASH_* have no colour map
        auto img = hr::core::decodeImage(*tga, "x.tga", err);
        ASSERT_TRUE(img) << err;
        const auto scanned = mm::scanColourMap(*img);
        ASSERT_EQ(scanned.size(), rects->size()) << fi.path;
        for (std::size_t i = 0; i < scanned.size(); ++i) {
            mm::Rect expect = (*rects)[i];
            if (isRef) expect.value = scanned[i].value; // REF value is junk in the original files
            EXPECT_EQ(scanned[i], expect) << fi.path << " #" << i;
        }
        ++checked;
    }
    EXPECT_EQ(maps, 60);
    EXPECT_EQ(checked, 56);
}

TEST(FormatsMenu, OriginalMenuFontLoads)
{
    const auto dir = hr::test::gameDir();
    if (!dir) GTEST_SKIP() << "original game data not found";
    std::string err;
    hr::core::Vfs vfs;
    auto rod = hr::core::openRodArchive(*dir / "resource.rod", err);
    ASSERT_TRUE(rod) << err;
    vfs.mount(std::move(rod));
    auto font = ft::loadFont2D(vfs, ft::kMenuFontDir, ft::kMenuScaleLarge, err);
    ASSERT_TRUE(font) << err;
    int n = 0;
    for (unsigned c = 0; c < 256; ++c) n += font->glyphs[c].has_value();
    EXPECT_EQ(n, 90);
    EXPECT_EQ(font->glyph('A')->image.width, 25u);
    EXPECT_EQ(font->glyph('A')->width, 13);  // trunc(25 * 0.53)
    EXPECT_EQ(font->glyph('A')->height, 16); // trunc(32 * 0.53)
}
