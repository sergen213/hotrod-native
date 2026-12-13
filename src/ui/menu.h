// cpMenuSystem / cpMenu reimplementation (HotRod.exe, docs/re/ui.md). Screens are cpMenu subclasses with the
// original virtual slots; MenuSystem owns them, the input state, fonts, cursor and the per-frame order of
// cpMenuSystem::run (0x457140). Screens of other modules are added through registerScreen() (ui/registry.h) without editing hr_ui.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "formats/menumap.h"
#include "ui/keyboard.h"
#include "ui/painter.h"
#include "ui/text.h"

union SDL_Event;

namespace hr::core {
class Vfs;
struct Settings;
} // namespace hr::core
namespace hr::save {
struct GameOptions;
class ProfileManager;
struct HiScores;
} // namespace hr::save
namespace hr::game {
class Career;
}
namespace hr::audio {
class GameSounds;
}
namespace hr::input {
class InputSystem;
}
namespace hr::media {
class VideoPlayer;
}

namespace hr::ui {

class MenuSystem;

namespace screen_id {
enum : int {
    Main = 0x00, Options = 0x01, Controls = 0x02, Display = 0x03, Sound = 0x04, Stats = 0x05, QuickStats = 0x06,
    Credits = 0x07, Map = 0x09, Profile = 0x0a, Racers = 0x0b, Garage = 0x0c, LastMinute = 0x0d, Dragstrip = 0x0e,
    Calendar = 0x0f, PaintShop = 0x10, PartStore = 0x11, ShopperCars = 0x12, ShopperParts = 0x13,
    ShopperEvents = 0x14, ShopperHotRod = 0x15, MultiHost = 0x16, MultiInternet = 0x17, MultiLan = 0x18,
    MultiLobby = 0x19, Career = 0x1d, Magazine = 0x1e, HiScores = 0x1f, Splash = 0x20,
    Video = 0x40, // port: Options > Video > More (every graphics setting, live)
    Lighting = 0x41, // port: Video > More (shadows, time of day)
    Calibration = 0x42, // port: Controls > Calibrate
};
}
// "main", "options", ... (ui.md §1 table); empty for unknown ids.
std::string_view screenName(int id);
// Accepts a screen name or a number ("0x0a", "10").
std::optional<int> screenFromName(std::string_view s);
// Original backdrop of a screen id (ui.md §1), empty when none.
std::string_view screenBackdrop(int id);

// Game options used by the framework (ui.md §3, options.md §10).
namespace opt {
inline constexpr int Controller = 2, Sensitivity = 3, Resolution = 5, DisplayDevice = 6, WorldDetail = 7,
                     TextureDetail = 8, AntiAlias = 0xb, Blur = 0xc, SoundOn = 0xd, SoundLevel = 0xe,
                     CdOn = 0xf, CdLevel = 0x10, Unknown11 = 0x11, MenuAmbienceOff = 0x2e, VoiceTipsOff = 0x2f;
}

// Services shared by every screen (non-owning; any may be null when that subsystem is absent).
struct Services {
    const core::Vfs* vfs = nullptr;
    core::Settings* settings = nullptr;
    std::filesystem::path settingsPath; // settings.json (empty: never saved)
    std::filesystem::path saveDir;      // SETTINGS.CFG, ProfileMaster.cfg, PlayerProfileNN.cfg, HiScores.cfg
    save::GameOptions* options = nullptr;
    save::ProfileManager* profiles = nullptr;
    game::Career* career = nullptr; // the loaded profile + career state
    save::HiScores* hiscores = nullptr;
    audio::GameSounds* sounds = nullptr;
    input::InputSystem* input = nullptr;
    std::filesystem::path inputConfigPath;
    int gameMode = 0; // g_RaceType (0x4a04e8): 0 career, 3 multiplayer, 4/5 quick race variants (game.md)
    // App hooks.
    std::function<void()> applyAudio;                    // options/settings volumes -> mixer
    std::function<bool(std::string& error)> applyVideo;  // settings.display/renderer changed: applied live before the next frame
    std::function<void()> quit;                          // PostMessageA(WM_CLOSE)
    // g_RaceStartRequested (0x4a0354) = 1: leave the menus and load the race prepared in the career/race setup.
    // Returns false when no race module is registered (the menu stays).
    std::function<bool()> startRace;
    // Main menu QUICK RACE (MainMenu_QuickRace (0x440a60)): prepares and starts a quick race. False when unavailable.
    std::function<bool()> quickRace;
};

// cpMenu element (0x1c-byte record, ui.md §3).
struct Element {
    int rid = 0;
    std::uint32_t pickKey = 0;
    int optVar = 0, optValue = 0, optDir = 0;
    bool blend = false;
    std::string image; // archive path
};

// cpMenu popup (+0x374 record, ui.md §4).
struct Popup {
    bool* visible = nullptr;
    int kind = 0; // 0 = OK, else Yes/No
    bool paper = false;
    int element = 0;
    int x = 0, y = 0;
};

// Menu_PollPopupAnswer (0x431190) out-params: index = first visible popup index + 1 (0 = none), yes = answered yes/OK.
// answered (port addition) distinguishes "no" from "not answered this frame".
struct PopupResult {
    int index = 0;
    bool yes = false;
    bool answered = false;
};

class Screen {
public:
    // backdrop/hit/ref are the original TGA/JPG paths (e.g. "menu\\main\\main_hit.tga"); hit/ref may be empty.
    Screen(MenuSystem& menu, int id, std::string backdrop, std::string hitTga, std::string refTga);
    virtual ~Screen() = default;
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;

