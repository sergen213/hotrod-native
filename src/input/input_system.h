// Per-sim-tick action state from SDL3 keyboard/mouse/gamepads/joysticks (hotplug), with injection (self-tests) and
// deterministic record/playback of the resulting action frames.
#pragma once

#include <bitset>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "input/actions.h"

union SDL_Event;

namespace hr::input {

// One tick of action values (0..1; digital sources give exactly 0 or 1).
struct ActionFrame {
    std::array<float, kActionCount> value{};
    std::array<bool, kActionCount> analog{}; // strongest source was an analog axis
    bool operator==(const ActionFrame&) const = default;
};

class InputState {
public:
    static constexpr float kDownThreshold = 0.5f;
    float value(Action a) const { return cur_.value[idx(a)]; }
    bool analog(Action a) const { return cur_.analog[idx(a)]; }
    bool down(Action a) const { return value(a) >= kDownThreshold; }
    bool pressed(Action a) const { return down(a) && prev_.value[idx(a)] < kDownThreshold; }
    bool released(Action a) const { return !down(a) && prev_.value[idx(a)] >= kDownThreshold; }
    float throttle() const { return value(Action::Accelerate); }
    float brake() const { return value(Action::Brake); }
    float steer() const { return value(Action::SteerRight) - value(Action::SteerLeft); } // -1 left .. +1 right
    const ActionFrame& frame() const { return cur_; }
    std::uint64_t tick() const { return tick_; }

    void advance(const ActionFrame& f)
    {
        prev_ = cur_;
        cur_ = f;
        ++tick_;
    }

private:
    ActionFrame cur_, prev_;
    std::uint64_t tick_ = 0;
};

struct InputRecording {
    std::vector<ActionFrame> frames;
    // Binary: "HRIR", u32 version 1, u32 actionCount, u32 frames, then per frame actionCount f32 + u32 analog mask.
    bool save(const std::filesystem::path& p, std::string& error) const;
    static std::optional<InputRecording> load(const std::filesystem::path& p, std::string& error);
};

struct Tuning {
    float steeringDeadzone = 0.05f;
    float pedalDeadzone = 0.02f;
    float steeringSensitivity = 1.0f; // gain on analog steering
    static Tuning from(const core::Settings& s);
};

struct DeviceInfo {
    std::uint32_t id = 0; // SDL_JoystickID
    std::string guid, name;
    bool gamepad = false; // opened through SDL_Gamepad (mapped buttons/axes)
    int axes = 0, buttons = 0, hats = 0;
};

// False for pseudo joysticks SDL exposes (e.g. a keyboard's media-key / system-control interface): a usable
// controller is a gamepad or a stick/wheel with at least two axes.
inline bool isDrivingController(const DeviceInfo& d) { return d.gamepad || d.axes >= 2; }

class InputSystem {
public:
    explicit InputSystem(InputConfig cfg = InputConfig::defaults(), Tuning t = {});
    ~InputSystem();
    InputSystem(const InputSystem&) = delete;
    InputSystem& operator=(const InputSystem&) = delete;

    InputConfig& config() { return cfg_; }
    const InputConfig& config() const { return cfg_; }
    void setTuning(const Tuning& t) { tuning_ = t; }
    // Reopens devices so a changed config.controller (gamepad vs raw joystick interpretation) takes effect.
    void reopenDevices();

    // Feed every SDL event (keys, mouse buttons, focus loss, joystick hotplug).
    void handleEvent(const SDL_Event& e);
    bool keyDown(int scancode) const { return scancode >= 0 && std::size_t(scancode) < keys_.size() && keys_[scancode]; }
    // Opens joysticks/gamepads already attached (requires SDL joystick+gamepad subsystems).
    void openAttachedDevices();
    std::vector<DeviceInfo> devices() const;
    std::optional<int> rawAxis(const std::string& guid, int axis) const;

    // Computes the frame for the next sim tick (live devices, or the playback recording) and applies injections.
    const InputState& tick();
    const InputState& state() const { return state_; }

    // Forces an action value for the next `ticks` ticks (self-tests, scripted demos).
    void inject(Action a, float value, int ticks);
    void clearInjections();

    void startRecording();
    InputRecording stopRecording();
    bool recording() const { return recording_; }
    // Replays frames instead of live input; returns to live input after the last frame.
    void play(InputRecording r);
    bool playing() const { return playPos_ < playback_.frames.size(); }

    // Start at rest. Sweep both directions for a centred axis, or press a separate (Full) pedal, then release.
    static constexpr int kCalibrationTravel = 8192;
    static constexpr int kCalibrationRest = 2048;
    bool beginCalibration(const std::string& guid, int axis, AxisMode mode = AxisMode::Positive);
    std::optional<AxisCalibration> calibrationProgress() const;
    std::optional<AxisCalibration> endCalibration(bool commit = true); // false: stage without changing config
    void cancelCalibration() { calibrating_.reset(); }
    float previewAxis(const AxisCalibration& cal, int raw, AxisMode mode, Action action) const;

    // The retail game never starts its force-feedback effects (input.md §1); only call this for opt-in extras.
    bool rumble(float low, float high, std::uint32_t ms);

    // Snapshot resting positions before listening. A captured raw pedal can also set its range and inversion.
    void beginCapture();
    std::optional<Binding> capture(const SDL_Event& e, Action action);
    void cancelCapture();

private:
    struct Device;
    void open(std::uint32_t id);
    void close(std::uint32_t id);
    float sample(const Binding& b, Action a) const;
    ActionFrame live() const;

    InputConfig cfg_;
    Tuning tuning_;
    InputState state_;
    std::vector<std::unique_ptr<Device>> devices_;
    std::bitset<512> keys_; // SDL_SCANCODE_COUNT
    std::bitset<8> mouse_;
    struct Injection {
        float value;
        int ticks;
    };
    std::array<std::optional<Injection>, kActionCount> inject_;
    bool recording_ = false;
    InputRecording rec_;
    InputRecording playback_;
    std::size_t playPos_ = 0;
    struct Calibrating {
        std::string guid;
        int axis;
        AxisMode mode;
        AxisCalibration cal;
    };
    std::optional<Calibrating> calibrating_;
};

} // namespace hr::input
