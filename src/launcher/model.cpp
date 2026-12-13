#include "launcher/model.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <format>

#include "core/log.h"
#include "input/actions.h"
#include "save/profile_io.h"

namespace hr::launcher {

namespace fs = std::filesystem;
namespace hlog = core::log;

namespace {

constexpr std::array<std::string_view, kFieldCount> kIds = {
    "game_dir",       "renderer",     "resolution",   "window_mode",   "vsync",          "fps_limit",
    "anisotropy",     "msaa",         "texture_detail", "fog_distance", "ui_filter",     "hud_layout",
    "shadows",        "time_of_day",  "pause_on_focus_loss", "confine_mouse", "master_volume", "music_volume", "effects_volume",
    "voice_volume",   "audio_device", "controller",   "skip_launcher", "browse", "import_cd", "configure_controls", "import_saves",
    "open_saves",     "launch",       "quit",
};

// SETTINGS.CFG option indices (docs/re/screens/options.md; same as ui::opt).
constexpr int kOptController = 2, kOptTextureDetail = 8;

bool ieq(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
    });
}

template <class S> auto* volume(S& s, Field f)
{
    using P = decltype(&s.audio.master);
    switch (f) {
    case Field::MasterVolume: return &s.audio.master;
    case Field::MusicVolume: return &s.audio.music;
    case Field::EffectsVolume: return &s.audio.sfx;
    case Field::VoiceVolume: return &s.audio.voice;
    default: return P{};
    }
}

std::string multiplier(int n, std::string_view off) { return n <= 1 ? std::string(off) : std::format("{}x", n); }

} // namespace

std::string_view fieldId(Field f) { return kIds[static_cast<std::size_t>(f)]; }

std::optional<Field> fieldFromId(std::string_view id)
{
    for (int i = 0; i < kFieldCount; ++i)
        if (kIds[static_cast<std::size_t>(i)] == id) return static_cast<Field>(i);
    return std::nullopt;
}

bool isButton(Field f) { return f >= Field::Browse; }

Model::Model(core::Settings& settings, Paths paths, save::GameOptions& liveOptions)
    : settings_(settings), paths_(std::move(paths)), options_(liveOptions)
{
    setResolutions({});
}

Model::Model(core::Settings& settings, Paths paths, std::optional<fs::path> detected)
    : settings_(settings), paths_(std::move(paths)), options_(own_)
{
    std::error_code ec;
    fs::create_directories(paths_.saveDir, ec);
    // A missing SETTINGS.CFG is written with the defaults, as the game does at start-up (cpGameOptions::load (0x416570)).
    if (!options_.load(paths_.saveDir / save::kSettingsFile)) hlog::warn("launcher: SETTINGS.CFG unreadable; defaults");
    if (!settings_.gameDir.empty()) setGameDir(settings_.gameDir);
    else if (detected) {
        gameDir_ = *detected;
        report_ = core::validateGameDir(*detected);
    } else {
        report_.errors.push_back("No game folder found: Browse to your install, or Import ISO/ZIP");
    }
    setResolutions({});
}

std::string Model::label(Field f) const
{
    switch (f) {
    case Field::GameDir: return "Game folder";
    case Field::Renderer: return "Renderer";
    case Field::Resolution: return "Resolution";
    case Field::WindowMode: return "Window mode";
    case Field::Vsync: return "VSync";
    case Field::FpsLimit: return "FPS limit";
    case Field::Anisotropy: return "Anisotropy";
    case Field::Msaa: return "Anti-aliasing";
    case Field::TextureDetail: return "Texture detail";
    case Field::FogDistance: return "Fog distance";
    case Field::UiFilter: return "Menu scaling";
    case Field::HudLayout: return "Race HUD";
    case Field::Shadows: return "Shadows";
    case Field::TimeOfDay: return "Time of day";
    case Field::PauseOnFocusLoss: return "Pause unfocused";
    case Field::ConfineMouse: return "Confine mouse";
    case Field::MasterVolume: return "Master volume";
    case Field::MusicVolume: return "Music";
    case Field::EffectsVolume: return "Sound effects";
    case Field::VoiceVolume: return "Voices";
    case Field::AudioDevice: return "Audio device";
    case Field::Controller: return "Controller";
    case Field::SkipLauncher: return "Skip launcher on startup";
    case Field::Browse: return "Browse";
    case Field::ImportCd: return "Import ISO/ZIP";
    case Field::ConfigureControls: return "Configure controls";
    case Field::ImportSaves: return "Import saves";
    case Field::OpenSaves: return "Open folder";
    case Field::Launch: return "LAUNCH";
    case Field::Quit: return "QUIT";
    }
    return {};
}

