#include "input/input_system.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <utility>

#include <SDL3/SDL.h>

#include "core/log.h"
#include "core/settings.h"

namespace hr::input {

namespace hlog = core::log;

struct InputSystem::Device {
    DeviceInfo info;
    SDL_Joystick* joy = nullptr; // owned when pad == nullptr
    SDL_Gamepad* pad = nullptr;
};

namespace {

constexpr char kMagic[4] = {'H', 'R', 'I', 'R'};
constexpr std::uint32_t kVersion = 1;

std::string guidString(SDL_JoystickID id)
{
    char buf[33];
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), buf, sizeof buf);
    return buf;
}

bool isSteer(Action a) { return a == Action::SteerLeft || a == Action::SteerRight; }

const AxisCalibration kDefaultCal{};

} // namespace

Tuning Tuning::from(const core::Settings& s)
{
    return {s.input.steeringDeadzone, s.input.pedalDeadzone, s.input.steeringSensitivity};
}

// shortcut: native-endian (little-endian on every supported target) raw floats; add byte swapping for BE hosts.
bool InputRecording::save(const std::filesystem::path& p, std::string& error) const
{
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    const std::uint32_t hdr[3] = {kVersion, std::uint32_t(kActionCount), std::uint32_t(frames.size())};
    f.write(kMagic, 4).write(reinterpret_cast<const char*>(hdr), sizeof hdr);
    for (const ActionFrame& fr : frames) {
        std::uint32_t mask = 0;
        for (std::size_t i = 0; i < kActionCount; ++i) mask |= std::uint32_t(fr.analog[i]) << i;
        f.write(reinterpret_cast<const char*>(fr.value.data()), sizeof(float) * kActionCount)
            .write(reinterpret_cast<const char*>(&mask), sizeof mask);
    }
    if (!f) error = "cannot write " + p.string();
    return bool(f);
}

std::optional<InputRecording> InputRecording::load(const std::filesystem::path& p, std::string& error)
{
    std::ifstream f(p, std::ios::binary);
    char magic[4];
    std::uint32_t hdr[3];
    if (!f.read(magic, 4).read(reinterpret_cast<char*>(hdr), sizeof hdr) || std::memcmp(magic, kMagic, 4) != 0) {
        error = p.string() + ": not an input recording";
        return std::nullopt;
    }
    if (hdr[0] != kVersion || hdr[1] != kActionCount) {
        error = p.string() + ": unsupported recording version/action count";
        return std::nullopt;
    }
    InputRecording r;
    r.frames.resize(hdr[2]);
    for (ActionFrame& fr : r.frames) {
        std::uint32_t mask = 0;
        f.read(reinterpret_cast<char*>(fr.value.data()), sizeof(float) * kActionCount)
            .read(reinterpret_cast<char*>(&mask), sizeof mask);
        for (std::size_t i = 0; i < kActionCount; ++i) fr.analog[i] = (mask >> i) & 1;
    }
    if (!f) {
        error = p.string() + ": truncated recording";
        return std::nullopt;
    }
    return r;
}

InputSystem::InputSystem(InputConfig cfg, Tuning t) : cfg_(std::move(cfg)), tuning_(t) {}

InputSystem::~InputSystem()
{
    while (!devices_.empty()) close(devices_.back()->info.id);
}

void InputSystem::open(std::uint32_t id)
{
    if (std::ranges::any_of(devices_, [&](auto& d) { return d->info.id == id; })) return;
    auto d = std::make_unique<Device>();
    // Original option 2: joystick/wheel read the raw device; gamepad/auto use SDL's gamepad mapping when one exists.
    const bool raw = cfg_.controller == ControllerType::Joystick || cfg_.controller == ControllerType::Wheel;
    if (!raw && SDL_IsGamepad(id)) {
        d->pad = SDL_OpenGamepad(id);
        d->joy = d->pad ? SDL_GetGamepadJoystick(d->pad) : nullptr;
    } else {
        d->joy = SDL_OpenJoystick(id);
    }
    if (!d->joy) {
        hlog::warn("input: cannot open joystick {}: {}", id, SDL_GetError());
        if (d->pad) SDL_CloseGamepad(d->pad);
        return;
    }
    d->info = {id, guidString(id), SDL_GetJoystickName(d->joy) ? SDL_GetJoystickName(d->joy) : "", d->pad != nullptr,
               SDL_GetNumJoystickAxes(d->joy), SDL_GetNumJoystickButtons(d->joy), SDL_GetNumJoystickHats(d->joy)};
    hlog::info("input: opened {} '{}' ({}) axes={} buttons={} hats={}", d->pad ? "gamepad" : "joystick", d->info.name,
               d->info.guid, d->info.axes, d->info.buttons, d->info.hats);
    devices_.push_back(std::move(d));
}

