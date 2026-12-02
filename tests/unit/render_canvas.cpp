#include <gtest/gtest.h>

#include "render/canvas.h"
#include "render/shader_interface.h"

using namespace hr::render;

TEST(RenderCanvas, PillarboxWideWindow)
{
    const Rect r = fitCanvas({800, 600}, 1920, 1080);
    EXPECT_EQ(r.w, 1440);
    EXPECT_EQ(r.h, 1080);
    EXPECT_EQ(r.x, 240);
    EXPECT_EQ(r.y, 0);
}

TEST(RenderCanvas, LetterboxTallWindow)
{
    const Rect r = fitCanvas({800, 600}, 800, 1000);
    EXPECT_EQ(r.w, 800);
    EXPECT_EQ(r.h, 600);
    EXPECT_EQ(r.x, 0);
    EXPECT_EQ(r.y, 200);
}

TEST(RenderCanvas, ExactAndOddSizes)
{
    const Rect e = fitCanvas({800, 600}, 800, 600);
    EXPECT_EQ(e.x, 0);
    EXPECT_EQ(e.y, 0);
    EXPECT_EQ(e.w, 800);
    EXPECT_EQ(e.h, 600);
    const Rect o = fitCanvas({800, 600}, 1025, 577); // scale 577/600: 769.33 -> 769
    EXPECT_EQ(o.w, 769);
    EXPECT_EQ(o.h, 577);
    EXPECT_EQ(o.x, 128);
    const Rect z = fitCanvas({800, 600}, 0, 0);
    EXPECT_EQ(z.w, 0);
}

TEST(RenderCanvas, SpriteQuadMapsCanvasToWindow)
{
    std::vector<SpriteVertex> v;
    Sprite s;
    s.pos = {400, 300};
    s.size = {400, 300};
    s.uvMin = {0.25f, 0.5f};
    s.uvMax = {0.75f, 1.0f};
    s.color = {1, 0, 0, 0.5f};
    appendSpriteQuad(v, s, {800, 600}, fitCanvas({800, 600}, 1920, 1080));
    ASSERT_EQ(v.size(), 6u);
    EXPECT_FLOAT_EQ(v[0].x, 240 + 720);  // top-left
    EXPECT_FLOAT_EQ(v[0].y, 540);
    EXPECT_FLOAT_EQ(v[5].x, 240 + 1440); // bottom-right
    EXPECT_FLOAT_EQ(v[5].y, 1080);
    EXPECT_FLOAT_EQ(v[0].u, 0.25f);
    EXPECT_FLOAT_EQ(v[5].v, 1.0f);
    EXPECT_EQ(v[0].color, 0x800000FFu);
}

TEST(RenderCanvas, MipChainBoxFilter)
{
    // 3x2 image: odd width clamps the last column.
    std::vector<std::uint8_t> px = {0, 0, 0, 255, 100, 0, 0, 255, 200, 0, 0, 255,
                                    0, 0, 0, 255, 100, 0, 0, 255, 201, 0, 0, 255};
    const auto mips = buildMipChain(3, 2, px);
    ASSERT_EQ(mips.size(), 1u); // 3x2 -> 1x1
    EXPECT_EQ(mips[0][0], 50);  // (0+100+0+100+2)/4
    EXPECT_EQ(mips[0][3], 255);
    const auto chain = buildMipChain(8, 4, std::vector<std::uint8_t>(8 * 4 * 4, 7));
    ASSERT_EQ(chain.size(), 3u); // 4x2, 2x1, 1x1
    EXPECT_EQ(chain[2].size(), 4u);
    EXPECT_EQ(chain[2][0], 7);
}

TEST(RenderCanvas, DrawOrderSortsTransparentBackToFront)
{
    std::vector<DrawItem> items(5);
    items[0].material.blend = BlendMode::AlphaBlend;
    items[0].sortDepth = 2;
    items[1].material.blend = BlendMode::Opaque;
    items[2].material.blend = BlendMode::Additive;
    items[2].sortDepth = 9;
    items[3].material.blend = BlendMode::Modulate;
    items[4].material.blend = BlendMode::AlphaTest;
    EXPECT_EQ(drawOrder(items), (std::vector<std::uint32_t>{1, 4, 3, 2, 0}));
}
