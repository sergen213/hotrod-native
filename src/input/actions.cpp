#include "input/actions.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "core/paths.h"
#include "core/settings.h"

namespace hr::input {

namespace {

struct ActionInfo {
    std::string_view name, label;
    Context ctx;
};
constexpr std::array<ActionInfo, kActionCount> kInfo{{
    {"Accelerate", "Accelerate", Context::Race},
    {"SteerLeft", "Steer Left", Context::Race},
    {"SteerRight", "Steer Right", Context::Race},
    {"Brake", "Brake", Context::Race},
    {"Boost", "Boost", Context::Race},
    {"Escape", "Escape", Context::Global},
    {"ShiftUp", "Shift Up", Context::Race},
    {"ShiftDown", "Shift Down", Context::Race},
    {"ScreenShot", "ScreenShot", Context::Race},
    {"SwitchCam", "Switch Cam", Context::Race},
    {"SloMotion", "Slo-Motion", Context::Race},
    {"Skip", "Skip Key", Context::Race},
    {"Pause", "Pause", Context::Race},
    {"MenuUp", "Menu Up", Context::Menu},
    {"MenuDown", "Menu Down", Context::Menu},
    {"MenuLeft", "Menu Left", Context::Menu},
    {"MenuRight", "Menu Right", Context::Menu},
    {"MenuAccept", "Menu Accept", Context::Menu},
    {"MenuBack", "Menu Back", Context::Menu},
}};

std::optional<int> toInt(std::string_view s)
{
    int v = 0;
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || p != s.data() + s.size()) return std::nullopt;
    return v;
}

constexpr std::array<std::pair<std::string_view, std::uint8_t>, 4> kHats{
    {{"up", SDL_HAT_UP}, {"right", SDL_HAT_RIGHT}, {"down", SDL_HAT_DOWN}, {"left", SDL_HAT_LEFT}}};

char modeChar(AxisMode m) { return m == AxisMode::Positive ? '+' : m == AxisMode::Negative ? '-' : '~'; }

// Splits "name+" into name and mode.
std::optional<std::pair<std::string_view, AxisMode>> splitMode(std::string_view s)
{
    if (s.size() < 2) return std::nullopt;
    const char c = s.back();
    const AxisMode m = c == '+' ? AxisMode::Positive : c == '-' ? AxisMode::Negative : AxisMode::Full;
    if (c != '+' && c != '-' && c != '~') return std::nullopt;
    return std::pair{s.substr(0, s.size() - 1), m};
}

bool contextsClash(Action a, Action b)
{
    const Context ca = actionContext(a), cb = actionContext(b);
    return ca == cb || ca == Context::Global || cb == Context::Global;
}

} // namespace

std::string_view actionName(Action a) { return kInfo[idx(a)].name; }
std::string_view actionLabel(Action a) { return kInfo[idx(a)].label; }
Context actionContext(Action a) { return kInfo[idx(a)].ctx; }
std::optional<Action> actionFromName(std::string_view name)
{
    for (std::size_t i = 0; i < kActionCount; ++i)
        if (kInfo[i].name == name) return static_cast<Action>(i);
    return std::nullopt;
}

bool overlaps(const Binding& a, const Binding& b)
{
    if (a.source != b.source || a.code != b.code) return false;
    if (!a.device.empty() && !b.device.empty() && a.device != b.device) return false;
    if (a.source == Source::JoyHat) return (a.hat & b.hat) != 0;
    if (a.analog()) return a.mode == b.mode || a.mode == AxisMode::Full || b.mode == AxisMode::Full;
    return true;
}

std::string formatBinding(const Binding& b)
{
    std::string s;
    switch (b.source) {
    case Source::Key: s = std::string("key:") + SDL_GetScancodeName(static_cast<SDL_Scancode>(b.code)); break;
    case Source::Mouse: s = "mouse:" + std::to_string(b.code); break;
    case Source::PadButton: {
        const char* n = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(b.code));
        s = std::string("pad:") + (n ? n : std::to_string(b.code));
        break;
    }
    case Source::PadAxis: {
        const char* n = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(b.code));
        s = std::string("padaxis:") + (n ? n : std::to_string(b.code)) + modeChar(b.mode);
        break;
    }
    case Source::JoyButton: s = "joy:" + std::to_string(b.code); break;
    case Source::JoyAxis: s = "joyaxis:" + std::to_string(b.code) + modeChar(b.mode); break;
    case Source::JoyHat: {
        s = "joyhat:" + std::to_string(b.code) + ":";
        for (auto& [n, bit] : kHats)
            if (b.hat == bit) s += n;
        break;
    }
    }
    if (!b.device.empty()) s += "@" + b.device;
    return s;
}

