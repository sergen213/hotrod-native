// Controls > Calibrate. All edits, including finished axes of a multi-axis run, stay local until Save.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include <SDL3/SDL_events.h>

#include "core/log.h"
#include "core/settings.h"
#include "input/input_system.h"
#include "ui/screens/screens.h"

namespace hr::ui {
namespace {

using input::Action;
using input::AxisMode;
using input::InputSystem;
constexpr int kThrottle = 0, kBrake = 1, kSteer = 2;
constexpr std::array kAction{Action::Accelerate, Action::Brake, Action::SteerLeft};
constexpr std::array kLabel{"Throttle", "Brake", "Steering"};
constexpr glm::vec4 kWhite{1, 1, 1, 1}, kGold{1, 0.78f, 0.28f, 1}, kMuted{0.7f, 0.76f, 0.84f, 1};
constexpr glm::vec4 kRed{0.93f, 0.11f, 0.13f, 1}, kBlue{0.12f, 0.2f, 0.32f, 1};
constexpr std::array<glm::vec4, 3> kBar{{{0.24f, 0.88f, 0.55f, 1}, {1, 0.46f, 0.23f, 1}, {0.25f, 0.72f, 1, 1}}};

enum Button { Cancel, Reset, Start, Save, Separate, Combined, FirstRow };
enum Field { Device, Previous, Next, Invert, Less, More, Fields };
constexpr int top(int row) { return 221 + 61 * row; }

struct Channel {
    std::string guid; // empty: skip this control
    int axis = 0;
    input::AxisCalibration cal;
};

class CalibrationScreen final : public Screen {
public:
    explicit CalibrationScreen(MenuSystem& m)
        : Screen(m, screen_id::Calibration, std::string(screenBackdrop(screen_id::Calibration)), {}, {}) {}

    void enter() override
    {
        load();
        auto hit = [&](unsigned x, unsigned y, unsigned w, unsigned h) {
            addHit({x, y, x + w - 1, y + h - 1, static_cast<unsigned>(hits().size() + 1) << 16});
        };
        hit(40, 511, 122, 42);
        hit(176, 511, 110, 42);
        hit(312, 511, 175, 42);
        hit(605, 511, 155, 42);
        hit(472, 144, 135, 34);
        hit(614, 144, 146, 34);
        for (int i = 0; i < 3; ++i) {
            const int y = top(i);
            hit(136, y, 174, 34);
            hit(320, y, 29, 34);
            hit(383, y, 29, 34);
            hit(603, y, 56, 34);
            hit(668, y, 27, 34);
            hit(733, y, 27, 34);
        }
        if (!menu_.initialising()) reset();
    }

    void leave() override
    {
        if (active_ >= 0) input()->cancelCalibration();
        active_ = -1;
    }

    void onEvent(const SDL_Event& e) override
    {
        if (e.type == SDL_EVENT_JOYSTICK_ADDED || e.type == SDL_EVENT_JOYSTICK_REMOVED) {
            refreshDevices();
            if (devices_.empty() || disconnected()) {
                stop("Device disconnected. Reconnect it or choose another device.");
            } else if (std::ranges::all_of(rows_, [](const Channel& r) { return r.guid.empty(); })) {
                reset();
            } else if (const auto why = invalid(); !why.empty()) {
                stop(why);
            } else {
                message_ = {};
            }
        }
        if (active_ >= 0 && e.type == SDL_EVENT_WINDOW_FOCUS_LOST) stop("Calibration stopped. Start again when ready.");
    }

    void update() override
    {
        auto& kb = menu_.keyboard();
        if (kb.consume(dik::Escape)) {
            menu_.clearLeftClick();
            return menu_.switchTo(screen_id::Controls);
        }
        if (kb.consume(dik::Enter) || kb.consume(dik::KpEnter)) menu_.injectClick();
        if (active_ >= 0) advance();
    }

