// hr_ui: keyboard object, popup answers, option cycling and the front-end screen tables against the original
// REF/HIT maps.
#include <gtest/gtest.h>

#include <SDL3/SDL_scancode.h>

#include "core/paths.h"
#include "core/settings.h"
#include "core/vfs.h"
#include "core_test_util.h"
#include "input/input_system.h"
#include "save/profile_manager.h"
#include "save/settings_cfg.h"
#include "ui/menu.h"
#include "launcher/game_screens.h"
#include "ui/registry.h"

using namespace hr::ui;

TEST(UiKeyboard, PressIsSeenByOneConsume)
{
    Keyboard kb;
    kb.press(dik::Enter);
    EXPECT_TRUE(kb.pending(dik::Enter));
    EXPECT_TRUE(kb.consume(dik::Enter));
    EXPECT_FALSE(kb.consume(dik::Enter)); // second check in the same frame sees nothing
    kb.press(dik::Enter);                 // OS auto-repeat while held does not re-arm
    EXPECT_FALSE(kb.pending(dik::Enter));
    kb.release(dik::Enter);
    kb.press(dik::Enter);
    EXPECT_TRUE(kb.pending(dik::Enter));
}

TEST(UiKeyboard, DikMapping)
{
    EXPECT_EQ(dikFromScancode(SDL_SCANCODE_ESCAPE), 0x01);
    EXPECT_EQ(dikFromScancode(SDL_SCANCODE_W), 0x11);
    EXPECT_EQ(dikFromScancode(SDL_SCANCODE_KP_ENTER), 0x9c);
    EXPECT_EQ(scancodeFromDik(0xc8), SDL_SCANCODE_UP);
    EXPECT_EQ(dikChar(0x1e), 'A');
    EXPECT_EQ(dikChar(0x4f), '1'); // keypad digits print as the plain digit
    EXPECT_EQ(dikChar(0x01), 0);
}

TEST(UiScreens, NameLookup)
{
    EXPECT_EQ(screenFromName("profile"), 0x0a);
    EXPECT_EQ(screenFromName("0x1f"), 0x1f);
    EXPECT_EQ(screenFromName("12"), 12);
    EXPECT_FALSE(screenFromName("nope"));
}

namespace {

class TestScreen final : public Screen {
public:
    explicit TestScreen(MenuSystem& m) : Screen(m, 0x7f, {}, {}, {}) {}
    void enter() override { load(); }
    void click(std::uint32_t) override {}
    using Screen::addPopup;
    using Screen::addRollover;
    using Screen::genericClick;
    using Screen::popupInput;
};

struct UiMenu : ::testing::Test {
    hr::core::Vfs vfs;
    hr::save::GameOptions options = hr::save::GameOptions::defaults();
    std::unique_ptr<MenuSystem> menu;
    void SetUp() override
    {
        Services s;
        s.vfs = &vfs;
        s.options = &options;
        menu = std::make_unique<MenuSystem>(s);
    }
};

} // namespace

TEST_F(UiMenu, YesNoPopupAnsweredByClickOnButtons)
{
    TestScreen sc(*menu);
    bool visible = true;
    sc.addPopup("p.jpg", &visible, 1, 212, 194);
    menu->moveCursor(212 + 100, 194 + 80); // YES dx 76..144, dy 71..104
    menu->injectClick();
    auto r = sc.popupInput();
    EXPECT_EQ(r.index, 1);
    EXPECT_TRUE(r.answered);
    EXPECT_TRUE(r.yes);
    EXPECT_FALSE(visible);
    EXPECT_FALSE(menu->leftClicked()); // the click is consumed by the popup

    visible = true;
    menu->moveCursor(212 + 280, 194 + 90); // NO
    menu->injectClick();
    r = sc.popupInput();
    EXPECT_TRUE(r.answered);
    EXPECT_FALSE(r.yes);

    visible = true;
    menu->moveCursor(212 + 10, 194 + 10); // outside both buttons: click swallowed, popup stays
    menu->injectClick();
    r = sc.popupInput();
    EXPECT_EQ(r.index, 1);
    EXPECT_FALSE(r.answered);
    EXPECT_TRUE(visible);
}

