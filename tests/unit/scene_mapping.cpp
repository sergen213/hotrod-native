#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"
#include "scene/level_scene.h"
#include "scene/model.h"
#include "scene/space.h"
#include "scene/view.h"

using namespace hr;
using namespace hr::scene;

TEST(SceneSpace, MirrorsZOnlyAndIsInvolution)
{
    EXPECT_EQ(toRender(glm::vec3(1, 2, 3)), glm::vec3(1, 2, -3));
    const glm::mat4 m = glm::translate(glm::rotate(glm::mat4(1), 0.7f, glm::vec3(0.3f, 1, 0.2f)), glm::vec3(1, 2, 3));
    const glm::mat4 back = toCine(toRender(m));
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(back[c][r], m[c][r], 1e-6f);
    // A converted transform maps converted points like the original maps original points.
    const glm::vec3 p(0.5f, -1, 4);
    const glm::vec3 a = toRender(glm::vec3(m * glm::vec4(p, 1)));
    const glm::vec3 b = glm::vec3(toRender(m) * glm::vec4(toRender(p), 1));
    EXPECT_NEAR(glm::distance(a, b), 0.0f, 1e-5f);
}

TEST(SceneMapping, RetailShaderWords)
{
    formats::cmx::Mesh mesh;
    auto map = [&](std::uint32_t raw) { return mapShader(formats::cmx::ShaderState{raw}, mesh); };
    const auto opaque = map(0x0100A51B); // car bodies / level geometry
    EXPECT_EQ(opaque.blend, render::BlendMode::Opaque);
    EXPECT_TRUE(opaque.depthWrite);
    EXPECT_TRUE(opaque.fog);
    const auto shadow = map(0x0000C4B3); // Car_Shadow: SRC_ALPHA / INV_SRC_ALPHA, no z-write, no fog
    EXPECT_EQ(shadow.blend, render::BlendMode::AlphaBlend);
    EXPECT_FALSE(shadow.depthWrite);
    EXPECT_FALSE(shadow.fog);
    const auto glow = map(0x0000C433); // Car_BrakeLight: SRC_ALPHA / ONE
    EXPECT_EQ(glow.blend, render::BlendMode::Additive);
    EXPECT_FALSE(glow.depthWrite);
}

TEST(SceneMapping, SurfaceKindIsCaseSensitivePrefix)
{
    EXPECT_EQ(classifyTexture("CANDYCOAT_CARA_BODY00.TGA"), SurfaceKind::CandyCoat);
    EXPECT_EQ(classifyTexture("CHROMEEFFECT_01.JPG"), SurfaceKind::Chrome);
    EXPECT_EQ(classifyTexture("CCOAT_CARA_BTTM00.JPG"), SurfaceKind::Normal);
    EXPECT_EQ(classifyTexture("candycoat_cara_body00.tga"), SurfaceKind::Normal); // strncmp in the original
}

TEST(SceneLevelLook, SpecularityAndAmbientsRows)
{
    const auto dir = test::gameDir();
    if (!dir) GTEST_SKIP() << "original game data not found";
    core::Vfs vfs;
    std::string err;
    ASSERT_TRUE(core::mountGameVfs(vfs, *dir, {}, err)) << err;
    const LevelLook show = readLevelLook(vfs, "levels/SHOWROOM.LVL");
    ASSERT_TRUE(show.found);
    EXPECT_NEAR(show.specular.r, 204 / 255.0f, 1e-3f);
    EXPECT_NEAR(show.specular.b, 1.0f, 1e-3f);
    EXPECT_EQ(show.specularPower, 400.0f);
    EXPECT_NE(show.envMap.find("Candycoat_Showroom"), std::string::npos);
    const LevelLook drag = readLevelLook(vfs, "TRACK_DRAG_01.LVL");
    ASSERT_TRUE(drag.found);
    EXPECT_NEAR(drag.ambient.r, 170 / 255.0f, 1e-3f);
}

TEST(SceneSpace, D3DTraceViewGivesCameraPose)
{
    // Race frame of the apitrace (docs/re/reference-harness.md 7.3): camera behind the car at z -95, looking +Z.
    const float v[16] = {0.9897847f, -0.03601462f, -0.1379462f, 0, -3.72529e-09f, 0.967568f, -0.2526101f, 0,
                         0.14257f,   0.2500296f,   0.9576841f,  0, 11.75751f,     22.65329f, 91.78629f,  1};
    const Camera c = Camera::fromNode(fromD3D(v, true));
    const glm::vec3 p = toCine(c.position());
    EXPECT_NEAR(p.x, 1.840f, 1e-3f);
    EXPECT_NEAR(p.y, 1.268f, 1e-3f);
    EXPECT_NEAR(p.z, -95.243f, 1e-3f);
    const glm::vec3 f = toCine(c.forward());
    EXPECT_NEAR(f.x, -0.1379f, 1e-3f); // D3D view z axis = third column of the rotation rows
    EXPECT_NEAR(f.z, 0.9577f, 1e-3f);
}
