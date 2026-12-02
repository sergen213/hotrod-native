// Main menu 0x00 (screens/main.md).
#include "core/log.h"
#include "game/career.h"
#include "save/profile_manager.h"
#include "save/settings_cfg.h"
#include "ui/screens/screens.h"

namespace hr::ui {

namespace {

bool g_welcomePlayed = false; // DAT_004a0d8c: auto voice tip once per process

class MainScreen final : public Screen {
public:
    explicit MainScreen(MenuSystem& m)
        : Screen(m, screen_id::Main, "menu\\main\\main_background.jpg", "menu\\main\\main_hit.tga",
                 "menu\\main\\main_ref.tga")
    {
    }

    void enter() override // 00440940
    {
        load();
        addStatic("menu\\main\\main_multi_popup.jpg", 0);
        addStatic("menu\\generic\\voicetip.jpg", 6);
        addPopup("menu\\main\\main_noprofile_popup.jpg", &noProfile_, 0, 0xd4, 0xc2);
        addRollover("menu\\main\\main_playgame_roll.jpg", 0, 0xff000000);
        addRollover("menu\\main\\main_quickrace_roll.jpg", 1, 0xfc000000);
        addRollover("menu\\main\\main_options_roll.jpg", 2, 0xf8000000);
        addRollover("menu\\main\\main_highscores_roll.jpg", 3, 0xf4000000);
        addRollover("menu\\main\\main_multiplayer_roll.jpg", 4, 0xf0000000);
        addRollover("menu\\main\\main_exit_roll.jpg", 5, 0xec000000);
        addRollover("menu\\generic\\voicetip_roll.jpg", 6, 0xe8000000);
    }

    void hover(std::uint32_t key, int dx, int dy) override // 004406b0
    {
        drawPopup();
        if (!popupBlocking() && !mpPending_) Screen::hover(key, dx, dy);
    }

    void drawStatics() override // 00440460
    {
        drawElement(1);
        if (mpPending_) drawElementAt(0, 212, 194);
        Screen::drawStatics();
    }

    void click(std::uint32_t key) override // 004406f0
    {
        if (mpPending_ || noProfile_) return;
        const int i = elementByKey(key);
        if (i < 0) return;
        switch (elements()[static_cast<std::size_t>(i)].rid) {
        case 0:
            menu_.services().gameMode = 0;
            playGame();
            break;
        case 1: quickRace(); break;
        case 2:
            menu_.stopSound(0x13);
            menu_.switchTo(screen_id::Options);
            break;
        case 3:
            menu_.stopSound(0x13);
            menu_.switchTo(screen_id::HiScores);
            break;
        case 4: {
            auto& s = menu_.services();
            const bool hasCar = s.career && s.career->profile().currentCar() != nullptr;
            if (!s.profiles || s.profiles->count() == 0 || !hasCar) {
                noProfile_ = true;
            } else {
                mpCountdown_ = 0.3;
                mpPending_ = true;
            }
            break;
        }
        case 5: menu_.requestQuit(); break;
        case 6: menu_.playSound(0x13); break;
        default: break;
        }
    }

    void update() override // 00440880
    {
        if (mpPending_) return;
        if (popupInput().index == 1) return;
        auto& kb = menu_.keyboard();
        if (kb.consume(dik::Escape)) menu_.requestQuit();
        else if (kb.consume(dik::Enter)) playGame();
        // Q + dev flag DAT_004bd0c0 (command window) -> quick race: dev flag never set in the retail build.
    }

    void frame(std::uint32_t) override // 00440560
    {
        if (!menu_.initialising() && menu_.titleCounter() > 3 && !g_welcomePlayed) {
            g_welcomePlayed = true;
            menu_.playSound(0x13);
        }
        if (mpPending_) {
            mpCountdown_ -= menu_.frameDt();
            if (mpCountdown_ <= 0.0) {
                // Network object creation/init belongs to the multiplayer module (its 0x16 screen); the original
                // retries every frame while init fails.
                menu_.services().gameMode = 3;
                mpPending_ = false;
                menu_.stopSound(0x13);
                menu_.switchTo(screen_id::MultiHost);
            }
        }
    }

private:
    void playGame() // 00440910
    {
        menu_.stopSound(0x13);
        menu_.options().set(opt::Unknown11, 0);
        menu_.switchTo(screen_id::Profile);
    }

    void quickRace() // 00440a60
    {
        menu_.stopSound(0x13);
        auto& s = menu_.services();
        if (!s.quickRace) {
            core::log::error("ui: QUICK RACE is NOT YET AVAILABLE (no race module registered services.quickRace)");
            return;
        }
        if (s.quickRace()) menu_.requestRace();
    }

    bool noProfile_ = false; // +0x384
    bool mpPending_ = false; // +0x388
    double mpCountdown_ = 0; // +0x390
};

} // namespace

std::unique_ptr<Screen> makeMainScreen(MenuSystem& m) { return std::make_unique<MainScreen>(m); }

} // namespace hr::ui
