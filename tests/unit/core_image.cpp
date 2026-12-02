#include <gtest/gtest.h>

#include <cstring>

#include <stb_image.h>

#include "core/image.h"
#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"

using namespace hr::core;

namespace {

// 2x2 image, logical (top-left first) colours: red, green / blue, white.
constexpr std::uint8_t kRGBA[4][4] = {{255, 0, 0, 255}, {0, 255, 0, 128}, {0, 0, 255, 0}, {255, 255, 255, 255}};

std::vector<std::uint8_t> header(std::uint8_t type, std::uint8_t bpp, std::uint8_t desc, std::uint8_t idLen = 0)
{
    std::vector<std::uint8_t> h(18, 0);
    h[0] = idLen;
    h[2] = type;
    h[12] = 2;
    h[14] = 2;
    h[16] = bpp;
    h[17] = desc;
    h.resize(18 + idLen, 'i');
    return h;
}

void putPixel(std::vector<std::uint8_t>& v, const std::uint8_t* c, unsigned bpp)
{
    if (bpp == 16) {
        const unsigned p = ((c[0] >> 3) << 10) | ((c[1] >> 3) << 5) | (c[2] >> 3) | (c[3] >= 128 ? 0x8000 : 0);
        v.push_back(p & 0xFF);
        v.push_back(p >> 8);
        return;
    }
    v.push_back(c[2]);
    v.push_back(c[1]);
    v.push_back(c[0]);
    if (bpp == 32) v.push_back(c[3]);
}

// Logical pixel index for file pixel i given the origin flags.
int logicalIndex(int i, bool topDown, bool rightToLeft)
{
    int fy = i / 2, fx = i % 2;
    int y = topDown ? fy : 1 - fy;
    int x = rightToLeft ? 1 - fx : fx;
    return y * 2 + x;
}

void expectPixels(const Image& img, unsigned bpp)
{
    ASSERT_EQ(img.width, 2u);
    ASSERT_EQ(img.height, 2u);
    for (int i = 0; i < 4; ++i) {
        for (int c = 0; c < 3; ++c) EXPECT_EQ(img.rgba[i * 4 + c], kRGBA[i][c]) << "pixel " << i << " ch " << c;
        const std::uint8_t a = bpp == 32 ? kRGBA[i][3] : bpp == 16 ? (kRGBA[i][3] >= 128 ? 255 : 0) : 255;
        EXPECT_EQ(img.rgba[i * 4 + 3], a) << "pixel " << i;
    }
}

} // namespace

TEST(CoreImage, TgaUncompressedOrigins)
{
    for (unsigned bpp : {24u, 32u, 16u}) {
        for (bool topDown : {false, true}) {
            for (bool rtl : {false, true}) {
                const std::uint8_t alphaBits = bpp == 32 ? 8 : bpp == 16 ? 1 : 0;
                auto d = header(2, static_cast<std::uint8_t>(bpp),
                                static_cast<std::uint8_t>(alphaBits | (topDown ? 0x20 : 0) | (rtl ? 0x10 : 0)), 3);
                for (int i = 0; i < 4; ++i) putPixel(d, kRGBA[logicalIndex(i, topDown, rtl)], bpp);
                std::string err;
                auto img = decodeTga(d, err);
                ASSERT_TRUE(img) << err;
                SCOPED_TRACE(testing::Message() << "bpp " << bpp << " topDown " << topDown << " rtl " << rtl);
                expectPixels(*img, bpp);
            }
        }
    }
}

TEST(CoreImage, TgaRle)
{
    // Bottom-up 32-bit RLE: bottom row = blue, white (raw packet); top row = red, red (run packet).
    auto d = header(10, 32, 8);
    d.push_back(0x01); // raw, 2 pixels
    putPixel(d, kRGBA[2], 32);
    putPixel(d, kRGBA[3], 32);
    d.push_back(0x81); // run, 2 pixels
    putPixel(d, kRGBA[0], 32);
    std::string err;
    auto img = decodeTga(d, err);
    ASSERT_TRUE(img) << err;
    EXPECT_EQ(img->rgba[4], 255); // top-right is red (run)
    EXPECT_EQ(img->rgba[8 + 2], 255); // bottom-left blue
    EXPECT_EQ(img->rgba[12 + 1], 255); // bottom-right white

    d.resize(d.size() - 2); // truncated run packet
    EXPECT_FALSE(decodeTga(d, err));
}