    int id() const { return id_; }

    // cpMenu vtable slots (ui.md §1).
    virtual void hover(std::uint32_t key, int dx, int dy); // 1: default cpMenu::hover (0x42ffa0)
    virtual void drawStatics();                            // 2: default cpMenu::drawStatics (0x4304a0)
    virtual void click(std::uint32_t key) = 0;             // 3
    virtual void postCursor(std::uint32_t) {}              // 4
    virtual void update() {}                               // 5
    virtual void enter() = 0;                              // 6: must start with load()
    virtual void frame(std::uint32_t) {}                   // 7
    virtual void afterFlip() {}                            // 8
    virtual void render3D() {}                             // 9: after the 2D pass (garage/paint car)
    virtual void leave() {}                                // port: called before switching away
    virtual void onEvent(const SDL_Event&) {}              // port: raw SDL events (controller capture)
    virtual bool exitPrompt() const { return false; }      // A/B answer Yes/No instead of clicking/backing out

    const std::vector<formats::menumap::Rect>& refs() const { return refs_; }
    const std::vector<formats::menumap::Rect>& hits() const { return hits_; }
    const std::vector<Element>& elements() const { return elements_; }
    const std::string& backdrop() const { return backdrop_; }
    // HIT lookup + pick key (cpMenu::hitTest (0x42fc90), cpMenuSystem::run (0x457140)).
    std::uint32_t pickKeyAt(int x, int y) const;
    // Element by registered pick key (cpMenu::findElementByPickKey (0x42feb0)), -1 when none.
    int elementByKey(std::uint32_t key) const;
    // Canvas centre of the first registered element whose rid matches (self-tests); nullopt when none.
    std::optional<std::pair<int, int>> buttonCentre(int rid) const;
    const std::vector<Popup>& popups() const { return popups_; }

protected:
    // cpMenu::enter (0x42e2f0): (re)load REF/HIT, clear elements/popups, reset last hover key.
    void load();
    int addRollover(std::string image, int rid, std::uint32_t pickKey, int optVar = 0, int optDir = 0,
                    bool blend = false);                                                          // cpMenu::addRollover (0x430bf0)
    int addStatic(std::string image, int rid, int optVar = 0, int optValue = 0, bool blend = false); // cpMenu::addStatic (0x430620)
    int addPopup(std::string image, bool* visible, int kind, int x, int y);                         // cpMenu::addPopup (0x430890)
    // Adds a hotspot that is not in the HIT file (port additions only; the original never does this).
    void addHit(formats::menumap::Rect r) { hits_.push_back(r); }

