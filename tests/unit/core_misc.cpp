// Settings, canvas fit, fixed-step loop and screenshot diff (core/platform/devtools pure logic).
#include <cstdlib>
#include <gtest/gtest.h>

#include "core/log.h"
#include "core/vfs.h"
#include "core/settings.h"
#include "devtools/selftest.h"
#include "platform/platform.h"
#include "core_test_util.h"

using namespace hr;

TEST(CoreSettings, RoundTripAndDefaults)
{
    core::Settings s;
    s.renderer.backend = "vulkan";
    s.display.mode = "borderless";
    s.display.simHz = 120;
    s.audio.music = 0.25f;
    s.modDirs = {"/a", "/b"};
    const auto dir = test::tempDir("settings");
    std::string err;
    ASSERT_TRUE(core::saveSettings(dir / "s.json", s, err)) << err;
    core::Settings back;
    ASSERT_TRUE(core::loadSettings(dir / "s.json", back, err)) << err;
    EXPECT_EQ(back.renderer.backend, "vulkan");
    EXPECT_EQ(back.display.mode, "borderless");
    EXPECT_EQ(back.display.simHz, 120);
    EXPECT_FLOAT_EQ(back.audio.music, 0.25f);
    EXPECT_EQ(back.modDirs, s.modDirs);

    ASSERT_TRUE(core::settingsFromJson(R"({"display":{"width":640}})", back, err));
    EXPECT_EQ(back.display.width, 640);
    EXPECT_EQ(back.display.height, 768); // default kept
    EXPECT_FALSE(core::settingsFromJson(R"({"display":{"width":"wide"}})", back, err));
    EXPECT_EQ(back.display.width, 1024); // reset to defaults on error
    EXPECT_TRUE(core::loadSettings(dir / "missing.json", back, err));
}

TEST(CoreLog, ParseLevel)
{
    core::log::Level l{};
    EXPECT_TRUE(core::log::parseLevel("debug", l));
    EXPECT_EQ(l, core::log::Level::Debug);
    EXPECT_FALSE(core::log::parseLevel("loud", l));
}

TEST(CorePlatform, FixedStepAccumulator)
{
    platform::FixedStepLoop loop(50.0); // 20 ms
    EXPECT_EQ(loop.accumulate(0.010), 0);
    EXPECT_NEAR(loop.alpha(), 0.5, 1e-9);
    EXPECT_EQ(loop.accumulate(0.035), 2);
    EXPECT_NEAR(loop.alpha(), 0.25, 1e-9);
    loop.setMaxStepsPerFrame(3);
    EXPECT_EQ(loop.accumulate(10.0), 3); // backlog dropped
    EXPECT_LT(loop.alpha(), 1.0);

    int updates = 0, renders = 0;
    platform::FixedStepLoop run(1000.0);
    run.setFpsLimit(500.0);
    run.run({.pump = [&] { return renders < 5; }, .update = [&](double) { ++updates; }, .render = [&](double) { ++renders; }});
    EXPECT_EQ(run.frames(), 5u);
    EXPECT_GE(updates, 4); // ~2 ms per frame at 1 kHz sim
}

TEST(CorePlatform, FrameLimiterRate)
{
    // Work outside the render callback (event pump) must not lower the limited rate.
    platform::FixedStepLoop loop(60.0);
    loop.setFpsLimit(500.0);
    int frames = 0;
    loop.run({.pump = [&] {
                  platform::sleepNs(500'000);
                  return frames < 200;
              },
              .update = {},
              .render = [&](double) { ++frames; }});
    // Old limiter (event time not counted) reached ~400 fps. Shared CI runners oversleep 0.5 ms waits too much
    // for any wall-clock bound, so the check only runs on real machines.
    if (std::getenv("CI"))
        GTEST_SKIP() << "wall-clock rate check unreliable on CI runners";
    EXPECT_GT(loop.measuredFps(), 470.0);
    EXPECT_LT(loop.measuredFps(), 515.0);
}

TEST(DevtoolsSelftest, CompareRgba)
{
    std::vector<std::uint8_t> a(4 * 4, 100), b = a;
    auto d = devtools::compareRgba(a, 2, 2, b, 2, 2);
    EXPECT_TRUE(d.sameSize);
    EXPECT_EQ(d.rmse, 0.0);
    b[0] = 110; // one channel off by 10 out of 12 channels
    d = devtools::compareRgba(a, 2, 2, b, 2, 2);
    EXPECT_NEAR(d.rmse, std::sqrt(100.0 / 12.0), 1e-9);
    EXPECT_EQ(d.maxAbs, 10.0);
    b[3] = 0; // alpha ignored
    EXPECT_NEAR(devtools::compareRgba(a, 2, 2, b, 2, 2).rmse, d.rmse, 1e-12);
    EXPECT_FALSE(devtools::compareRgba(a, 2, 2, b, 1, 4).sameSize);
}

TEST(DevtoolsSelftest, RunnerWithoutRenderer)
{
    const auto dir = test::tempDir("selftest");
    test::writeFile(dir / "game/resource.rod", test::makeZip({{"cfg/Cars.ini", "CLASS_A\t15000\t\t17.0\r\n"}}));
    core::Vfs vfs;
    std::string err;
    vfs.mount(core::openRodArchive(dir / "game/resource.rod", err));
    devtools::registerBuiltinOps();
    test::writeFile(dir / "ok.json", R"({"name":"t","renderer":"none","steps":[
        {"op":"vfs_read","path":"CFG\\cars.ini","size":21},
        {"op":"vfs_list_count","prefix":"cfg","expect":1},
        {"op":"ini_get","path":"cfg/cars.ini","key":"CLASS_A","index":2,"expect_float":17.0}]})");
    test::writeFile(dir / "bad.json", R"({"renderer":"none","steps":[{"op":"ini_get","path":"cfg/cars.ini","key":"CLASS_B"}]})");
    test::writeFile(dir / "unknown.json", R"({"steps":[{"op":"no_such_op"}]})");
    devtools::Context ctx;
    ctx.vfs = &vfs;
    EXPECT_EQ(devtools::runSelfTest(dir / "ok.json", dir / "report.json", ctx, {}), 0);
    EXPECT_TRUE(std::filesystem::exists(dir / "report.json"));
    EXPECT_EQ(devtools::runSelfTest(dir / "bad.json", std::nullopt, ctx, {}), 1);
    EXPECT_EQ(devtools::runSelfTest(dir / "unknown.json", std::nullopt, ctx, {}), 2);
    EXPECT_EQ(devtools::runSelfTest(dir / "ok.json", std::nullopt, devtools::Context{}, {}), 77); // no game data
    // A renderer scenario without a backend factory fails cleanly.
    test::writeFile(dir / "gl.json", R"({"renderer":"opengl","steps":[{"op":"render_frames","n":1}]})");
    EXPECT_EQ(devtools::runSelfTest(dir / "gl.json", std::nullopt, ctx, {}), 1);
}
