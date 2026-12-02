// OpenGL backend integration tests. Need a display (hidden window) and GL 4.5 core; skipped otherwise.
#include <gtest/gtest.h>

#include <algorithm>

#include <SDL3/SDL.h>

#include "render/canvas.h"
#include "render/test_scene.h"
#include "render_gl/gl_renderer.h"

namespace {

using namespace hr::render;

class GlRendererTest : public ::testing::Test {
protected:
    static constexpr int kW = 1024, kH = 576;

    void SetUp() override
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
            GTEST_SKIP() << "no video: " << SDL_GetError();
        InitOptions o;
        o.vsync = false;
        o.validation = true;
        gl::prepareWindowHints(o);
        window_ = SDL_CreateWindow("gl-test", kW, kH, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        if (!window_)
            GTEST_SKIP() << "no GL window: " << SDL_GetError();
        std::string err;
        r_ = gl::createRenderer(window_, o, err);
        if (!r_)
            GTEST_SKIP() << "no GL 4.5: " << err;
    }
    void TearDown() override
    {
        r_.reset();
        if (window_)
            SDL_DestroyWindow(window_);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    std::vector<std::uint8_t> frame()
    {
        std::vector<std::uint8_t> px;
        int w = 0, h = 0;
        EXPECT_TRUE(r_->readback(px, w, h));
        EXPECT_EQ(w, kW);
        EXPECT_EQ(h, kH);
        return px;
    }
    static glm::ivec3 at(const std::vector<std::uint8_t>& px, int x, int y)
    {
        const std::size_t i = (std::size_t(y) * kW + x) * 4;
        return {px[i], px[i + 1], px[i + 2]};
    }

    SDL_Window* window_ = nullptr;
    std::unique_ptr<IRenderer> r_;
};

TEST_F(GlRendererTest, CanvasIsPillarboxedAndBlended)
{
    ASSERT_TRUE(r_->beginFrame({0, 0, 1, 1}));
    r_->setCanvas({800, 600}, fitCanvas({800, 600}, kW, kH)); // 768x576 at x = 128
    Sprite s;
    s.size = {800, 600};
    s.color = {1, 0, 0, 1};
    s.blend = BlendMode::Opaque;
    r_->sprite(s);
    s.pos = {400, 0};
    s.size = {400, 300};
    s.color = {0, 1, 0, 0.5f};
    s.blend = BlendMode::AlphaBlend;
    r_->sprite(s);
    r_->endFrame();
    const auto px = frame();
    EXPECT_EQ(at(px, 127, 300), glm::ivec3(0, 0, 255)); // left bar keeps the clear colour
    EXPECT_EQ(at(px, 128, 300), glm::ivec3(255, 0, 0));
    EXPECT_EQ(at(px, 895, 500), glm::ivec3(255, 0, 0));
    EXPECT_EQ(at(px, 896, 300), glm::ivec3(0, 0, 255)); // right bar
    const glm::ivec3 mixed = at(px, 800, 10);           // top-right quadrant: 50% green over red
    EXPECT_NEAR(mixed.r, 128, 2);
    EXPECT_NEAR(mixed.g, 128, 2);
    EXPECT_EQ(mixed.b, 0);
}

TEST_F(GlRendererTest, ReferenceSceneRenders)
{
    TestScene scene;
    std::string err;
    ASSERT_TRUE(scene.create(*r_, err)) << err;
    ASSERT_TRUE(scene.renderFrame(kW, kH));
    const auto px = frame();
    const glm::ivec3 edge = at(px, 128, 300); // 90% white canvas frame sprite at the pillarbox edge
    EXPECT_GE(std::min({edge.r, edge.g, edge.b}), 225);
    EXPECT_LT(at(px, 127, 300).r, 225); // scene (not frame) just outside the canvas
    EXPECT_GT(r_->stats().drawCalls, 20u);
    EXPECT_GT(r_->stats().triangles, 1000u);
}

} // namespace
