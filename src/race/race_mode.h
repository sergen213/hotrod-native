// The race as an app mode (cpHarleyGame between g_RaceStartRequested (0x4a0354) = 1 and Race_ProcessResults (0x423160)): loading screen, fixed 60 Hz
// RaceSession driven by hr_input, RaceView + Hud rendering, engine and game sounds, pause/exit dialog, the
// post-race replay with bullet time, and the hand-back to the menus (career result applied, next screen).
//
// App flow: services.quickRace = [&]{ race::setPendingRace(race::quickRaceSetup(career, vfs)); return true; };
//           services.startRace = [&]{ mode = race::RaceMode::create(svc, *race::takePendingRace(), w, h, err); ... };
//           while a mode exists: forward SDL events to handleEvent(), call frame() instead of the menus; when it
//           returns false: menu.switchTo(mode->nextScreen()).
#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "race/session.h"
#include "race/setup.h"

union SDL_Event;

namespace hr::audio {
class SoundSystem;
class GameSounds;
class EngineSound;
} // namespace hr::audio
namespace hr::scene {
class SceneContext;
}
namespace hr::input {
class InputSystem;
}
namespace hr::render {
class IRenderer;
}
namespace hr::ui {
class Painter;
class MenuFont;
}

namespace hr::race {

struct RaceServices {
    const core::Vfs* vfs = nullptr;
    render::IRenderer* renderer = nullptr;
    audio::SoundSystem* sound = nullptr;     // nullable: silent race
    audio::GameSounds* gameSounds = nullptr; // nullable
    input::InputSystem* input = nullptr;     // required (ticked once per sim step by the race)
    game::Career* career = nullptr;          // nullable: result not applied, no wear
    int sensitivity = 5;                     // game option 3
    bool textureDetailLow = false;           // game option 8 == 0: D3DTSS_MAXMIPLEVEL 1
    float fogScale = 1.0f;                   // settings.json renderer.fogDistance
    bool hudWide = false;                    // settings.json display.hudLayout == "wide"
    bool sunShadows = false;                 // settings.json renderer.shadows == "sun"
    std::string timeOfDay = "day";           // settings.json renderer.timeOfDay
    ui::Painter* painter = nullptr;          // attached menu painter for the loading bar (nullable: own one)
    std::filesystem::path saveDir;           // magazine covers are written under <saveDir>/<profile covers dir>
    std::function<bool()> saveProfile;       // Profile_Save (0x45f630), run after a cover is earned (nullable)
    std::function<void(double)> recordHiScore; // HiScores_Insert (0x4265d0): best-times list insert under the profile name (nullable)
};

// The race the next RaceMode::create() of the app runs (set by Quick Race, Racers, Dragstrip).
void setPendingRace(RaceSetup s);
std::optional<RaceSetup> takePendingRace();
bool hasPendingRace();

// gGameStats after the last race (read by the result screens).
struct LastRace {
    RaceType type = RaceType::None;
    int state = 0; // result state, race.md §6 (cpHarleyGame +0x32c)
    game::RaceResult result;
    bool valid = false;
};
const LastRace& lastRace();
void setLastRace(const LastRace& r); // tests / result screens

class Hud;
class RaceView;
class RaceMode;

// The race currently running (null in the menus); self-tests.
RaceMode* activeRace();

class RaceMode {
public:
    // Loads the level and cars (drawing the original loading bar into a winW x winH window).
    static std::unique_ptr<RaceMode> create(const RaceServices& svc, const RaceSetup& setup, int winW, int winH,
                                            std::string& error);
    ~RaceMode();

    void handleEvent(const SDL_Event& e); // exit dialog Y / N
    // Runs the due simulation steps for realDt seconds and renders one frame. False once the race has left.
    bool frame(double realDt, int winW, int winH);
    // Exactly one simulation step + one rendered frame (self-tests: deterministic).
    bool step(int winW, int winH);

    const RaceSession& session() const { return *session_; }
    const Hud& hud() const { return *hud_; }
    const game::RaceResult& result() const { return result_; }
    int nextScreen() const;
    bool paused() const { return paused_; }
    // ScreenShot key (F12) pressed since the last call: the app saves the next presented frame.
    bool takeScreenShotRequest() { return std::exchange(shotRequested_, false); }
    // Pause dialog "O" (port): the app opens the Options screens over the paused race.
    bool takeOptionsRequest() { return std::exchange(optionsRequested_, false); }
    // Options changed mid-race (live): texture detail (option 8 == 0), renderer.fogDistance, display.hudLayout,
    // renderer.shadows, renderer.timeOfDay.
    void applySettings(bool textureDetailLow, float fogScale, bool hudWide, bool sunShadows, std::string_view timeOfDay);
    float fogScale() const { return svc_.fogScale; } // as applied (self-tests)
    bool hudWide() const { return svc_.hudWide; }
    // Self-tests (frame-rate sweeps): simulation ticks run so far, the alpha of the last rendered frame, the world view.
    std::uint64_t ticks() const { return ticks_; }
    double lastAlpha() const { return alpha_; }
    const RaceView& view() const { return *view_; }

private:
    RaceMode() = default;
    void answerPause(bool exitRace);
    void simTick();
    void render(int winW, int winH, double alpha);
    void leave();
    void drawOptionsHint(int winW, int winH); // pause dialog: "Press O for Options" (port)
    void takeCover(); // Race_UpdateScene (0x41cca0) @0x41d105: COVER%i.JPG = screenshot scaled to 800x600 under magazine_%02i.tga

    RaceServices svc_;
    std::unique_ptr<scene::SceneContext> ctx_;
    std::unique_ptr<RaceView> view_;
    std::unique_ptr<Hud> hud_;
    std::unique_ptr<RaceSession> session_;
    std::unique_ptr<audio::EngineSound> engine_, remoteEngine_;
    struct Steering;
    std::unique_ptr<Steering> steering_;
    game::RaceResult result_;
    bool applied_ = false, done_ = false, paused_ = false, quit_ = false, coverChecked_ = false, shotRequested_ = false;
    bool optionsRequested_ = false;
    std::unique_ptr<ui::MenuFont> hintFont_; // menu font for the pause-dialog hint (loaded on the first pause)
    int cover_ = 0; // race scene +0x0c: 10 when the Hot Rod Tour final is won, counts down per sim tick, shot at 1
    double acc_ = 0, bullet_ = 0, orbit_ = 0, spin_ = 1.0, polar_ = 60.0; // showroom azimuth, spin, polar (Showroom_Update (0x41dce0))
    double alpha_ = 0;
    std::uint64_t ticks_ = 0;
};

// Registers QuickStats (0x06) and Dragstrip (0x0e) with ui::registerScreen.
void registerScreens();
// Self-test ops: race_start, race_run, race_check (race/selftest_ops.cpp).
void registerSelfTestOps();

} // namespace hr::race