void InputSystem::close(std::uint32_t id)
{
    auto it = std::ranges::find_if(devices_, [&](auto& d) { return d->info.id == id; });
    if (it == devices_.end()) return;
    if ((*it)->pad) SDL_CloseGamepad((*it)->pad);
    else SDL_CloseJoystick((*it)->joy);
    hlog::info("input: closed '{}'", (*it)->info.name);
    devices_.erase(it);
}

void InputSystem::openAttachedDevices()
{
    int n = 0;
    SDL_JoystickID* ids = SDL_GetJoysticks(&n);
    for (int i = 0; i < n; ++i) open(ids[i]);
    SDL_free(ids);
}

void InputSystem::reopenDevices()
{
    while (!devices_.empty()) close(devices_.back()->info.id);
    openAttachedDevices();
}

std::vector<DeviceInfo> InputSystem::devices() const
{
    std::vector<DeviceInfo> out;
    for (auto& d : devices_) out.push_back(d->info);
    return out;
}

std::optional<int> InputSystem::rawAxis(const std::string& guid, int axis) const
{
    for (auto& d : devices_)
        if (d->info.guid == guid && axis < d->info.axes) return SDL_GetJoystickAxis(d->joy, axis);
    return std::nullopt;
}

void InputSystem::handleEvent(const SDL_Event& e)
{
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (e.key.scancode < keys_.size()) keys_[e.key.scancode] = e.type == SDL_EVENT_KEY_DOWN;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button < mouse_.size()) mouse_[e.button.button] = e.button.down;
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        keys_.reset();
        mouse_.reset();
        break;
    case SDL_EVENT_JOYSTICK_ADDED: open(e.jdevice.which); break;
    case SDL_EVENT_JOYSTICK_REMOVED: close(e.jdevice.which); break;
    default: break;
    }
}

float InputSystem::sample(const Binding& b, Action a) const
{
    if (b.source == Source::Key) return b.code >= 0 && std::size_t(b.code) < keys_.size() && keys_[b.code];
    if (b.source == Source::Mouse) return std::size_t(b.code) < mouse_.size() && mouse_[b.code];
    if (cfg_.controller == ControllerType::None) return 0.0f;
    const bool padSource = b.source == Source::PadButton || b.source == Source::PadAxis;
    float best = 0.0f;
    for (auto& d : devices_) {
        if ((d->pad != nullptr) != padSource || (!b.device.empty() && b.device != d->info.guid)) continue;
        float v = 0.0f;
        switch (b.source) {
        case Source::PadButton: v = SDL_GetGamepadButton(d->pad, SDL_GamepadButton(b.code)); break;
        case Source::PadAxis: v = axisValue(kDefaultCal, SDL_GetGamepadAxis(d->pad, SDL_GamepadAxis(b.code)), b.mode); break;
        case Source::JoyButton: v = SDL_GetJoystickButton(d->joy, b.code); break;
        case Source::JoyHat: v = (SDL_GetJoystickHat(d->joy, b.code) & b.hat) != 0; break;
        case Source::JoyAxis: {
            if (b.code >= d->info.axes) break;
            const AxisCalibration* c = cfg_.findCalibration(d->info.guid, b.code);
            v = axisValue(c ? *c : kDefaultCal, SDL_GetJoystickAxis(d->joy, b.code), b.mode);
            break;
        }
        default: break;
        }
        best = std::max(best, v);
    }
    if (!b.analog()) return best;
    if (isSteer(a))
        return std::min(1.0f, shape(best, tuning_.steeringDeadzone, cfg_.steerExponent) * tuning_.steeringSensitivity);
    return shape(best, tuning_.pedalDeadzone);
}

ActionFrame InputSystem::live() const
{
    ActionFrame f;
    for (std::size_t i = 0; i < kActionCount; ++i)
        for (const Binding& b : cfg_.bindings[i]) {
            const float v = sample(b, static_cast<Action>(i));
            if (v > f.value[i]) {
                f.value[i] = v;
                f.analog[i] = b.analog();
            }
        }
    return f;
}