    const formats::menumap::Rect& ref(int rid) const;
    void drawElement(int index);                 // at REF[rid] (cpMenu::drawElement (0x430050))
    void drawElementAt(int index, int x, int y); // cpMenu::drawElementAt (0x430230)
    void drawImage(std::string_view path, int x, int y, bool blend);
    // Text with font 0 (+0xb4), 1 (+0xb8, small) or 2 (+0xbc).
    void print(int font, int x, int y, std::string_view text);
    // Port: the same glyphs in another colour (white menu labels: white text, black shadow).
    void print(int font, int x, int y, std::string_view text, glm::vec4 color);
    int textWidth(int font, std::string_view text) const;

    bool genericClick(std::uint32_t key); // cpMenu::click (0x4305a0): cycles an optVar; true when consumed
    void drawPopup();                     // cpMenu::drawPopup (0x430f00)
    bool popupBlocking();                 // Menu_IsPopupBlocking (0x431050) (draws the hovered Yes/No roll)
    PopupResult popupInput();             // Menu_PollPopupAnswer (0x431190)

    MenuSystem& menu_;
    std::uint32_t lastHover_ = 0; // +0x370

private:
    int id_;
    std::string backdrop_, hitTga_, refTga_;
    std::vector<formats::menumap::Rect> refs_, hits_;
    std::vector<Element> elements_;
    std::vector<Popup> popups_;
};

using ScreenFactory = std::function<std::unique_ptr<Screen>(MenuSystem&)>;

class MenuSystem {
public:
    explicit MenuSystem(Services services);
    ~MenuSystem();
    MenuSystem(const MenuSystem&) = delete;
    MenuSystem& operator=(const MenuSystem&) = delete;

    Services& services() { return services_; }
    save::GameOptions& options();
    Painter& painter() { return painter_; }
    const MenuFont& font(int which) const { return which == 1 ? small_ : large_; }

    // Fonts + every registered screen (one enter() pre-pass with initialising() = true, cpMenuSystem::create (0x457da0)),
    // then current = main. False when the fonts cannot be loaded.
    bool build(std::string& error);
    bool initialising() const { return initialising_; } // g_MenuPreloading (0x4a0a9c)
    // Auto voice tip of a screen (profile +0x15c voiceTipPlayed[index], e.g. g_Profile_VoiceTipPlayed (0x4a0d8c) = [0] main menu): true once
    // per *profile* (the flags are saved with it), never during the init pre-pass; marks the tip played.
    bool claimVoiceTip(int index);

    // cpMenuSystem::switchScreen (0x456690): unload current, enter the new screen (instantaneous). Unregistered ids show a
    // "not yet available" placeholder and log an error.
    void switchTo(int id);
    int current() const { return current_; }
    Screen* currentScreen() { return currentScreen_; }
    Screen* screen(int id); // instantiates on demand
    bool registered(int id) const;

    // Title video (startup.md §3). Off: the first frame shows the current screen.
    void setTitleEnabled(bool on) { titleActive_ = on; }
    bool titleActive() const { return titleActive_; }
    int titleCounter() const { return titleCounter_; } // title-sequence counter, starts at 3 (cpMenuSystem +0xc4)