std::vector<Choice> Model::choices(Field f) const
{
    std::vector<Choice> c;
    switch (f) {
    case Field::Renderer:
        c = {{"auto", "Auto"}, {"opengl", "OpenGL"}, {"vulkan", "Vulkan"}};
        break;
    case Field::Resolution:
        for (auto [w, h] : resolutions_) c.push_back({std::format("{}x{}", w, h), std::format("{} x {}", w, h)});
        break;
    case Field::WindowMode:
        c = {{"windowed", "Windowed"}, {"fullscreen", "Fullscreen"}, {"borderless", "Borderless"}};
        break;
    case Field::Vsync: c = {{"on", "On"}, {"off", "Off"}}; break;
    case Field::FpsLimit: {
        std::vector<int> v = {0, 30, 60, 75, 120, 144, 165, 240};
        if (std::ranges::find(v, settings_.display.fpsLimit) == v.end()) v.push_back(settings_.display.fpsLimit);
        std::ranges::sort(v);
        for (int n : v) c.push_back({std::to_string(n), n == 0 ? "Unlimited" : std::format("{} fps", n)});
        break;
    }
    case Field::Anisotropy:
        for (int n : {1, 2, 4, 8, 16})
            if (n <= std::max(1.0f, maxAnisotropy_) + 0.01f || n == static_cast<int>(settings_.renderer.anisotropy))
                c.push_back({std::to_string(n), multiplier(n, "Off (original)")});
        break;
    case Field::Msaa:
        for (int n : {1, 2, 4, 8}) c.push_back({std::to_string(n), multiplier(n, "Off")});
        break;
    case Field::TextureDetail: c = {{"low", "Low"}, {"high", "High"}}; break;
    case Field::FogDistance: c = {{"1", "Original"}, {"1.5", "1.5x"}, {"2", "2x"}, {"3", "3x"}}; break;
    case Field::UiFilter: c = {{"linear", "Smooth (original)"}, {"sharp", "Sharp"}}; break;
    case Field::HudLayout: c = {{"4:3", "4:3 (original)"}, {"wide", "Screen edges"}}; break;
    case Field::Shadows: c = {{"blob", "Blob (original)"}, {"sun", "Sun shadows"}}; break;
    case Field::TimeOfDay:
        c = {{"day", "Day (original)"}, {"dusk", "Dusk"}, {"night", "Night"}, {"cycle", "Day/night cycle"}};
        break;
    case Field::SkipLauncher:
    case Field::PauseOnFocusLoss:
    case Field::ConfineMouse: c = {{"off", "Off"}, {"on", "On"}}; break;
    case Field::MasterVolume:
    case Field::MusicVolume:
    case Field::EffectsVolume:
    case Field::VoiceVolume:
        for (int n = 0; n <= 100; n += 10) c.push_back({std::to_string(n), std::format("{}%", n)});
        break;
    case Field::AudioDevice:
        c.push_back({"", "System default"});
        for (const auto& d : audioDevices_) c.push_back({d, d});
        if (!settings_.audio.device.empty() && std::ranges::find(audioDevices_, settings_.audio.device) == audioDevices_.end())
            c.push_back({settings_.audio.device, settings_.audio.device + " (absent)"});
        break;
    case Field::Controller:
        c = {{"none", "Keyboard only"}, {"joystick", "Joystick"}, {"gamepad", "Gamepad"}, {"wheel", "Wheel + pedals"}};
        break;
    default: break;
    }
    return c;
}

