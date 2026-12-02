// Vulkan backend integration tests. Need a display (hidden window) and a Vulkan 1.3 device; skipped otherwise.
#include <gtest/gtest.h>

#include <cstring>

#include <SDL3/SDL.h>

#include "render/canvas.h"
#include "render/test_scene.h"
#include "render_vk/vk_renderer.h"

namespace {

using namespace hr::render;

class VkRendererTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
            GTEST_SKIP() << "no video: " << SDL_GetError();
        window_ = SDL_CreateWindow("vk-test", 800, 600, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
        if (!window_)
            GTEST_SKIP() << "no Vulkan window: " << SDL_GetError();
        InitOptions o;
        o.validation = true;
        std::string err;
        r_ = vk::createRenderer(window_, o, err);
        if (!r_)
            GTEST_SKIP() << "no Vulkan 1.3 device: " << err;
        startMessages_ = vk::validationMessageCount();
    }
    void TearDown() override
    {
        r_.reset();
        if (window_)
            SDL_DestroyWindow(window_);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    TextureHandle solid(std::uint8_t r, std::uint8_t g, std::uint8_t b)
    {
        const std::uint8_t px[16] = {r, g, b, 255, r, g, b, 255, r, g, b, 255, r, g, b, 255};
        TextureDesc d;
        d.width = d.height = 2;
        d.pixels = px;
        return r_->createTexture(d);
    }

    std::vector<std::uint8_t> frameWithSprite(TextureHandle t, glm::vec2 pos, glm::vec2 size)
    {
        EXPECT_TRUE(r_->beginFrame({0, 0, 1, 1}));
        r_->setCanvas({800, 600}, fitCanvas({800, 600}, 800, 600));
        Sprite s;
        s.texture = t;
        s.pos = pos;
        s.size = size;
        r_->sprite(s);
        r_->endFrame();
        std::vector<std::uint8_t> px;
        int w = 0, h = 0;
        EXPECT_TRUE(r_->readback(px, w, h));
        EXPECT_EQ(w, 800);
        EXPECT_EQ(h, 600);
        return px;
    }

    static const std::uint8_t* at(const std::vector<std::uint8_t>& px, int x, int y) { return &px[(y * 800 + x) * 4]; }

    SDL_Window* window_ = nullptr;
    std::unique_ptr<IRenderer> r_;
    std::uint32_t startMessages_ = 0;
};

TEST_F(VkRendererTest, TestSceneRendersWithoutValidationMessages)
{
    TestScene scene;
    std::string err;
    ASSERT_TRUE(scene.create(*r_, err)) << err;
    for (int i = 0; i < 3; ++i)
        ASSERT_TRUE(scene.renderFrame(800, 600, i / 30.0f));
    std::vector<std::uint8_t> px;
    int w = 0, h = 0;
    ASSERT_TRUE(r_->readback(px, w, h));
    ASSERT_EQ(px.size(), std::size_t(w) * h * 4);
    std::size_t distinct = 0;
    for (std::size_t i = 4; i < px.size(); i += 4) {
        EXPECT_EQ(px[i + 3], 255);
        distinct += std::memcmp(&px[i], &px[i - 4], 3) != 0;
    }
    EXPECT_GT(distinct, 1000u); // not a blank clear
    EXPECT_GT(r_->stats().drawCalls, 0u);
    scene.destroy();
    EXPECT_EQ(vk::validationMessageCount(), startMessages_);
}

TEST_F(VkRendererTest, SpriteCanvasIsTopLeftOriginAndTopRowFirst)
{
    const TextureHandle red = solid(255, 0, 0);
    const auto px = frameWithSprite(red, {0, 0}, {400, 300});
    EXPECT_EQ(at(px, 100, 100)[0], 255);
    EXPECT_EQ(at(px, 100, 100)[2], 0);
    EXPECT_EQ(at(px, 600, 500)[0], 0); // outside the sprite: clear colour (blue)
    EXPECT_EQ(at(px, 600, 500)[2], 255);
    EXPECT_EQ(vk::validationMessageCount(), startMessages_);
}

TEST_F(VkRendererTest, RecycledTextureHandleShowsNewTexture)
{
    const TextureHandle red = solid(255, 0, 0);
    frameWithSprite(red, {0, 0}, {800, 600});
    r_->destroyTexture(red);
    const TextureHandle green = solid(0, 255, 0);
    ASSERT_EQ(green, red); // handle slot reused
    auto px = frameWithSprite(green, {0, 0}, {800, 600});
    EXPECT_EQ(at(px, 400, 300)[0], 0);
    EXPECT_EQ(at(px, 400, 300)[1], 255);

    const std::uint8_t white[16] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
    r_->updateTexture(green, white);
    px = frameWithSprite(green, {0, 0}, {800, 600});
    EXPECT_EQ(at(px, 400, 300)[0], 255);
    EXPECT_EQ(vk::validationMessageCount(), startMessages_);
}

} // namespace