TEST(CoreImage, TgaGreyAndColourMapped)
{
    auto g = header(3, 8, 0x20);
    for (std::uint8_t v : {0, 64, 128, 255}) g.push_back(v);
    std::string err;
    auto img = decodeTga(g, err);
    ASSERT_TRUE(img) << err;
    EXPECT_EQ(img->rgba[4 * 1], 64);
    EXPECT_EQ(img->rgba[4 * 3 + 3], 255);

    auto m = header(1, 8, 0x20);
    m[1] = 1;  // colour map present
    m[5] = 2;  // 2 entries
    m[7] = 24; // 24-bit entries
    putPixel(m, kRGBA[0], 24);
    putPixel(m, kRGBA[2], 24);
    for (std::uint8_t idx : {0, 1, 1, 0}) m.push_back(idx);
    img = decodeTga(m, err);
    ASSERT_TRUE(img) << err;
    EXPECT_EQ(img->rgba[0], 255);
    EXPECT_EQ(img->rgba[4 + 2], 255);
}

TEST(CoreImage, RejectsGarbage)
{
    std::string err;
    EXPECT_FALSE(decodeTga(std::vector<std::uint8_t>(10, 0), err));
    EXPECT_FALSE(decodeImage(std::vector<std::uint8_t>(100, 0x55), "x.jpg", err));
    auto d = header(2, 24, 0);
    EXPECT_FALSE(decodeTga(d, err)); // no pixel data
}

TEST(CoreImage, RealMenuArtMatchesReferenceDecoder)
{
    auto game = hr::test::gameDir();
    if (!game) GTEST_SKIP() << "original game data not found";
    std::string err;
    auto rod = openRodArchive(*findChildNoCase(*game, "resource.rod"), err);
    ASSERT_TRUE(rod) << err;
    auto bg = rod->read("menu/main/main_background.jpg");
    ASSERT_TRUE(bg);
    auto jpg = decodeImage(*bg, "MAIN_BACKGROUND.JPG", err);
    ASSERT_TRUE(jpg) << err;
    EXPECT_EQ(jpg->width, 800u);
    EXPECT_EQ(jpg->height, 600u);

    // Cross-check our TGA reader (orientation, RLE, alpha) against stb_image on every shipped TGA.
    int checked = 0;
    for (const auto& f : rod->list()) {
        if (!f.path.ends_with(".tga") || f.path.find(".xvpics") != std::string::npos) continue;
        auto data = rod->read(f.path);
        ASSERT_TRUE(data);
        auto ours = decodeTga(*data, err);
        ASSERT_TRUE(ours) << f.path << ": " << err;
        int w = 0, h = 0, n = 0;
        stbi_uc* ref = stbi_load_from_memory(data->data(), static_cast<int>(data->size()), &w, &h, &n, 4);
        ASSERT_TRUE(ref) << f.path;
        ASSERT_EQ(static_cast<int>(ours->width), w);
        ASSERT_EQ(static_cast<int>(ours->height), h);
        EXPECT_EQ(0, std::memcmp(ours->rgba.data(), ref, ours->rgba.size())) << f.path;
        stbi_image_free(ref);
        ++checked;
    }
    EXPECT_GT(checked, 250);
}

TEST(CoreImage, PngRoundTrip)
{
    const auto dir = hr::test::tempDir("png");
    Image img{2, 2, {}};
    for (const auto& px : kRGBA) img.rgba.insert(img.rgba.end(), px, px + 4);
    std::string err;
    ASSERT_TRUE(writePng(dir / "a.png", img, err)) << err;
    auto back = loadImageFile(dir / "a.png", err);
    ASSERT_TRUE(back) << err;
    EXPECT_EQ(back->rgba, img.rgba);
}