std::string Model::value(Field f) const
{
    const auto& s = settings_;
    switch (f) {
    case Field::GameDir: return gameDir_ ? gameDir_->string() : std::string();
    case Field::Renderer: return s.renderer.backend;
    case Field::Resolution: return std::format("{}x{}", s.display.width, s.display.height);
    case Field::WindowMode: return s.display.mode;
    case Field::Vsync: return s.renderer.vsync ? "on" : "off";
    case Field::FpsLimit: return std::to_string(s.display.fpsLimit);
    case Field::Anisotropy: return std::to_string(static_cast<int>(s.renderer.anisotropy));
    case Field::Msaa: return std::to_string(s.renderer.msaa);
    case Field::TextureDetail: return options_.get(kOptTextureDetail) ? "high" : "low";
    case Field::FogDistance: return std::format("{}", s.renderer.fogDistance);
    case Field::UiFilter: return s.renderer.uiFilter;
    case Field::HudLayout: return s.display.hudLayout;
    case Field::Shadows: return s.renderer.shadows;
    case Field::TimeOfDay: return s.renderer.timeOfDay;
    case Field::SkipLauncher: return s.skipLauncher ? "on" : "off";
    case Field::PauseOnFocusLoss: return s.display.pauseOnFocusLoss ? "on" : "off";
    case Field::ConfineMouse: return s.input.confineMouse ? "on" : "off";
    case Field::MasterVolume:
    case Field::MusicVolume:
    case Field::EffectsVolume:
    case Field::VoiceVolume:
        return std::to_string(static_cast<int>(std::lround(*volume(s, f) * 10.0f)) * 10);
    case Field::AudioDevice: return s.audio.device;
    case Field::Controller: {
        static constexpr std::array<const char*, 4> k = {"none", "joystick", "gamepad", "wheel"};
        return k[std::min<std::uint32_t>(options_.get(kOptController), 3)];
    }
    default: return {};
    }
}

std::string Model::valueLabel(Field f) const
{
    const std::string v = value(f);
    for (const auto& c : choices(f))
        if (c.id == v) return c.label;
    return v;
}

bool Model::set(Field f, std::string_view want)
{
    const auto list = choices(f);
    const auto it = std::ranges::find_if(list, [&](const Choice& c) { return c.id == want || ieq(c.label, want); });
    if (it == list.end()) return false;
    const std::string& id = it->id;
    auto& s = settings_;
    switch (f) {
    case Field::Renderer: s.renderer.backend = id; break;
    case Field::Resolution: {
        const auto x = id.find('x');
        s.display.width = std::stoi(id.substr(0, x));
        s.display.height = std::stoi(id.substr(x + 1));
        break;
    }
    case Field::WindowMode: s.display.mode = id; break;
    case Field::Vsync: s.renderer.vsync = id == "on"; break;
    case Field::FpsLimit: s.display.fpsLimit = std::stoi(id); break;
    case Field::Anisotropy: s.renderer.anisotropy = static_cast<float>(std::stoi(id)); break;
    case Field::Msaa: s.renderer.msaa = std::stoi(id); break;
    case Field::TextureDetail: options_.set(kOptTextureDetail, id == "high" ? 1u : 0u); break;
    case Field::FogDistance: s.renderer.fogDistance = std::stof(id); break;
    case Field::UiFilter: s.renderer.uiFilter = id; break;
    case Field::HudLayout: s.display.hudLayout = id; break;
    case Field::Shadows: s.renderer.shadows = id; break;
    case Field::TimeOfDay: s.renderer.timeOfDay = id; break;
    case Field::SkipLauncher: s.skipLauncher = id == "on"; break;
    case Field::PauseOnFocusLoss: s.display.pauseOnFocusLoss = id == "on"; break;
    case Field::ConfineMouse: s.input.confineMouse = id == "on"; break;
    case Field::MasterVolume:
    case Field::MusicVolume:
    case Field::EffectsVolume:
    case Field::VoiceVolume: *volume(s, f) = static_cast<float>(std::stoi(id)) / 100.0f; break;
    case Field::AudioDevice: s.audio.device = id; break;
    case Field::Controller:
        options_.set(kOptController, static_cast<std::uint32_t>(it - list.begin()));
        controllerChanged_ = true;
        break;
    default: return false;
    }
    persist();
    return true;
}

bool Model::cycle(Field f, int dir)
{
    const auto list = choices(f);
    if (list.empty()) return false;
    const std::string v = value(f);
    auto it = std::ranges::find_if(list, [&](const Choice& c) { return c.id == v; });
    const auto n = static_cast<std::ptrdiff_t>(list.size());
    std::ptrdiff_t i = it == list.end() ? 0 : (it - list.begin()) + (dir < 0 ? -1 : 1);
    i = ((i % n) + n) % n;
    return set(f, list[static_cast<std::size_t>(i)].id);
}