std::optional<Binding> parseBinding(std::string_view s)
{
    Binding b;
    if (auto at = s.rfind('@'); at != std::string_view::npos) {
        b.device = std::string(s.substr(at + 1));
        s = s.substr(0, at);
    }
    const auto colon = s.find(':');
    if (colon == std::string_view::npos) return std::nullopt;
    const std::string_view kind = s.substr(0, colon), rest = s.substr(colon + 1);
    const std::string restStr(rest);
    if (kind == "key") {
        const SDL_Scancode sc = SDL_GetScancodeFromName(restStr.c_str());
        if (sc == SDL_SCANCODE_UNKNOWN) return std::nullopt;
        b.source = Source::Key;
        b.code = sc;
    } else if (kind == "mouse" || kind == "joy") {
        auto v = toInt(rest);
        if (!v || *v < 0) return std::nullopt;
        b.source = kind == "mouse" ? Source::Mouse : Source::JoyButton;
        b.code = *v;
    } else if (kind == "pad") {
        const SDL_GamepadButton btn = SDL_GetGamepadButtonFromString(restStr.c_str());
        if (btn == SDL_GAMEPAD_BUTTON_INVALID) return std::nullopt;
        b.source = Source::PadButton;
        b.code = btn;
    } else if (kind == "padaxis" || kind == "joyaxis") {
        auto nm = splitMode(rest);
        if (!nm) return std::nullopt;
        b.mode = nm->second;
        if (kind == "padaxis") {
            const SDL_GamepadAxis ax = SDL_GetGamepadAxisFromString(std::string(nm->first).c_str());
            if (ax == SDL_GAMEPAD_AXIS_INVALID) return std::nullopt;
            b.source = Source::PadAxis;
            b.code = ax;
        } else {
            auto v = toInt(nm->first);
            if (!v || *v < 0) return std::nullopt;
            b.source = Source::JoyAxis;
            b.code = *v;
        }
    } else if (kind == "joyhat") {
        const auto c2 = rest.find(':');
        if (c2 == std::string_view::npos) return std::nullopt;
        auto v = toInt(rest.substr(0, c2));
        if (!v || *v < 0) return std::nullopt;
        b.source = Source::JoyHat;
        b.code = *v;
        for (auto& [n, bit] : kHats)
            if (n == rest.substr(c2 + 1)) b.hat = bit;
        if (!b.hat) return std::nullopt;
    } else {
        return std::nullopt;
    }
    return b;
}

float AxisCalibration::signedValue(int raw) const
{
    float v = 0.0f;
    if (raw > center && max > center) v = float(raw - center) / float(max - center);
    else if (raw < center && center > min) v = -float(center - raw) / float(center - min);
    v = std::clamp(v, -1.0f, 1.0f);
    return invert ? -v : v;
}

float AxisCalibration::fullValue(int raw) const
{
    if (max <= min) return 0.0f;
    const float v = std::clamp(float(raw - min) / float(max - min), 0.0f, 1.0f);
    return invert ? 1.0f - v : v;
}

void AxisCalibration::observe(int raw)
{
    min = std::min(min, raw);
    max = std::max(max, raw);
}

float axisValue(const AxisCalibration& c, int raw, AxisMode m)
{
    if (m == AxisMode::Full) return c.fullValue(raw);
    const float s = c.signedValue(raw);
    return std::max(m == AxisMode::Positive ? s : -s, 0.0f);
}

float shape(float v, float deadzone, float exponent)
{
    if (v <= deadzone) return 0.0f;
    v = std::min((v - deadzone) / (1.0f - deadzone), 1.0f);
    return exponent == 1.0f ? v : std::pow(v, exponent);
}

