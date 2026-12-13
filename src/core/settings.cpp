#include "core/settings.h"

#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "core/paths.h"

namespace hr::core {

using nlohmann::json;

namespace {

template <class T> void get(const json& j, const char* key, T& v)
{
    if (auto it = j.find(key); it != j.end()) v = it->get<T>();
}

} // namespace

std::filesystem::path defaultSettingsPath() { return configDir() / "settings.json"; }

std::string settingsToJson(const Settings& s)
{
    json j;
    j["renderer"] = {{"backend", s.renderer.backend},     {"vsync", s.renderer.vsync},
                     {"validation", s.renderer.validation}, {"msaa", s.renderer.msaa},
                     {"anisotropy", s.renderer.anisotropy}, {"fogDistance", s.renderer.fogDistance},
                     {"uiFilter", s.renderer.uiFilter}, {"shadows", s.renderer.shadows},
                     {"timeOfDay", s.renderer.timeOfDay}};
    j["display"] = {{"width", s.display.width},     {"height", s.display.height}, {"mode", s.display.mode},
                    {"display", s.display.display}, {"fpsLimit", s.display.fpsLimit}, {"simHz", s.display.simHz},
                    {"hudLayout", s.display.hudLayout}, {"pauseOnFocusLoss", s.display.pauseOnFocusLoss}};
    j["audio"] = {{"master", s.audio.master}, {"music", s.audio.music}, {"sfx", s.audio.sfx},
                  {"voice", s.audio.voice},   {"device", s.audio.device}};
    j["input"] = {{"steeringDeadzone", s.input.steeringDeadzone}, {"pedalDeadzone", s.input.pedalDeadzone},
                  {"steeringSensitivity", s.input.steeringSensitivity}, {"bindingsFile", s.input.bindingsFile},
                  {"confineMouse", s.input.confineMouse}};
    j["gameDir"] = s.gameDir;
    j["skipLauncher"] = s.skipLauncher;
    j["modDirs"] = s.modDirs;
    return j.dump(2);
}

bool settingsFromJson(std::string_view text, Settings& s, std::string& error)
{
    s = Settings{};
    try {
        const json j = json::parse(text);
        if (auto r = j.find("renderer"); r != j.end()) {
            get(*r, "backend", s.renderer.backend);
            get(*r, "vsync", s.renderer.vsync);
            get(*r, "validation", s.renderer.validation);
            get(*r, "msaa", s.renderer.msaa);
            get(*r, "anisotropy", s.renderer.anisotropy);
            get(*r, "fogDistance", s.renderer.fogDistance);
            get(*r, "uiFilter", s.renderer.uiFilter);
            get(*r, "shadows", s.renderer.shadows);
            get(*r, "timeOfDay", s.renderer.timeOfDay);
        }
        if (auto d = j.find("display"); d != j.end()) {
            get(*d, "width", s.display.width);
            get(*d, "height", s.display.height);
            get(*d, "mode", s.display.mode);
            get(*d, "display", s.display.display);
            get(*d, "fpsLimit", s.display.fpsLimit);
            get(*d, "simHz", s.display.simHz);
            get(*d, "hudLayout", s.display.hudLayout);
            get(*d, "pauseOnFocusLoss", s.display.pauseOnFocusLoss);
        }
        if (auto a = j.find("audio"); a != j.end()) {
            get(*a, "master", s.audio.master);
            get(*a, "music", s.audio.music);
            get(*a, "sfx", s.audio.sfx);
            get(*a, "voice", s.audio.voice);
            get(*a, "device", s.audio.device);
        }
        if (auto i = j.find("input"); i != j.end()) {
            get(*i, "steeringDeadzone", s.input.steeringDeadzone);
            get(*i, "pedalDeadzone", s.input.pedalDeadzone);
            get(*i, "steeringSensitivity", s.input.steeringSensitivity);
            get(*i, "bindingsFile", s.input.bindingsFile);
            get(*i, "confineMouse", s.input.confineMouse);
        }
        get(j, "gameDir", s.gameDir);
        get(j, "skipLauncher", s.skipLauncher);
        get(j, "modDirs", s.modDirs);
    } catch (const json::exception& e) {
        s = Settings{};
        error = e.what();
        return false;
    }
    return true;
}

bool loadSettings(const std::filesystem::path& p, Settings& out, std::string& error)
{
    std::ifstream f(p);
    if (!f) {
        out = Settings{};
        return true;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    if (!settingsFromJson(ss.str(), out, error)) {
        error = p.string() + ": " + error;
        return false;
    }
    return true;
}

bool saveSettings(const std::filesystem::path& p, const Settings& s, std::string& error)
{
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    const auto tmp = std::filesystem::path(p.string() + ".tmp");
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!(f << settingsToJson(s) << '\n')) {
            error = "cannot write " + tmp.string();
            return false;
        }
    }
    std::filesystem::rename(tmp, p, ec);
    if (ec) {
        error = "cannot replace " + p.string() + ": " + ec.message();
        return false;
    }
    return true;
}

} // namespace hr::core
