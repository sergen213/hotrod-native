// Launcher model: every option the launcher shows, its choices and persistence (settings.json through
// hr::core settings, the original SETTINGS.CFG for texture detail / controller type, input.json for the controller).
// No rendering and no windows: the view (launcher.h) and the self-tests drive it.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/paths.h"
#include "core/settings.h"
#include "save/settings_cfg.h"

namespace hr::launcher {

struct Paths {
    std::filesystem::path settings;    // settings.json
    std::filesystem::path saveDir;     // SETTINGS.CFG, profiles (hr::core::saveDir())
    std::filesystem::path inputConfig; // input.json
};

enum class Field {
    GameDir,
    Renderer,
    Resolution,
    WindowMode,
    Vsync,
    FpsLimit,
    Anisotropy,
    Msaa,
    TextureDetail,
    FogDistance,
    UiFilter,
    HudLayout,
    Shadows,
    TimeOfDay,
    PauseOnFocusLoss,
    ConfineMouse,
    MasterVolume,
    MusicVolume,
    EffectsVolume,
    VoiceVolume,
    AudioDevice,
    Controller,
    SkipLauncher,
    // Buttons (activate only).
    Browse,
    ImportCd, // game files from the original CD image (.iso / .zip)
    ConfigureControls,
    ImportSaves,
    OpenSaves,
    Launch,
    Quit,
};
inline constexpr int kFieldCount = static_cast<int>(Field::Quit) + 1;

std::string_view fieldId(Field f); // "renderer", "texture_detail", ... (self-test names)
std::optional<Field> fieldFromId(std::string_view id);
bool isButton(Field f);

struct Choice {
    std::string id;    // persisted value ("vulkan", "1280x720", "60", ...)
    std::string label; // shown text
};

class Model {
public:
    // detectedGameDir: what auto-detection found when settings.gameDir is empty (shown, used on launch).
    Model(core::Settings& settings, Paths paths, std::optional<std::filesystem::path> detectedGameDir = {});
    // In-game (Options > Video): the running game's settings and SETTINGS.CFG options (no reload, no game-folder
    // check); every change persists exactly as in the launcher.
    Model(core::Settings& settings, Paths paths, save::GameOptions& liveOptions);

    std::string label(Field f) const;
    std::vector<Choice> choices(Field f) const; // empty for GameDir and buttons
    std::string value(Field f) const;           // current choice id (GameDir: the folder)
    std::string valueLabel(Field f) const;      // current choice label

    // Choice fields; persists immediately. False when f has no choices or `idOrLabel` matches none.
    bool set(Field f, std::string_view idOrLabel);
    bool cycle(Field f, int dir);

    // Game folder: validated; stored in settings only when usable.
    bool setGameDir(const std::filesystem::path& dir);
    std::optional<std::filesystem::path> gameDir() const { return gameDir_; }
    bool gameDirOk() const { return report_.ok; }
    const core::AssetReport& report() const { return report_; }
    std::string gameDirSummary() const; // one line for the status bar

    // Copies the original saves (PlayerProfile*.cfg, ...) from an install folder or a Wine prefix (its drive_c
    // retail path is searched) into the save dir. Returns a user message.
    std::string importSaves(const std::filesystem::path& from);

    // Renderer facts of the window the launcher runs in (choices are limited to what it supports).
    void setDeviceInfo(std::string backend, std::string device, float maxAnisotropy);
    std::string deviceLine() const;
    // Resolutions offered (display modes of the configured display; common sizes when none are known).
    void setResolutions(std::vector<std::pair<int, int>> modes);
    void setAudioDevices(std::vector<std::string> names) { audioDevices_ = std::move(names); }
    void setControllers(std::vector<std::string> names) { controllers_ = std::move(names); }
    const std::vector<std::string>& controllers() const { return controllers_; }

    const Paths& paths() const { return paths_; }
    const core::Settings& settings() const { return settings_; }
    const save::GameOptions& options() const { return options_; }
    bool save(std::string& error); // settings.json + SETTINGS.CFG (+ input.json when the controller changed)
    const std::string& lastError() const { return lastError_; }

private:
    void persist();

    core::Settings& settings_;
    Paths paths_;
    save::GameOptions own_ = save::GameOptions::defaults();
    save::GameOptions& options_; // own_ (launcher) or the running game's
    std::optional<std::filesystem::path> gameDir_;
    core::AssetReport report_;
    std::string backend_, device_, startBackend_;
    float maxAnisotropy_ = 16.0f;
    std::vector<std::pair<int, int>> resolutions_;
    std::vector<std::string> audioDevices_, controllers_;
    bool controllerChanged_ = false;
    std::string lastError_;
};

} // namespace hr::launcher