    // Input (menuSys +0x3c..+0x5c).
    void handleEvent(const SDL_Event& e);
    Keyboard& keyboard() { return keyboard_; }
    int mouseX() const { return mouseX_; }
    int mouseY() const { return mouseY_; }
    bool leftClicked() const { return leftClick_; } // g_MenuLeftClicked (0x4a0b60)
    void clearLeftClick() { leftClick_ = padClickHeld_ = false; }
    bool rightClicked() const { return rightClick_; }
    bool leftHeld() const { return leftHeld_; }
    bool padClickHeld() const { return padClickHeld_; }
    int mouseDX() const { return mouseDX_; }
    int mouseDY() const { return mouseDY_; }
    void setCursorHidden(bool h) { cursorHidden_ = h; } // +0x5c
    void setCursorFrozen(bool f) { cursorFrozen_ = f; } // +0x38
    void moveCursor(int x, int y);                       // canvas coordinates (clamped like the original)
    void injectClick() { leftClick_ = true; }            // self-tests / gamepad accept
    double frameDt() const { return dt_; }               // g_MenuFrameDt (0x4a0bf0)
    double time() const { return time_; }                // seconds since start (GetTickCount * 0.001)
    // Framebuffer size of the current frame (3D viewports of the garage / paint shop scale REF rects with it).
    int windowWidth() const { return winW_; }
    int windowHeight() const { return winH_; }

    // One menu frame (cpMenuSystem::run (0x457140)) into the painter's renderer, framebuffer winW x winH.
    void frame(double dt, int winW, int winH);

    // cpGameSounds wrappers (no-op without audio). ids = audio::GameSound values.
    void playSound(int id);
    void playSoundIfIdle(int id);
    void stopSound(int id);
    bool soundPlaying(int id) const;
    void setAmbienceVolume(float v); // +0xcc sound +0x20c

    // srGERD::setGamma(g,g,g) of the display screen (session only, never saved).
    void setGamma(float g) { gamma_ = g; }
    float gamma() const { return gamma_; }

    void requestQuit();
    // g_RaceStartRequested (0x4a0354) = 1: at the end of this frame the menus are left (ambience stopped) and services.startRace runs.
    void requestRace() { raceRequested_ = true; }
    // Port: Options opened from the race pause dialog. The Options screens (and Sound / Video / Controller / Credits
    // behind them) run while the race waits; their way back to the main menu (Options BACK / Esc) returns to the race.
    void openOverRace();
    bool overRace() const { return overRace_; }
    // Saves SETTINGS.CFG (cpGameOptions::save (0x416520)) and settings.json; logs failures.
    void saveOptions();
    void saveSettings();

    // Text printed by screens during the last frame (self-tests: ui_text_contains).
    const std::vector<std::string>& frameText() const { return frameText_; }
    void noteText(std::string_view t) { frameText_.emplace_back(t); }

    // Screens that were requested but are not registered (self-tests check this stays empty).
    const std::vector<int>& missingScreens() const { return missing_; }

private:
    void runTitle();
    void drawScreenPass(std::uint32_t& key);
    void updateMenuInput();

    Services services_;
    Painter painter_;
    MenuFont large_, small_;
    std::map<int, std::unique_ptr<Screen>> screens_;
    Screen* currentScreen_ = nullptr;
    int current_ = 0;
    bool initialising_ = false;
    std::array<std::int32_t, 50> voiceTips_{}; // without a career (tests): process-wide flags
    std::vector<int> missing_;
    std::vector<std::string> frameText_;

    Keyboard keyboard_;
    int mouseX_ = 400, mouseY_ = 200, mouseDX_ = 0, mouseDY_ = 0;
    float padX_ = 400, padY_ = 200;
    bool leftClick_ = false, rightClick_ = false, leftHeld_ = false, rightHeld_ = false;
    bool cursorHidden_ = false, cursorFrozen_ = false;
    bool padAccept_ = false, padBack_ = false, padClickHeld_ = false, joyButtonEdge_ = false;
    double dt_ = 0.0, time_ = 0.0;
    float gamma_ = 1.0f;
    int winW_ = kCanvasW, winH_ = kCanvasH;

    bool titleActive_ = true;
    int titleCounter_ = 3;
    std::unique_ptr<media::VideoPlayer> title_;
    bool titleTried_ = false;
    bool raceRequested_ = false;
    bool overRace_ = false;
};

} // namespace hr::ui