InputConfig InputConfig::defaults()
{
    InputConfig c;
    auto add = [&](Action a, std::initializer_list<std::string_view> bs) {
        for (auto s : bs) c.bindings[idx(a)].push_back(*parseBinding(s));
    };
    using enum Action;
    // Keyboard: original defaults (cpGameOptions::resetKeyBindings (0x4163b0)). Gamepad: original PadA/B/X/Y = buttons 1..4, PadUp/PadDown,
    // PadLeft/PadRight, plus analog stick/triggers. Joystick/wheel: original buttons 1..4, Y = combined pedals
    // (up/negative = R.Pedal gas, down = L.Pedal brake), X = steering.
    add(Accelerate, {"key:W", "pad:a", "pad:dpup", "padaxis:righttrigger+", "joy:0", "joyaxis:1-"});
    add(SteerLeft, {"key:A", "pad:dpleft", "padaxis:leftx-", "joyaxis:0-"});
    add(SteerRight, {"key:D", "pad:dpright", "padaxis:leftx+", "joyaxis:0+"});
    add(Brake, {"key:Space", "pad:y", "pad:dpdown", "padaxis:lefttrigger+", "joy:3", "joyaxis:1+"});
    add(Boost, {"key:B", "pad:x", "joy:2"});
    add(Escape, {"key:Escape", "pad:start"});
    add(ShiftUp, {"key:E", "pad:b", "pad:rightshoulder", "joy:1"});
    add(ShiftDown, {"key:Q", "pad:leftshoulder"});
    add(ScreenShot, {"key:F12"});
    add(SwitchCam, {"key:F1", "pad:back"});
    add(SloMotion, {"key:M"});
    add(Skip, {"key:F3"});
    add(Pause, {"key:P"});
    add(MenuUp, {"key:Up", "pad:dpup", "padaxis:lefty-", "joyhat:0:up"});
    add(MenuDown, {"key:Down", "pad:dpdown", "padaxis:lefty+", "joyhat:0:down"});
    add(MenuLeft, {"key:Left", "pad:dpleft", "padaxis:leftx-", "joyhat:0:left"});
    add(MenuRight, {"key:Right", "pad:dpright", "padaxis:leftx+", "joyhat:0:right"});
    add(MenuAccept, {"key:Return", "pad:a", "joy:0"});
    add(MenuBack, {"pad:b", "joy:1"});
    return c;
}

const AxisCalibration* InputConfig::findCalibration(const std::string& guid, int axis) const
{
    auto d = calibration.find(guid);
    if (d == calibration.end()) return nullptr;
    auto a = d->second.find(axis);
    return a == d->second.end() ? nullptr : &a->second;
}

void applyGameOptionsController(InputConfig& cfg, int iniValue)
{
    if (iniValue >= 0 && iniValue < 5) cfg.controller = static_cast<ControllerType>(iniValue < 4 ? iniValue : 0);
}

void setPedalLayout(InputConfig& cfg, PedalLayout layout, const std::string& device, int throttleAxis, int brakeAxis)
{
    for (Action a : {Action::Accelerate, Action::Brake}) {
        auto& v = cfg.bindings[idx(a)];
        std::erase_if(v, [&](const Binding& b) {
            return b.source == Source::JoyAxis && (b.device.empty() || b.device == device);
        });
    }
    Binding t{Source::JoyAxis, throttleAxis, AxisMode::Full, 0, device};
    Binding b{Source::JoyAxis, brakeAxis, AxisMode::Full, 0, device};
    if (layout == PedalLayout::Combined) {
        t.mode = AxisMode::Negative;
        b = t;
        b.mode = AxisMode::Positive;
    }
    cfg.bindings[idx(Action::Accelerate)].push_back(t);
    cfg.bindings[idx(Action::Brake)].push_back(b);
}

std::vector<Conflict> findConflicts(const InputConfig& cfg)
{
    std::vector<Conflict> out;
    for (std::size_t i = 0; i < kActionCount; ++i)
        for (std::size_t j = i + 1; j < kActionCount; ++j) {
            const Action a = static_cast<Action>(i), b = static_cast<Action>(j);
            if (!contextsClash(a, b)) continue;
            for (const Binding& x : cfg.bindings[i])
                for (const Binding& y : cfg.bindings[j])
                    if (overlaps(x, y)) out.push_back({a, b, x});
        }
    return out;
}

std::vector<Action> bind(InputConfig& cfg, Action a, std::size_t slot, const Binding& b, BindPolicy policy)
{
    auto& mine = cfg.bindings[idx(a)];
    std::optional<Binding> old;
    if (slot < mine.size()) {
        old = mine[slot];
        mine[slot] = b;
    } else {
        mine.push_back(b);
    }
    std::vector<Action> changed;
    if (policy == BindPolicy::Allow) return changed;
    for (std::size_t i = 0; i < kActionCount; ++i) {
        const Action o = static_cast<Action>(i);
        if (o == a || !contextsClash(a, o)) continue;
        auto& v = cfg.bindings[i];
        bool hit = false;
        for (auto it = v.begin(); it != v.end();) {
            if (!overlaps(*it, b)) {
                ++it;
                continue;
            }
            hit = true;
            if (policy == BindPolicy::Swap && old && !(*old == b)) {
                *it = *old;
                ++it;
            } else {
                it = v.erase(it);
            }
        }
        if (hit) changed.push_back(o);
    }
    return changed;
}