    void click(std::uint32_t key) override
    {
        const int id = static_cast<int>(key >> 24) - 1;
        if (id == Cancel) return menu_.switchTo(screen_id::Controls);
        if (id == Reset) return reset();
        if (!input()) return;
        if (active_ >= 0) {
            if (id == Start) stop("Calibration stopped. Start again when ready.");
            return;
        }
        if (id == Save) {
            if (ready_ && !disconnected()) save();
            return;
        }
        if (id == Start) {
            if (const auto why = invalid(); !why.empty()) return stop(why);
            ready_ = false;
            message_ = {};
            return begin(0);
        }
        if (id == Combined || id == Separate) {
            if (combined_ == (id == Combined)) return;
            combined_ = id == Combined;
            if (!combined_ && rows_[kBrake].guid == rows_[kThrottle].guid && rows_[kBrake].axis == rows_[kThrottle].axis)
                cycleAxis(kBrake, 1);
            stop({});
            return;
        }
        const int i = (id - FirstRow) / Fields;
        if (i < 0 || i >= 3 || linked(i)) return;
        auto& r = rows_[i];
        const int field = (id - FirstRow) % Fields;
        if (field == Device) {
            auto d = device(r);
            if (d == devices_.end()) d = devices_.begin();
            else ++d;
            r.guid = d == devices_.end() ? "" : d->guid;
            if (d != devices_.end()) r.axis = std::min(r.axis, d->axes - 1);
            loadAxis(r);
            return stop({});
        }
        if (device(r) == devices_.end()) return;
        if (field == Previous || field == Next) {
            cycleAxis(i, field == Previous ? -1 : 1);
            return stop({});
        }
        if (field == Invert) r.cal.invert = !r.cal.invert;
        if (field == Less || field == More)
            r.cal.deadzone = std::clamp(deadzone(i) + (field == Less ? -1 : 1), 0, 95) * 0.01f;
    }

    void hover(std::uint32_t key, int, int) override
    {
        if (key && lastHover_ != key) menu_.playSound(3);
        lastHover_ = key;
    }

    void frame(std::uint32_t) override
    {
        auto& p = menu_.painter();
        p.fill(20, 124, 760, 449, {0.035f, 0.04f, 0.09f, 1});
        for (int y : {121, 569}) p.drawRegion(p.texture(backdrop()), 320, 2, 460, 30, 20, y, false, 760, 8);
        print(0, 40, 153, "Wheel & Pedal Calibration", kGold);
        const bool idle = active_ < 0;
        button(Separate, "Separate", idle, !combined_);
        button(Combined, "Combined", idle, combined_);
        print(1, 40, 196, "Control", kMuted);
        print(1, 136, 196, "Device - click to cycle", kMuted);
        print(1, 352, 196, "Axis", kMuted);
        print(1, 426, 196, "Live input", kMuted);
        print(1, 609, 196, "Invert", kMuted);
        print(1, 684, 196, "Deadzone", kMuted);
        for (int i = 0; i < 3; ++i) drawRow(i);
        p.fill(40, 405, 720, 84, {0.07f, 0.1f, 0.17f, 1});
        p.fill(40, 405, 4, 84, kGold);
        print(0, 56, 421, instruction(), kWhite);
        print(1, 56, 455, hint(), kMuted);
        button(Cancel, "Cancel");
        button(Reset, "Reset");
        button(Start, idle ? "Start" : "Stop", !devices_.empty(), !ready_);
        button(Save, "Save", ready_, true);
    }

private:
    InputSystem* input() const { return menu_.services().input; }
    bool linked(int i) const { return combined_ && i == kBrake; }
    const Channel& channel(int i) const { return rows_[linked(i) ? kThrottle : i]; }
    std::vector<input::DeviceInfo>::const_iterator device(const Channel& r) const
    {
        return std::ranges::find(devices_, r.guid, &input::DeviceInfo::guid);
    }
    void refreshDevices()
    {
        devices_.clear();
        if (!input()) return;
        devices_ = input()->devices();
        std::erase_if(devices_, [](const auto& d) { return d.axes <= 0; });
    }