const InputState& InputSystem::tick()
{
    ActionFrame f = playing() ? playback_.frames[playPos_++] : live();
    if (calibrating_)
        if (auto raw = rawAxis(calibrating_->guid, calibrating_->axis)) calibrating_->cal.observe(*raw);
    for (std::size_t i = 0; i < kActionCount; ++i) {
        auto& inj = inject_[i];
        if (!inj) continue;
        f.value[i] = inj->value;
        f.analog[i] = inj->value > 0.0f && inj->value < 1.0f;
        if (--inj->ticks <= 0) inj.reset();
    }
    if (recording_) rec_.frames.push_back(f);
    state_.advance(f);
    return state_;
}

void InputSystem::inject(Action a, float value, int ticks)
{
    if (ticks > 0) inject_[idx(a)] = Injection{std::clamp(value, 0.0f, 1.0f), ticks};
    else inject_[idx(a)].reset();
}

void InputSystem::clearInjections() { inject_ = {}; }

void InputSystem::startRecording()
{
    rec_ = {};
    recording_ = true;
}

InputRecording InputSystem::stopRecording()
{
    recording_ = false;
    return std::exchange(rec_, {});
}

void InputSystem::play(InputRecording r)
{
    playback_ = std::move(r);
    playPos_ = 0;
}

void InputSystem::beginCalibration(const std::string& guid, int axis)
{
    const int raw = rawAxis(guid, axis).value_or(0);
    AxisCalibration c{raw, raw, raw, false};
    if (auto* old = cfg_.findCalibration(guid, axis)) c.invert = old->invert;
    calibrating_ = Calibrating{guid, axis, c};
}

std::optional<AxisCalibration> InputSystem::endCalibration()
{
    auto c = std::exchange(calibrating_, std::nullopt);
    if (!c || c->cal.min >= c->cal.max) return std::nullopt; // axis never moved
    cfg_.calibration[c->guid][c->axis] = c->cal;
    return c->cal;
}

bool InputSystem::rumble(float low, float high, std::uint32_t ms)
{
    auto u16 = [](float v) { return Uint16(std::clamp(v, 0.0f, 1.0f) * 65535.0f); };
    bool ok = false;
    for (auto& d : devices_) ok |= SDL_RumbleJoystick(d->joy, u16(low), u16(high), ms);
    return ok;
}

std::optional<Binding> InputSystem::capture(const SDL_Event& e) const
{
    auto dev = [&](SDL_JoystickID id) -> const Device* {
        for (auto& d : devices_)
            if (d->info.id == id) return d.get();
        return nullptr;
    };
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
        if (!e.key.repeat) return Binding{Source::Key, int(e.key.scancode), {}, 0, {}};
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: return Binding{Source::Mouse, int(e.button.button), {}, 0, {}};
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: return Binding{Source::PadButton, int(e.gbutton.button), {}, 0, {}};
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (std::abs(int(e.gaxis.value)) > 16384)
            return Binding{Source::PadAxis, int(e.gaxis.axis),
                           e.gaxis.value > 0 ? AxisMode::Positive : AxisMode::Negative, 0, {}};
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        if (auto* d = dev(e.jbutton.which); d && !d->pad) return Binding{Source::JoyButton, int(e.jbutton.button), {}, 0, d->info.guid};
        break;
    case SDL_EVENT_JOYSTICK_HAT_MOTION:
        if (auto* d = dev(e.jhat.which); d && !d->pad && e.jhat.value != SDL_HAT_CENTERED)
            for (std::uint8_t bit : {SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT})
                if (e.jhat.value & bit) return Binding{Source::JoyHat, int(e.jhat.hat), {}, bit, d->info.guid};
        break;
    case SDL_EVENT_JOYSTICK_AXIS_MOTION:
        if (auto* d = dev(e.jaxis.which); d && !d->pad) {
            const AxisCalibration* c = cfg_.findCalibration(d->info.guid, e.jaxis.axis);
            const float s = (c ? *c : kDefaultCal).signedValue(e.jaxis.value);
            if (std::abs(s) > 0.5f)
                return Binding{Source::JoyAxis, int(e.jaxis.axis), s > 0 ? AxisMode::Positive : AxisMode::Negative, 0,
                               d->info.guid};
        }
        break;
    default: break;
    }
    return std::nullopt;
}

} // namespace hr::input
