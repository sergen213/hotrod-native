#include <fstream>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "core_test_util.h"
#include "input/input_system.h"
#include "launcher/launcher.h"
#include "save/profile_io.h"

namespace hr::launcher {
namespace {

namespace fs = std::filesystem;

struct LauncherModel : ::testing::Test {
    fs::path dir = test::tempDir("launcher");
    Paths paths{dir / "settings.json", dir / "saves", dir / "input.json"};
    core::Settings settings;
    ~LauncherModel() override { fs::remove_all(dir); }
    nlohmann::json file(const fs::path& p)
    {
        std::ifstream f(p);
        return nlohmann::json::parse(f);
    }
};

TEST_F(LauncherModel, PadCanToggleSkipOncePerPressAndQuit)
{
    Model m(settings, paths);
    Launcher launcher(m);
    input::InputSystem pad;
    using enum input::Action;
    EXPECT_FALSE(settings.skipLauncher);
    // Up from no selection wraps to Quit, then Launch, then the checkbox.
    for (int i = 0; i < 3; ++i) {
        pad.inject(MenuUp, 1, 1);
        launcher.navigate(pad.tick());
        launcher.navigate(pad.tick());
    }
    ASSERT_EQ(launcher.selected(), Field::SkipLauncher);
    pad.inject(MenuAccept, 1, 3);
    launcher.navigate(pad.tick());
    launcher.navigate(pad.tick());
    EXPECT_TRUE(settings.skipLauncher);
    core::Settings reloaded;
    std::string err;
    ASSERT_TRUE(core::loadSettings(paths.settings, reloaded, err)) << err;
    EXPECT_TRUE(reloaded.skipLauncher);
    pad.inject(MenuBack, 1, 1);
    launcher.navigate(pad.tick());
    EXPECT_EQ(launcher.result(), Result::Quit);
}

TEST_F(LauncherModel, ChangesArePersistedAndReloaded)
{
    Model m(settings, paths);
    ASSERT_TRUE(m.set(Field::Renderer, "Vulkan")); // labels work as well as ids
    ASSERT_TRUE(m.set(Field::Resolution, "1280x720"));
    ASSERT_TRUE(m.set(Field::TextureDetail, "high"));
    ASSERT_TRUE(m.set(Field::Controller, "gamepad"));
    ASSERT_TRUE(m.set(Field::MusicVolume, "30"));
    EXPECT_EQ(file(paths.settings)["renderer"]["backend"], "vulkan");
    EXPECT_EQ(file(paths.settings)["display"]["width"], 1280);
    EXPECT_EQ(file(paths.inputConfig)["controller"], 2);

    core::Settings reloaded;
    std::string err;
    ASSERT_TRUE(core::loadSettings(paths.settings, reloaded, err)) << err;
    Model again(reloaded, paths);
    for (Field f : {Field::Renderer, Field::Resolution, Field::TextureDetail, Field::Controller, Field::MusicVolume})
        EXPECT_EQ(again.value(f), m.value(f)) << fieldId(f);
    EXPECT_EQ(again.options().get(8), 1u); // SETTINGS.CFG texture detail high
}

TEST_F(LauncherModel, CycleWrapsAndRejectsUnknownValues)
{
    Model m(settings, paths);
    EXPECT_EQ(m.value(Field::WindowMode), "windowed");
    EXPECT_TRUE(m.cycle(Field::WindowMode, -1));
    EXPECT_EQ(m.value(Field::WindowMode), "borderless");
    EXPECT_TRUE(m.cycle(Field::WindowMode, 1));
    EXPECT_EQ(m.value(Field::WindowMode), "windowed");
    EXPECT_FALSE(m.set(Field::Msaa, "3"));
    EXPECT_FALSE(m.cycle(Field::Launch, 1));
}

TEST_F(LauncherModel, InvalidGameDirIsNotStored)
{
    Model m(settings, paths);
    EXPECT_FALSE(m.setGameDir(dir));
    EXPECT_FALSE(m.gameDirOk());
    EXPECT_TRUE(settings.gameDir.empty());
}

TEST_F(LauncherModel, ImportsSavesFromAWinePrefix)
{
    const fs::path install = dir / "prefix/drive_c/Program Files (x86)/ValuSoft/Canopy Games/Hot Rod American Street Drag";
    fs::create_directories(install);
    std::ofstream(install / "PlayerProfile00.cfg") << "x";
    Model m(settings, paths);
    const std::string msg = m.importSaves(dir / "prefix");
    EXPECT_TRUE(fs::exists(paths.saveDir / "PlayerProfile00.cfg")) << msg;
}

// The launcher lists only what the game treats as a controller (no keyboard media-key pseudo joysticks).
TEST(LauncherControllers, PseudoJoysticksAreFilteredOut)
{
    const auto dev = [](const char* name, bool gamepad, int axes, int buttons) {
        input::DeviceInfo d;
        d.name = name;
        d.gamepad = gamepad;
        d.axes = axes;
        d.buttons = buttons;
        return d;
    };
    EXPECT_FALSE(input::isDrivingController(dev("Keychron C2 Pro 8K System Control", false, 1, 0)));
    EXPECT_FALSE(input::isDrivingController(dev("Consumer Control", false, 0, 32)));
    EXPECT_TRUE(input::isDrivingController(dev("Logitech G29", false, 6, 25)));
    EXPECT_TRUE(input::isDrivingController(dev("Xbox Controller", true, 6, 15)));
}

} // namespace
} // namespace hr::launcher