    bool disconnected() const
    {
        for (int i = 0; i < 3; ++i) {
            const auto& r = channel(i);
            if (!r.guid.empty() && !input()->rawAxis(r.guid, r.axis)) return true;
        }
        return false;
    }

    std::string_view invalid() const
    {
        if (devices_.empty()) return "Connect a wheel or pedals to get started.";
        if (disconnected()) return "Device disconnected. Reconnect it or choose another device.";
        bool selected = false;
        for (int i = 0; i < 3; ++i) {
            const auto& r = rows_[i];
            if (linked(i) || r.guid.empty()) continue;
            selected = true;
            if (std::ranges::count(devices_, r.guid, &input::DeviceInfo::guid) > 1)
                return "Identical devices detected. Connect one at a time.";
            for (int j = 0; j < i; ++j)
                if (!linked(j) && rows_[j].guid == r.guid && rows_[j].axis == r.axis)
                    return "Choose different axes or use Combined for shared pedals.";
        }
        return selected ? "" : "Choose a device for at least one control.";
    }

    void loadAxis(Channel& r)
    {
        const auto* saved = input()->config().findCalibration(r.guid, r.axis);
        r.cal = saved ? *saved : input::AxisCalibration{};
    }

    void cycleAxis(int i, int delta)
    {
        auto& r = rows_[i];
        if (const auto d = device(r); d != devices_.end()) {
            r.axis = (r.axis + d->axes + delta) % d->axes;
            loadAxis(r);
        }
    }

    void reset()
    {
        stop({});
        refreshDevices();
        rows_ = {};
        combined_ = false;
        if (devices_.empty()) return;
        const auto& cfg = input()->config();
        bool saved = true;
        auto first = std::ranges::find_if(devices_, [](const auto& d) { return !d.gamepad && d.axes >= 2; });
        if (first == devices_.end()) first = devices_.begin();
        for (int i = 0; i < 3; ++i) {
            auto& r = rows_[i];
            if (i != kSteer || first->axes >= 2) {
                r.guid = first->guid;
                r.axis = i == kSteer ? 0 : std::min(i + 1, first->axes - 1);
            }
            bool calibrated = false;
            for (const auto& b : cfg.bindings[input::idx(kAction[i])]) {
                if (b.source != input::Source::JoyAxis) continue;
                const auto& guid = b.device.empty() ? first->guid : b.device;
                if (input()->rawAxis(guid, b.code)) {
                    r.guid = guid;
                    r.axis = b.code;
                    calibrated = cfg.findCalibration(guid, b.code) != nullptr;
                }
            }
            loadAxis(r);
            if (!r.guid.empty() && !calibrated) saved = false;
        }
        combined_ = rows_[0].guid == rows_[1].guid && rows_[0].axis == rows_[1].axis;
        ready_ = saved && invalid().empty();
    }

    void stop(std::string_view reason)
    {
        if (active_ >= 0) input()->cancelCalibration();
        active_ = -1;
        ready_ = false;
        message_ = reason;
    }

    void begin(int i)
    {
        while (i < 3 && (linked(i) || rows_[i].guid.empty())) ++i;
        if (i == 3) {
            active_ = -1;
            ready_ = true;
            return;
        }
        active_ = i;
        firstDirection_ = 0;
        second_ = false;
        const auto& r = rows_[i];
        const auto mode = i == kSteer || combined_ ? AxisMode::Negative : AxisMode::Full;
        if (!input()->beginCalibration(r.guid, r.axis, mode)) stop("Cannot read this axis. Check the device and try again.");
    }