bool Model::setGameDir(const fs::path& dir)
{
    gameDir_ = dir;
    report_ = core::validateGameDir(dir);
    if (!report_.ok) return false;
    settings_.gameDir = dir.string();
    persist();
    return true;
}

std::string Model::gameDirSummary() const
{
    if (!report_.errors.empty()) return report_.errors.front();
    std::string s = "Game data OK";
    for (const auto& i : report_.info)
        if (i.starts_with("resource.rod: ") && i.ends_with(" entries")) s += " - " + i;
    if (!report_.warnings.empty()) s += std::format(" ({} warning{}: {})", report_.warnings.size(),
                                                    report_.warnings.size() > 1 ? "s" : "", report_.warnings.front());
    return s;
}

std::string Model::importSaves(const fs::path& from)
{
    std::error_code ec;
    fs::path src = from;
    // A Wine prefix (or its drive_c): look for the retail install below it.
    for (const fs::path& driveC : {from / "drive_c", from})
        for (const char* pf : {"Program Files (x86)", "Program Files"}) {
            const fs::path p = driveC / pf / "ValuSoft/Canopy Games/Hot Rod American Street Drag";
            if (fs::is_directory(p, ec)) src = p;
        }
    const auto names = save::importOriginalSaves(src, paths_.saveDir);
    if (names.empty()) return "No new original saves found in " + src.string();
    std::string list;
    for (const auto& n : names) list += (list.empty() ? "" : ", ") + n;
    // The imported SETTINGS.CFG replaces ours.
    options_.load(paths_.saveDir / save::kSettingsFile);
    return std::format("Imported {} file{}: {}", names.size(), names.size() > 1 ? "s" : "", list);
}

void Model::setDeviceInfo(std::string backend, std::string device, float maxAnisotropy)
{
    backend_ = std::move(backend);
    // "AMD Radeon RX 7900 XTX (radeonsi, navi31, ...)" -> the product name.
    if (const auto p = device.find(" ("); p != std::string::npos) device.resize(p);
    device_ = std::move(device);
    startBackend_ = settings_.renderer.backend;
    maxAnisotropy_ = maxAnisotropy;
}

std::string Model::deviceLine() const
{
    if (backend_.empty()) return "GPU: not detected";
    std::string s = std::format("GPU: {} on {}", device_, backend_);
    const auto& want = settings_.renderer.backend;
    if (want != "auto" && !ieq(want, backend_))
        s += want == startBackend_ ? std::format(" ({} unavailable)", valueLabel(Field::Renderer))
                                   : std::format(" ({} on launch)", valueLabel(Field::Renderer));
    return s;
}

void Model::setResolutions(std::vector<std::pair<int, int>> modes)
{
    if (modes.empty()) modes = {{800, 600}, {1024, 768}, {1280, 720}, {1280, 960}, {1366, 768}, {1600, 900}, {1920, 1080}};
    modes.emplace_back(settings_.display.width, settings_.display.height);
    std::ranges::sort(modes);
    const auto [b, e] = std::ranges::unique(modes);
    modes.erase(b, e);
    resolutions_ = std::move(modes);
}

bool Model::save(std::string& error)
{
    if (!core::saveSettings(paths_.settings, settings_, error)) return false;
    if (!options_.save(paths_.saveDir / save::kSettingsFile)) {
        error = "cannot write " + (paths_.saveDir / save::kSettingsFile).string();
        return false;
    }
    if (controllerChanged_) {
        input::InputConfig ic;
        if (!input::loadInputConfig(paths_.inputConfig, ic, error)) hlog::warn("launcher: input.json: {}", error);
        ic.controller = static_cast<input::ControllerType>(options_.get(kOptController));
        if (!input::saveInputConfig(paths_.inputConfig, ic, error)) return false;
        controllerChanged_ = false;
    }
    return true;
}

void Model::persist()
{
    lastError_.clear();
    if (!save(lastError_)) hlog::error("launcher: settings not saved: {}", lastError_);
}

} // namespace hr::launcher