TEST_F(UiMenu, GamepadSaveBeforeExitNeedsFreshAnswerAndDoesNotClickThrough)
{
    const auto dir = hr::test::gameDir();
    if (!dir) GTEST_SKIP() << "original game data not found";
    std::string err;
    ASSERT_TRUE(hr::core::mountGameVfs(vfs, *dir, {}, err)) << err;
    hr::game::GameData data;
    ASSERT_TRUE(data.load(vfs, err)) << err;
    hr::game::Rng rng;
    hr::game::Career career(data, rng);
    hr::save::ProfileManager profiles(hr::test::tempDir("profile_exit"));
    ASSERT_TRUE(profiles.create("Pad", career));
    ASSERT_TRUE(profiles.saveCurrent(career));
    hr::input::InputSystem input;
    auto& s = menu->services();
    s.input = &input;
    s.career = &career;
    s.profiles = &profiles;
    bool quit = false;
    s.quit = [&] { quit = true; };
    registerFrontEndScreens();
    menu->setTitleEnabled(false);
    const auto frame = [&] {
        input.tick();
        menu->frame(1.0 / 60.0, 800, 600);
    };
    using hr::input::Action;
    for (bool yes : {true, false}) {
        menu->switchTo(screen_id::Profile);
        const int saved = career.profile().money;
        career.profile().money += 100;
        input.inject(Action::MenuBack, 1, 2);
        frame();
        menu->currentScreen()->drawStatics(); // no renderer: draw the pending save prompt
        frame();
        ASSERT_EQ(menu->current(), screen_id::Profile);
        frame(); // release B
        menu->moveCursor(yes ? 490 : 310, 274); // deliberately over the opposite answer
        input.inject(yes ? Action::MenuAccept : Action::MenuBack, 1, 2);
        frame();
        ASSERT_EQ(menu->current(), screen_id::Main);
        frame();
        EXPECT_FALSE(quit);
        EXPECT_EQ(career.profile().money, saved + (yes ? 100 : 0));
        EXPECT_FALSE(profiles.differsFromFile(0, career.profile()));
        frame();
    }
    std::filesystem::remove_all(profiles.dir());
}

TEST_F(UiMenu, OkPopupDismissedByAnyKey)
{
    TestScreen sc(*menu);
    bool visible = true;
    sc.addPopup("p.jpg", &visible, 0, 212, 194);
    EXPECT_FALSE(sc.popupInput().answered);
    menu->keyboard().press(0x1e);
    const auto r = sc.popupInput();
    EXPECT_TRUE(r.answered && r.yes);
    EXPECT_FALSE(visible);
    EXPECT_FALSE(menu->keyboard().pending(0x1e));
}

TEST_F(UiMenu, OptionElementCyclesBothDirections)
{
    TestScreen sc(*menu);
    options.define(0x2e, 1, 2);
    options.define(3, 0, 10);
    sc.addRollover("a.jpg", 0, 0xff000000, 0x2e, 0);
    sc.addRollover("b.jpg", 1, 0xfc000000, 3, 1);
    EXPECT_TRUE(sc.genericClick(0xff000000));
    EXPECT_EQ(options.get(0x2e), 0u); // (1 + 1) % 2
    EXPECT_TRUE(sc.genericClick(0xfc000000));
    EXPECT_EQ(options.get(3), 9u); // 0 - 1 wraps to numChoices - 1
    EXPECT_FALSE(sc.genericClick(0xf8000000));
}

// Every front-end screen's elements reference existing REF rects and every rollover is reachable through the HIT
// map (catches table typos against the shipped maps).
TEST(UiFrontEnd, ElementsMatchOriginalMaps)
{
    const auto dir = hr::test::gameDir();
    if (!dir) GTEST_SKIP() << "original game data not found";
    hr::core::Vfs vfs;
    std::string err;
    ASSERT_TRUE(hr::core::mountGameVfs(vfs, *dir, {}, err)) << err;
    hr::save::GameOptions options = hr::save::GameOptions::defaults();
    hr::core::Settings settings;
    Services s;
    s.vfs = &vfs;
    s.options = &options;
    s.settings = &settings;
    MenuSystem menu(s);
    registerFrontEndScreens();
    hr::launcher::registerGameScreens();
    ASSERT_TRUE(menu.build(err)) << err;
    for (int id : {0x00, 0x01, 0x02, 0x03, 0x04, 0x07, 0x0a, 0x1f, 0x20, 0x40}) {
        menu.switchTo(id);
        const Screen* sc = menu.currentScreen();
        ASSERT_NE(sc, nullptr);
        EXPECT_FALSE(sc->refs().empty()) << screenName(id);
        for (const auto& e : sc->elements()) {
            EXPECT_LT(static_cast<std::size_t>(e.rid), sc->refs().size()) << screenName(id) << " " << e.image;
            EXPECT_TRUE(vfs.exists(e.image)) << e.image;
            if (e.pickKey == 0) continue;
            bool reachable = false;
            for (const auto& h : sc->hits()) reachable |= hr::formats::menumap::pickKey(h.value) == e.pickKey;
            EXPECT_TRUE(reachable) << screenName(id) << " " << e.image;
        }
    }
    EXPECT_TRUE(menu.missingScreens().empty());
}