    void advance()
    {
        auto& r = rows_[active_];
        const auto progress = input()->calibrationProgress();
        const auto raw = input()->rawAxis(r.guid, r.axis);
        if (!raw || !progress) return stop("Device disconnected. Reconnect it and start again.");
        const int delta = *raw - progress->center;
        if (firstDirection_ == 0) {
            if (std::abs(delta) >= InputSystem::kCalibrationTravel) firstDirection_ = delta > 0 ? 1 : -1;
            return;
        }
        const bool both = active_ == kSteer || combined_;
        if (both && !second_) {
            if (delta * firstDirection_ <= -InputSystem::kCalibrationTravel) second_ = true;
            return;
        }
        if (std::abs(delta) > InputSystem::kCalibrationRest) return;
        auto result = input()->endCalibration(false);
        if (!result) return stop("Invalid travel. Check the layout and start again.");
        if (both) result->invert = firstDirection_ > 0; // first movement is left or throttle
        result->deadzone = r.cal.deadzone;
        r.cal = *result;
        begin(active_ + 1);
    }

    void save()
    {
        if (const auto why = invalid(); !why.empty()) return stop(why);
        auto cfg = input()->config();
        cfg.controller = input::ControllerType::Wheel;
        auto assign = [&](Action action, const Channel& r, AxisMode mode) {
            auto& list = cfg.bindings[input::idx(action)];
            std::erase_if(list, [&](const auto& b) {
                return b.source == input::Source::JoyAxis && (b.device.empty() || b.device == r.guid);
            });
            const input::Binding b{input::Source::JoyAxis, r.axis, mode, 0, r.guid};
            input::bind(cfg, action, list.size(), b, input::BindPolicy::Replace);
        };
        for (int i = 0; i < 3; ++i) {
            const auto& r = channel(i);
            if (r.guid.empty()) continue;
            cfg.calibration[r.guid][r.axis] = r.cal;
            assign(kAction[i], r, mode(i));
            if (i == kSteer) assign(Action::SteerRight, r, AxisMode::Positive);
        }
        const auto& path = menu_.services().inputConfigPath;
        std::string error;
        if (!path.empty() && !input::saveInputConfig(path, cfg, error)) {
            core::log::error("calibration: {}", error);
            message_ = "Could not save input.json. Check permissions and retry.";
            return;
        }
        const bool reopen = input()->config().controller != cfg.controller;
        input()->config() = std::move(cfg);
        if (reopen) input()->reopenDevices();
        menu_.switchTo(screen_id::Controls);
    }

    std::string_view instruction() const
    {
        if (!message_.empty()) return message_;
        if (ready_) return "Check the bars, adjust settings and save.";
        if (active_ == kSteer) {
            if (firstDirection_ == 0) return "Turn fully left.";
            return second_ ? "Return the wheel to center." : "Now turn fully right.";
        }
        if (active_ == kThrottle && combined_) {
            if (firstDirection_ == 0) return "Press the throttle fully, then release it.";
            return second_ ? "Release the brake." : "Press the brake fully with the throttle released.";
        }
        if (active_ == kThrottle) return firstDirection_ ? "Release the throttle after full travel." : "Press the throttle fully.";
        if (active_ == kBrake) return firstDirection_ ? "Release the brake after full travel." : "Press the brake fully.";
        if (auto why = invalid(); !why.empty()) return why;
        return "Release both pedals, center the wheel and press Start.";
    }

    std::string_view hint() const
    {
        if (active_ >= 0) return "Use the full range. Direction is detected automatically. Stop to change axes.";
        if (ready_) return "Save switches to Wheel mode. Reset restores saved values. Cancel discards edits.";
        return "Choose Skip to keep a control unchanged. Combined pedals use one shared axis.";
    }

    AxisMode mode(int i) const
    {
        if (i != kSteer && !combined_) return AxisMode::Full;
        return i == kBrake ? AxisMode::Positive : AxisMode::Negative;
    }

    int deadzone(int i) const
    {
        float zone = channel(i).cal.deadzone;
        if (zone < 0) {
            const auto* s = menu_.services().settings;
            const auto t = s ? input::Tuning::from(*s) : input::Tuning{};
            zone = i == kSteer ? t.steeringDeadzone : t.pedalDeadzone;
        }
        return static_cast<int>(std::lround(zone * 100));
    }

