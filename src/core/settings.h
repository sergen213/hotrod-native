// User settings ($XDG_CONFIG_HOME/hotrod/settings.json). Missing keys keep defaults; unknown keys are ignored.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace hr::core {

struct Settings {
    struct Renderer {
        std::string backend = "auto"; // auto | opengl | vulkan
        bool vsync = true;
        bool validation = false;
        int msaa = 1;
        float anisotropy = 1.0f;      // 1 = off (original); >1 = anisotropic filtering of 3D textures
        float fogDistance = 1.0f;     // race fog start/end multiplier (1 = original; 2 = see twice as far)
        std::string uiFilter = "linear"; // linear (original) | sharp: sharp-bilinear upscaling of the 800x600 menu art
        std::string shadows = "blob";    // blob (original Car_Shadow.CMX) | sun: shadow-mapped sun shadows of everything
        std::string timeOfDay = "day";   // day (original) | dusk | night | cycle (12-minute day while racing); headlights at night
    } renderer;
    struct Display {
        int width = 1024;
        int height = 768;
        std::string mode = "windowed"; // windowed | fullscreen | borderless
        int display = 0;
        int fpsLimit = 0;             // 0 = unlimited (vsync still applies)
        int simHz = 60;
        std::string hudLayout = "4:3"; // 4:3 (original, centred) | wide: race HUD boxes at the window edges
        bool pauseOnFocusLoss = false; // pause game and sound while the window is not focused
    } display;
    struct Audio {
        float master = 1.0f;
        float music = 0.8f;
        float sfx = 1.0f;
        float voice = 1.0f;
        std::string device;           // empty = default device
    } audio;
    struct Input {
        float steeringDeadzone = 0.05f;
        float pedalDeadzone = 0.02f;
        float steeringSensitivity = 1.0f;
        std::string bindingsFile;     // empty = defaults
        bool confineMouse = false;    // keep the mouse pointer inside the window (the original took the mouse exclusively)
    } input;
    std::string gameDir;              // empty = auto-detect
    bool skipLauncher = false;
    std::vector<std::string> modDirs; // highest priority first
};

std::filesystem::path defaultSettingsPath(); // configDir()/settings.json
// Missing file => defaults and true. Parse error => defaults, false and error set.
bool loadSettings(const std::filesystem::path& p, Settings& out, std::string& error);
bool saveSettings(const std::filesystem::path& p, const Settings& s, std::string& error);
std::string settingsToJson(const Settings& s);
bool settingsFromJson(std::string_view json, Settings& out, std::string& error);

} // namespace hr::core
