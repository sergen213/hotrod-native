// The renderer-independent game stack of the executable: options, saves, career data, audio, input and the menu
// system (HotRod.exe Game_Main (0x46de10) init order, docs/re/screens/startup.md §2). Windows/renderers come and go
// (renderer restart, self-test backends); attach()/detach() hand the menu painter to the current renderer.
#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "audio/device.h"
#include "audio/game_sounds.h"
#include "audio/mixer.h"
#include "audio/sample.h"
#include "audio/sound_system.h"
#include "core/settings.h"
#include "core/vfs.h"
#include "game/career.h"
#include "game/data.h"
#include "game/rng.h"
#include "input/input_system.h"
#include "race/race_mode.h"
#include "save/hiscores.h"
#include "save/profile_manager.h"
#include "save/settings_cfg.h"
#include "ui/menu.h"

namespace hr::app {

struct GameAppConfig {
    std::filesystem::path gameDir;       // disk cfg/gameoptions.ini
    std::filesystem::path settingsPath;  // settings.json (empty: never saved)
    std::filesystem::path saveDir;       // SETTINGS.CFG, profiles, HiScores.cfg
    std::filesystem::path inputPath;     // input.json
    std::string audioDriver;             // SDL audio driver hint ("dummy" for self-tests), empty = default
};

class GameApp {
public:
    GameApp(const core::Vfs& vfs, core::Settings& settings, GameAppConfig cfg);
    ~GameApp();

    // Loads everything and builds the menus. False (error filled) only when the menus cannot start.
    bool init(std::string& error);

    void attach(render::IRenderer* r) { menu_->painter().attach(r); }
    void detach()
    {
        race_.reset(); // its GPU objects go while the renderer still exists
        menu_->painter().detach();
    }

    // Feed every SDL event.
    void handleEvent(const SDL_Event& e);
    // One sim tick (input actions).
    void tick()
    {
        if (focusPaused_ || (race_ && !racePaused())) return; // a running race ticks input once per simulation step itself
        shot_ = input_.tick().pressed(input::Action::ScreenShot) || shot_;
    }
    // Options opened over a paused race (pause dialog "O"): the menus run, the race waits.
    bool racePaused() const { return race_ && menu_->overRace(); }
    // One rendered menu frame.
    void frame(double dt, int winW, int winH);
    // Exit saves (Game_Shutdown (0x46db80)): ProfileMaster.cfg, SETTINGS.CFG, HiScores.cfg (+ settings.json, input.json).
    void shutdown();

    ui::MenuSystem& menu() { return *menu_; }
    input::InputSystem& input() { return input_; }
    ui::Services& services() { return menu_->services(); }
    race::RaceMode* race() { return race_.get(); }
    // Leaves a running race at once (self-tests); the menus continue with the race's next screen.
    void endRace();

    // display.pauseOnFocusLoss: while another window has the focus nothing is simulated, drawn or mixed.
    bool focusPaused() const { return focusPaused_; }
    // Keyboard focus as the last window focus event told the game (true until the first one).
    bool windowFocused() const { return focused_; }
    const audio::Mixer& mixer() const { return mixer_; }
    bool audioPaused() const { return device_.paused(); }

    // Mixer volumes from settings.audio x game options 0xd/0xe (Sound FX) and 0xf/0x10 (CD -> Music).
    void applyAudio();
    // Options > Video changed settings (after the session applied them): the running race takes texture detail,
    // fog distance and HUD layout at once.
    void settingsChanged();

private:
    void pinAnyDeviceJoystickBindings();
    void saveScreenShot();

    const core::Vfs& vfs_;
    core::Settings& settings_;
    GameAppConfig cfg_;
    save::GameOptions options_ = save::GameOptions::defaults();
    save::HiScores hiscores_;
    game::GameData data_;
    game::Rng rng_;
    std::unique_ptr<game::Career> career_;
    std::unique_ptr<save::ProfileManager> profiles_;
    audio::Mixer mixer_{audio::kOriginalMixRate};
    audio::AudioDevice device_;
    std::unique_ptr<audio::SampleCache> samples_;
    std::unique_ptr<audio::SoundSystem> soundSys_;
    std::unique_ptr<audio::GameSounds> sounds_;
    input::InputSystem input_;
    std::unique_ptr<ui::MenuSystem> menu_;
    std::unique_ptr<race::RaceMode> race_;
    int winW_ = 800, winH_ = 600;
    bool shot_ = false; // ScreenShot key: save the next presented frame
    bool focusPaused_ = false;
    bool focused_ = true;
    std::uint32_t focusWindow_ = 0; // window of the last focus event
};

} // namespace hr::app