std::string toJson(const InputConfig& cfg)
{
    nlohmann::json j;
    j["version"] = 1;
    j["controller"] = static_cast<int>(cfg.controller);
    j["sensitivity"] = cfg.sensitivity;
    j["steerExponent"] = cfg.steerExponent;
    auto& jb = j["bindings"] = nlohmann::json::object();
    for (std::size_t i = 0; i < kActionCount; ++i) {
        auto& arr = jb[std::string(kInfo[i].name)] = nlohmann::json::array();
        for (const Binding& b : cfg.bindings[i]) arr.push_back(formatBinding(b));
    }
    auto& jc = j["calibration"] = nlohmann::json::object();
    for (const auto& [guid, axes] : cfg.calibration)
        for (const auto& [axis, c] : axes) {
            auto& o = jc[guid][std::to_string(axis)];
            o = {{"min", c.min}, {"center", c.center}, {"max", c.max}, {"invert", c.invert}};
            if (c.deadzone >= 0.0f) o["deadzone"] = c.deadzone;
        }
    return j.dump(2);
}

bool fromJson(std::string_view json, InputConfig& out, std::string& error)
{
    InputConfig c = InputConfig::defaults();
    try {
        const auto j = nlohmann::json::parse(json);
        if (!j.is_object()) throw std::runtime_error("not an object");
        const int ctl = j.value("controller", -1);
        c.controller = static_cast<ControllerType>(std::clamp(ctl, -1, 3));
        c.sensitivity = std::clamp(j.value("sensitivity", 5), 0, 9);
        c.steerExponent = std::clamp(j.value("steerExponent", 1.0f), 0.1f, 10.0f);
        if (auto jb = j.find("bindings"); jb != j.end())
            for (const auto& [name, arr] : jb->items()) {
                auto a = actionFromName(name);
                if (!a) continue; // unknown action from a newer/older version
                auto& v = c.bindings[idx(*a)];
                v.clear();
                for (const auto& s : arr) {
                    auto b = parseBinding(s.get<std::string>());
                    if (!b) throw std::runtime_error("bad binding '" + s.get<std::string>() + "' for " + name);
                    // Earlier builds saved this sentinel when only a keyboard's media interface was attached.
                    if (b->device == "none" && (b->source == Source::JoyAxis || b->source == Source::JoyButton ||
                                                b->source == Source::JoyHat))
                        b->device.clear();
                    v.push_back(*b);
                }
            }
        if (auto jc = j.find("calibration"); jc != j.end())
            for (const auto& [guid, axes] : jc->items())
                for (const auto& [axis, o] : axes.items()) {
                    auto ax = toInt(axis);
                    if (!ax || *ax < 0) throw std::runtime_error("bad axis '" + axis + "'");
                    AxisCalibration cal;
                    cal.min = o.value("min", cal.min);
                    cal.center = o.value("center", cal.center);
                    cal.max = o.value("max", cal.max);
                    cal.invert = o.value("invert", false);
                    cal.deadzone = o.value("deadzone", cal.deadzone);
                    if (cal.deadzone != -1.0f && !(cal.deadzone >= 0.0f && cal.deadzone <= 0.95f))
                        throw std::runtime_error("axis deadzone must be between 0 and 0.95");
                    if (!(cal.min >= -32768 && cal.min <= cal.center && cal.center <= cal.max && cal.max <= 32767 &&
                          cal.min < cal.max))
                        throw std::runtime_error("calibration needs -32768 <= min <= center <= max <= 32767");
                    c.calibration[guid][*ax] = cal;
                }
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
    out = std::move(c);
    return true;
}

std::filesystem::path inputConfigPath(const core::Settings& s)
{
    return s.input.bindingsFile.empty() ? core::configDir() / "input.json" : std::filesystem::path(s.input.bindingsFile);
}

bool loadInputConfig(const std::filesystem::path& p, InputConfig& out, std::string& error)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) {
        out = InputConfig::defaults();
        return true;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    if (fromJson(ss.str(), out, error)) return true;
    error = p.string() + ": " + error;
    out = InputConfig::defaults();
    return false;
}

bool saveInputConfig(const std::filesystem::path& p, const InputConfig& cfg, std::string& error)
{
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    const auto tmp = std::filesystem::path(p).concat(".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!(f << toJson(cfg))) {
            error = "cannot write " + tmp.string();
            return false;
        }
    }
    std::filesystem::rename(tmp, p, ec);
    if (ec) error = "cannot replace " + p.string() + ": " + ec.message();
    return !ec;
}

} // namespace hr::input
