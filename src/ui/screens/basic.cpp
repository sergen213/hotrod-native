// Options 0x01, Credits 0x07, High scores 0x1f, Splash 0x20 and the front-end registration.
#include <format>

#include "save/hiscores.h"
#include "ui/registry.h"
#include "ui/screens/screens.h"

namespace hr::ui {

namespace {

// 0x01 (screens/options.md)
class OptionsScreen final : public Screen {
public:
    explicit OptionsScreen(MenuSystem& m)
        : Screen(m, screen_id::Options, "menu\\options\\options_background.jpg", "menu\\options\\options_hit.tga",
                 "menu\\options\\options_ref.tga")
    {
    }
    void enter() override // 00446120
    {
        load();
        addRollover("menu\\options\\options_sound_roll.jpg", 0, 0xff000000);
        addRollover("menu\\options\\options_video_roll.jpg", 1, 0xf8000000);
        addRollover("menu\\options\\options_controller_roll.jpg", 2, 0xf0000000);
        addRollover("menu\\options\\options_credits_roll.jpg", 3, 0xe8000000);
        addRollover("menu\\options\\options_back_roll.jpg", 4, 0xe0000000);
    }
    void click(std::uint32_t key) override // 00446050
    {
        const int i = elementByKey(key);
        if (i < 0) return;
        switch (elements()[static_cast<std::size_t>(i)].rid) {
        case 0: menu_.switchTo(screen_id::Sound); break;
        case 1: menu_.switchTo(screen_id::Display); break;
        case 2: menu_.switchTo(screen_id::Controls); break;
        case 3: menu_.switchTo(screen_id::Credits); break;
        case 4: back(); break;
        default: break;
        }
    }
    void update() override // 0043f6a0
    {
        if (menu_.keyboard().consume(dik::Escape)) back();
    }

private:
    void back()
    {
        menu_.saveOptions(); // port: persist option changes when leaving the options menus (original: race/exit)
        menu_.switchTo(screen_id::Main);
    }
};

// 0x07 (screens/credits.md)
class CreditsScreen final : public Screen {
public:
    explicit CreditsScreen(MenuSystem& m)
        : Screen(m, screen_id::Credits, "menu\\credits\\credits_background.jpg", "menu\\credits\\credits_hit.tga",
                 "menu\\credits\\credits_ref.tga")
    {
    }
    void enter() override // 004387e0
    {
        load();
        addRollover("menu\\credits\\credits_back_roll.jpg", 0, 0xff000000);
    }
    void click(std::uint32_t key) override // 00438770
    {
        if (genericClick(key)) return;
        const int i = elementByKey(key);
        if (i >= 0 && elements()[static_cast<std::size_t>(i)].rid == 0) menu_.switchTo(screen_id::Options);
    }
    void update() override // 00438810
    {
        if (menu_.keyboard().consume(dik::Escape)) menu_.switchTo(screen_id::Options);
    }
};

// 0x1f (screens/hiscores.md)
class HiScoresScreen final : public Screen {
public:
    explicit HiScoresScreen(MenuSystem& m)
        : Screen(m, screen_id::HiScores, "menu\\hiscores\\best_times_background.jpg",
                 "menu\\hiscores\\best_times_hit.tga", "menu\\hiscores\\best_times_ref.tga")
    {
    }
    void enter() override // 0043f6c0
    {
        load();
        addRollover("menu\\hiscores\\best_times_back_roll.jpg", 0x14, 0xff000000);
    }
    void click(std::uint32_t key) override // 0043f640
    {
        const int i = elementByKey(key);
        if (i >= 0 && elements()[static_cast<std::size_t>(i)].rid == 0x14) menu_.switchTo(screen_id::Main);
    }
    void update() override
    {
        if (menu_.keyboard().consume(dik::Escape)) menu_.switchTo(screen_id::Main);
    }
    void frame(std::uint32_t) override // 0043f350
    {
        const auto* hs = menu_.services().hiscores;
        if (!hs) return;
        for (std::size_t i = 0; i < hs->entries.size() && i < 10; ++i) {
            const auto& e = hs->entries[i];
            const auto& n = ref(static_cast<int>(2 * i));
            const auto& t = ref(static_cast<int>(2 * i + 1));
            // shortcut: the original passes the name as the printf format ('%' in a name is interpreted); printed
            // literally here.
            print(0, static_cast<int>(n.x0) + 4, static_cast<int>(n.y0), e.name());
            print(0, static_cast<int>(t.x0) + 0x18, static_cast<int>(t.y0), std::format("{:4.2f}", e.time));
        }
    }
};

// 0x20 (screens/splash.md): only shown when videos\title.avi cannot be played.
class SplashScreen final : public Screen {
public:
    explicit SplashScreen(MenuSystem& m)
        : Screen(m, screen_id::Splash, "menu\\splash\\splash.jpg", "menu\\splash\\splash_hit.tga",
                 "menu\\splash\\splash_ref.tga")
    {
    }
    void enter() override // 004524e0
    {
        load();
        timer_ = 0;
    }
    void click(std::uint32_t) override {} // 00454020
    void update() override                // 004523a0
    {
        auto& kb = menu_.keyboard();
        bool go = false;
        for (int k = 0; k < 256 && !go; ++k)
            if (dikChar(k) && kb.pending(k)) go = kb.consume(k);
        if (!go)
            go = kb.consume(dik::Space) || kb.consume(dik::Backspace) || kb.consume(dik::Escape) ||
                 kb.consume(dik::Enter);
        if (!go && menu_.leftClicked()) {
            menu_.clearLeftClick();
            go = true;
        }
        if (go) menu_.switchTo(screen_id::Main);
    }
    void frame(std::uint32_t) override // 00452370
    {
        timer_ += menu_.frameDt();
        if (timer_ >= 10.0) menu_.switchTo(screen_id::Main);
    }

private:
    double timer_ = 0; // +0x388
};

} // namespace

std::unique_ptr<Screen> makeOptionsScreen(MenuSystem& m) { return std::make_unique<OptionsScreen>(m); }
std::unique_ptr<Screen> makeCreditsScreen(MenuSystem& m) { return std::make_unique<CreditsScreen>(m); }
std::unique_ptr<Screen> makeHiScoresScreen(MenuSystem& m) { return std::make_unique<HiScoresScreen>(m); }
std::unique_ptr<Screen> makeSplashScreen(MenuSystem& m) { return std::make_unique<SplashScreen>(m); }

void registerFrontEndScreens()
{
    registerScreen(screen_id::Main, makeMainScreen);
    registerScreen(screen_id::Options, makeOptionsScreen);
    registerScreen(screen_id::Controls, makeControlsScreen);
    registerScreen(screen_id::Calibration, makeCalibrationScreen);
    registerScreen(screen_id::Sound, makeSoundScreen);
    registerScreen(screen_id::Credits, makeCreditsScreen);
    registerScreen(screen_id::Profile, makeProfileScreen);
    registerScreen(screen_id::HiScores, makeHiScoresScreen);
    registerScreen(screen_id::Splash, makeSplashScreen);
}

} // namespace hr::ui