    void button(int id, std::string_view text, bool enabled = true, bool accent = false)
    {
        const auto& b = hits()[id];
        const bool hot = enabled && lastHover_ == (static_cast<unsigned>(id + 1) << 24);
        const auto bg = !enabled ? glm::vec4{0.09f, 0.11f, 0.16f, 1} : hot ? kGold : accent ? kRed : kBlue;
        auto& p = menu_.painter();
        p.fill(b.x0, b.y0, b.width(), b.height(), bg);
        const int w = static_cast<int>(b.width());
        const int font = textWidth(0, text) > w - 6 ? 1 : 0;
        while (!text.empty() && textWidth(font, text) > w - 6) text.remove_suffix(1);
        const int x = b.x0 + (w - textWidth(font, text)) / 2;
        print(font, x, b.y0 + b.height() / 2 - (font ? 6 : 8), text, hot ? glm::vec4{0, 0, 0, 1} : enabled ? kWhite : kMuted);
    }

    void drawRow(int i)
    {
        const auto& r = channel(i);
        const auto d = device(r);
        const bool online = d != devices_.end();
        const int y = top(i), base = FirstRow + Fields * i;
        auto& p = menu_.painter();
        if (active_ == i || (linked(i) && active_ == kThrottle)) p.fill(32, y - 8, 736, 50, {0.16f, 0.15f, 0.14f, 1});
        print(0, 40, y + 9, kLabel[i], kBar[i]);
        if (linked(i)) {
            print(0, 147, y + 9, "Shared with throttle", kMuted);
        } else {
            const bool edit = active_ < 0 && online;
            const std::string_view name = online ? std::string_view(d->name) : r.guid.empty() ? "Skip" : "Disconnected";
            button(base + Device, name, active_ < 0);
            button(base + Previous, "-", edit);
            button(base + Next, "+", edit);
            if (online) {
                const auto number = std::to_string(r.axis + 1);
                print(0, 366 - textWidth(0, number) / 2, y + 9, number, kWhite);
            }
            button(base + Invert, r.cal.invert ? "Yes" : "No", edit, r.cal.invert);
            button(base + Less, "-", edit);
            button(base + More, "+", edit);
            const auto zone = std::format("{}%", deadzone(i));
            print(1, 714 - textWidth(1, zone) / 2, y + 11, zone, kWhite);
        }
        p.fill(426, y + 8, 115, 18, {0.16f, 0.19f, 0.24f, 1});
        if (!online) return;
        const auto raw = input()->rawAxis(r.guid, r.axis);
        if (!raw) return;
        float value = input()->previewAxis(r.cal, *raw, mode(i), kAction[i]);
        if (i == kSteer) value = input()->previewAxis(r.cal, *raw, AxisMode::Positive, Action::SteerRight) - value;
        const float width = value * (i == kSteer ? 57 : 115);
        const float origin = i == kSteer ? 483 : 426;
        if (width != 0) p.fill(origin + std::min(0.0f, width), y + 8, std::abs(width), 18, kBar[i]);
        if (i == kSteer) p.fill(origin, y + 5, 2, 24, kWhite);
        print(0, 547, y + 9, std::format("{}%", std::lround(value * 100)), kWhite);
        print(1, 426, y + 33, std::format("Raw {}", *raw), kMuted);
    }

    std::vector<input::DeviceInfo> devices_;
    std::array<Channel, 3> rows_;
    bool combined_ = false, ready_ = false;
    int active_ = -1, firstDirection_ = 0;
    bool second_ = false;
    std::string_view message_;
};

} // namespace

std::unique_ptr<Screen> makeCalibrationScreen(MenuSystem& m) { return std::make_unique<CalibrationScreen>(m); }

} // namespace hr::ui
