// Action set of the original game (docs/re/input.md §2) plus menu navigation, bindings, calibration and
// persistent input configuration. Pure data/math: no SDL device state here (see input_system.h).
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hr::core {
struct Settings;
}

namespace hr::input {

// Order = original controls-screen order (labels k_ControlActionLabels 0x48a664), then the hidden Pause key (option 0x18), then menus.
enum class Action : std::uint8_t {
    Accelerate, SteerLeft, SteerRight, Brake, Boost, Escape, ShiftUp, ShiftDown, ScreenShot, SwitchCam, SloMotion,
    Skip, Pause,
    MenuUp, MenuDown, MenuLeft, MenuRight, MenuAccept, MenuBack,
    Count
};
inline constexpr std::size_t kActionCount = static_cast<std::size_t>(Action::Count);
inline constexpr std::size_t idx(Action a) { return static_cast<std::size_t>(a); }

// Stable config name ("Accelerate", "SteerLeft", ...) and the original on-screen label ("Steer Left", ...).
std::string_view actionName(Action a);
std::string_view actionLabel(Action a);
std::optional<Action> actionFromName(std::string_view name);

// Bindings only conflict inside one context; Global (Escape) conflicts with both.
enum class Context : std::uint8_t { Race, Menu, Global };
Context actionContext(Action a);

enum class Source : std::uint8_t { Key, Mouse, PadButton, PadAxis, JoyButton, JoyAxis, JoyHat };
// Positive/Negative: half of a centred axis (stick direction, combined-pedal half). Full: whole calibrated range
// min..max -> 0..1 (separate pedal axis, trigger).
enum class AxisMode : std::uint8_t { Positive, Negative, Full };

struct Binding {
    Source source = Source::Key;
    int code = 0;                   // SDL_Scancode, mouse button, SDL_GamepadButton/Axis, joystick button/axis/hat
    AxisMode mode = AxisMode::Positive;
    std::uint8_t hat = 0;           // SDL_HAT_UP/RIGHT/DOWN/LEFT for JoyHat
    std::string device;             // joystick GUID string; empty = any device

    bool analog() const { return source == Source::PadAxis || source == Source::JoyAxis; }
    bool operator==(const Binding&) const = default;
};
// Same physical input (overlapping axis halves, "any" device matches every device).
bool overlaps(const Binding& a, const Binding& b);

// "key:W", "mouse:1", "pad:a", "padaxis:righttrigger+", "joy:0", "joyaxis:1-", "joyaxis:2~", "joyhat:0:up";
// optional "@<guid>" suffix restricts to one device.
std::string formatBinding(const Binding& b);
std::optional<Binding> parseBinding(std::string_view s);

// Raw joystick axis (SDL int16 range) calibration: rest/centre and travel extremes.
struct AxisCalibration {
    int min = -32768;
    int center = 0;
    int max = 32767;
    bool invert = false;
    float deadzone = -1.0f; // inherit the steering/pedal setting unless overridden for this axis

    float signedValue(int raw) const; // -1..1, 0 at centre
    float fullValue(int raw) const;   // 0..1 over min..max (inverted: max..min)
    void observe(int raw);            // widen min/max
    bool operator==(const AxisCalibration&) const = default;
};
float axisValue(const AxisCalibration& c, int raw, AxisMode m); // 0..1
// Inner dead zone (rescaled so the output still reaches 1) and response curve v^exponent; input/output 0..1.
float shape(float v, float deadzone, float exponent = 1.0f);

// Original controller type (option 2) with the gameoptions.ini "-1 = keep/auto" value.
enum class ControllerType : int { Auto = -1, None = 0, Joystick = 1, Gamepad = 2, Wheel = 3 };

struct InputConfig {
    ControllerType controller = ControllerType::Auto;
    int sensitivity = 5;          // original option 3 (0..9): classic dead zone / throttle gain (classic.h)
    float steerExponent = 1.0f;   // response curve for analog steering
    std::array<std::vector<Binding>, kActionCount> bindings;
    std::map<std::string, std::map<int, AxisCalibration>> calibration; // guid -> axis -> calibration

    static InputConfig defaults();
    const AxisCalibration* findCalibration(const std::string& guid, int axis) const;
};

// cfg/gameoptions.ini CONTROLLER: 0..4 overrides the controller type, anything else keeps it (input.md §2).
void applyGameOptionsController(InputConfig& cfg, int iniValue);

enum class PedalLayout { Combined, Separate };
// Rebinds Accelerate/Brake pedal axes of a device: Combined = one axis, throttle on its negative half and brake on
// the positive half (original R.Pedal/L.Pedal); Separate = two axes, each its full calibrated range.
void setPedalLayout(InputConfig& cfg, PedalLayout layout, const std::string& device, int throttleAxis, int brakeAxis);

struct Conflict {
    Action a, b;
    Binding binding;
};
std::vector<Conflict> findConflicts(const InputConfig& cfg);

// Swap: the other action gets the replaced binding (original keyboard behaviour); Replace: removed from the other
// action (original controller behaviour); Allow: keep both.
enum class BindPolicy { Swap, Replace, Allow };
// Sets bindings[a][slot] (appends when slot >= size). Returns the other actions that were changed.
std::vector<Action> bind(InputConfig& cfg, Action a, std::size_t slot, const Binding& b, BindPolicy policy);

std::string toJson(const InputConfig& cfg);
// Actions present in the JSON replace their defaults; others keep the defaults.
bool fromJson(std::string_view json, InputConfig& out, std::string& error);
// settings.input.bindingsFile, else configDir()/input.json.
std::filesystem::path inputConfigPath(const core::Settings& s);
// Missing file => defaults and true.
bool loadInputConfig(const std::filesystem::path& p, InputConfig& out, std::string& error);
bool saveInputConfig(const std::filesystem::path& p, const InputConfig& cfg, std::string& error);

} // namespace hr::input
