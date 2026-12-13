// Controls 0x02 (screens/controls.md). Bindings live in hr_input's InputConfig (saved to input.json); the original
// option slots (controller type 2, sensitivity 3, key DIKs 0x12..0x23) are mirrored so SETTINGS.CFG stays faithful.
#include <algorithm>
#include <cmath>
#include <format>

#include <SDL3/SDL_events.h>

#include "core/log.h"
#include "input/input_system.h"
#include "save/settings_cfg.h"
#include "ui/screens/screens.h"

namespace hr::ui {

namespace {

using input::Action;
using input::Binding;
using input::Source;

constexpr std::uint32_t kCalibrate = 0x02000000;
constexpr int kActions = 12;                                                                     // k_NumControlActions (0x48a630)
constexpr int kActionOpt[kActions] = {0x12, 0x13, 0x14, 0x16, 0x1f, 0x21, 0x1b, 0x1c, 0x22, 0x1a, 0x19, 0x23}; // k_ControlActionOptionIdx 0x48a634
constexpr int kLeftRid[10] = {16, 18, 20, 23, 25, 27, 30, 32, 34, 36};                           // k_ControlsLabelRids (0x48a6bc)
constexpr std::uint8_t kRowKeys[10] = {0xc0, 0xbc, 0xba, 0xb8, 0xb4, 0xb0, 0xac, 0xa8, 0xa4, 0xa0};
constexpr std::uint8_t kBarKeys[10] = {0xec, 0xe8, 0xe4, 0xe0, 0xdc, 0xd8, 0xd4, 0xd0, 0xcc, 0xc8};

struct KeyGlyph {
    int dik;
    const char* file;
};
// Element indices 14..42 in registration order (enter 00436600) and their DIK (hash +0x3c0).
constexpr KeyGlyph kGlyphs[] = {
    {0x3b, "f1"}, {0x3c, "f2"}, {0x3d, "f3"}, {0x3e, "f4"}, {0x3f, "f5"}, {0x40, "f6"}, {0x41, "f7"},
    {0x42, "f8"}, {0x43, "f9"}, {0x44, "f10"}, {0x57, "f11"}, {0x58, "f12"}, {0x1d, "ctrl"}, {0x38, "alt"},
    {0x2a, "shift"}, {0x39, "space"}, {0x0f, "tab"}, {0xc8, "up_arrow"}, {0xd0, "dn_arrow"}, {0xcb, "lt_arrow"},
    {0xcd, "rt_arrow"}, {0xc9, "pgup"}, {0xd1, "pgdn"}, {0xd2, "ins"}, {0xc7, "home"}, {0xd3, "del"},
    {0xcf, "end"}, {0x0e, "bksp"}, {0x1c, "enter"},
};

int glyphIndex(int dik)
{
    for (std::size_t i = 0; i < std::size(kGlyphs); ++i)
        if (kGlyphs[i].dik == dik) return 14 + static_cast<int>(i);
    return -1;
}

// Controller name of a binding in the original wording (controls.md §6), by controller type (option 2).
std::string controllerName(const Binding& b, int type)
{
    static constexpr const char* kPad[] = {"PadA", "PadB", "PadX", "PadY"};
    static constexpr const char* kWheel[] = {"WheelA", "WheelB", "WheelC", "WheelX",
                                             "WheelY", "WheelZ", "WheelL", "WheelR"};
    if (type == 2) {
        switch (b.source) {
        case Source::PadButton:
            if (b.code >= 0 && b.code < 4) return kPad[b.code];
            if (b.code == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) return "PadL";
            if (b.code == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) return "PadR";
            if (b.code == SDL_GAMEPAD_BUTTON_DPAD_UP) return "PadUp";
            if (b.code == SDL_GAMEPAD_BUTTON_DPAD_DOWN) return "PadDown";
            if (b.code == SDL_GAMEPAD_BUTTON_DPAD_LEFT) return "PadLeft";
            if (b.code == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) return "PadRight";
            return std::format("Button{}", b.code + 1);
        case Source::PadAxis:
            if (b.code == SDL_GAMEPAD_AXIS_LEFTY) return b.mode == input::AxisMode::Negative ? "PadUp" : "PadDown";
            if (b.code == SDL_GAMEPAD_AXIS_LEFTX) return b.mode == input::AxisMode::Negative ? "PadLeft" : "PadRight";
            if (b.code == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) return "PadLT";
            if (b.code == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) return "PadRT";
            return std::format("PadAxis{}", b.code);
        default: return {};
        }
    }
    if (type == 1 || type == 3) {
        const bool wheel = type == 3;
        switch (b.source) {
        case Source::JoyButton:
            if (wheel && b.code >= 0 && b.code < 8) return kWheel[b.code];
            return std::format("Button{}", b.code + 1);
        case Source::JoyAxis:
            if (b.mode == input::AxisMode::Full) return std::format("Axis{}", b.code + 1);
            if (b.code == 1) // lY < 0 = option 0x2c (JoyUp / R.Pedal), lY > 0 = 0x2d (JoyDown / L.Pedal)
                return b.mode == input::AxisMode::Negative ? (wheel ? "R.Pedal" : "JoyUp") : (wheel ? "L.Pedal" : "JoyDown");
            if (b.code == 0) return b.mode == input::AxisMode::Negative ? "JoyLeft" : "JoyRight";
            return std::format("Axis{}", b.code + 1);
        case Source::JoyHat:
            return b.hat == SDL_HAT_UP ? "JoyUp" : b.hat == SDL_HAT_DOWN ? "JoyDown" : b.hat == SDL_HAT_LEFT ? "JoyLeft"
                                                                                                             : "JoyRight";
        default: return {};
        }
    }
    return {};
}

bool forType(const Binding& b, int type)
{
    if (type == 2) return b.source == Source::PadButton || b.source == Source::PadAxis;
    if (type == 1 || type == 3)
        return b.source == Source::JoyButton || b.source == Source::JoyAxis || b.source == Source::JoyHat;
    return false;
}

class ControlsScreen final : public Screen {
public:
    explicit ControlsScreen(MenuSystem& m)
        : Screen(m, screen_id::Controls, "menu\\controller\\controls_background.jpg",
                 "menu\\controller\\controls_hit.tga", "menu\\controller\\controls_ref.tga")
    {
    }

    void enter() override // 00436600
    {
        load();
        addStatic("menu\\controller\\controls_joystick_roll.JPG", 0);
        addStatic("menu\\controller\\controls_gamepad_roll.JPG", 0xe);
        addStatic("menu\\controller\\controls_wheel_roll.JPG", 1);
        addStatic("menu\\controller\\controls_none_roll.JPG", 0xf);
        for (int rid = 4; rid <= 13; ++rid)
            addStatic(std::format("menu\\controller\\controls_bar{}.jpg", rid - 3), rid);
        for (const auto& g : kGlyphs) addStatic(std::format("menu\\Font\\HotRod01\\{}.tga", g.file), 0, 0, 0, true);
        addRollover("menu\\controller\\controls_joystick_roll.JPG", 0, 0xff000000);
        addRollover("menu\\controller\\controls_gamepad_roll.JPG", 0xe, 0xf8000000);
        addRollover("menu\\controller\\controls_wheel_roll.JPG", 1, 0xfc000000);
        addRollover("menu\\controller\\controls_none_roll.JPG", 0xf, 0xf4000000);
        addRollover("menu\\controller\\controls_minus_arrow_roll.JPG", 2, 0xf0000000);
        addRollover("menu\\controller\\controls_plus_arrow_roll.JPG", 3, 0xc4000000);
        addRollover("menu\\controller\\controls_up_arrow_roll.jpg", 0x16, 0x9c000000);
        addRollover("menu\\controller\\controls_down_arrow_roll.jpg", 0x1d, 0x98000000);
        addRollover("menu\\controller\\controls_default_roll.JPG", 0x27, 0x94000000);
        addRollover("menu\\controller\\controls_back_roll.JPG", 0x26, 0x90000000);
        addHit({603, 395, 761, 440, kCalibrate >> 8});
        capture_ = -1;
        justBound_ = false;
        scroll_ = 0;
        syncOptions();
    }

    void drawStatics() override // 004357a0
    {
        auto& o = menu_.options();
        static constexpr int kSel[] = {3, 0, 1, 2};
        drawElement(kSel[std::min<std::uint32_t>(o.get(opt::Controller), 3)]);
        for (std::uint32_t i = 0; i <= o.get(opt::Sensitivity) && i < 10; ++i) drawElement(4 + static_cast<int>(i));
        Screen::drawStatics();
    }

    void hover(std::uint32_t key, int dx, int dy) override
    {
        Screen::hover(key, dx, dy);
        const bool hot = key == kCalibrate && capture_ < 0;
        if (hot && lastHover_ != key) menu_.playSound(3);
        if (hot || lastHover_ == kCalibrate) lastHover_ = key;
        auto& p = menu_.painter();
        p.fill(607, 399, 159, 46, {0, 0, 0, 0.55f});
        p.fill(603, 395, 159, 46, hot ? glm::vec4{1, 0.23f, 0.12f, 1} : glm::vec4{0.93f, 0.11f, 0.13f, 1});
        const int x = 682 - textWidth(0, "Calibrate") / 2;
        if (!hot) print(0, x + 2, 411, "Calibrate", {0, 0, 0, 0.8f});
        print(0, x, 409, "Calibrate", {1, 1, 1, 1});
    }

    void click(std::uint32_t key) override // 00435d40
    {
        auto& o = menu_.options();
        const std::uint8_t k = static_cast<std::uint8_t>(key >> 24);
        for (int b = 0; b < 10; ++b)
            if (k == kBarKeys[b]) {
                cancelCapture();
                setSensitivity(b);
                return;
            }
        for (int r = 0; r < 10; ++r)
            if (k == kRowKeys[r]) {
                capture_ = scroll_ + r;
                if (auto* in = menu_.services().input) in->beginCapture();
                return;
            }
        if (capture_ >= 0) return; // capture active: every registered button is ignored
        if (key == kCalibrate) return menu_.switchTo(screen_id::Calibration);
        if (genericClick(key)) return;
        const int i = elementByKey(key);
        if (i < 0) return;
        switch (elements()[static_cast<std::size_t>(i)].rid) {
        case 0: setController(1); break;
        case 1: setController(3); break;
        case 0xe: setController(2); break;
        case 0xf: setController(0); break;
        case 2: if (o.get(opt::Sensitivity) != 0) setSensitivity(static_cast<int>(o.get(opt::Sensitivity)) - 1); break;
        case 3: if (o.get(opt::Sensitivity) < 9) setSensitivity(static_cast<int>(o.get(opt::Sensitivity)) + 1); break;
        case 0x16: if (scroll_ > 0) --scroll_; break;
        case 0x1d: if (scroll_ < 2) ++scroll_; break;
        case 0x26: back(); break;
        case 0x27: { // cpGameOptions::resetKeyBindings (0x4163b0): default key + controller bindings
            capture_ = -1;
            auto& c = config();
            c.bindings = input::InputConfig::defaults().bindings;
            syncOptions();
            break;
        }
        default: break;
        }
    }

    void update() override // 004365a0
    {
        auto& kb = menu_.keyboard();
        if (justBound_) { // A/B can also generate menu accept/back on this tick.
            justBound_ = false;
            menu_.clearLeftClick();
            kb.consume(dik::Escape);
        } else if (kb.consume(dik::Escape)) {
            if (capture_ >= 0) cancelCapture();
            else back();
        } else if (capture_ < 0 && (kb.consume(dik::Enter) || kb.consume(dik::KpEnter))) {
            menu_.injectClick();
        }
    }

    void onEvent(const SDL_Event& e) override // Controls_PollControllerCapture (0x437fd0) / Controls_AssignActionCode (0x4380f0): controller capture
    {
        if (capture_ < 0 || !menu_.services().input) return;
        const auto a = static_cast<Action>(capture_);
        auto b = menu_.services().input->capture(e, a);
        if (!b || b->source == Source::Key || b->source == Source::Mouse) return;
        auto& c = config();
        const auto& list = c.bindings[input::idx(a)];
        const auto slot = std::ranges::find_if(list, [&](const Binding& old) {
            return old.source == b->source && (old.device.empty() || old.device == b->device);
        });
        input::bind(c, a, static_cast<std::size_t>(slot - list.begin()), *b, input::BindPolicy::Replace);
        cancelCapture();
        justBound_ = true;
    }

    void frame(std::uint32_t) override // 00435a30 then 00437180
    {
        auto& kb = menu_.keyboard();
        if (capture_ >= 0) {
            int got = 0;
            for (int k = 0; k < 256; ++k) {
                if (k == dik::Escape || !kb.pending(k)) continue;
                const char ch = dikChar(k);
                if (glyphIndex(k) < 0 && !(ch && menu_.font(0).hasGlyph(static_cast<unsigned char>(ch)))) continue;
                kb.consume(k);
                got = k; // later keys in the same frame overwrite
            }
            if (got) {
                bindKey(capture_, got);
                cancelCapture();
            }
            if (kb.consume(dik::Escape)) cancelCapture();
        }
        drawList();
    }

    void leave() override
    {
        if (menu_.initialising()) return;
        cancelCapture();
        const auto& p = menu_.services().inputConfigPath;
        std::string err;
        if (!p.empty() && !input::saveInputConfig(p, config(), err)) core::log::error("controls: {}", err);
    }

private:
    input::InputConfig& config() { return menu_.services().input ? menu_.services().input->config() : local_; }

    void cancelCapture()
    {
        if (capture_ >= 0 && menu_.services().input) menu_.services().input->cancelCapture();
        capture_ = -1;
    }

    int keyDik(int action)
    {
        for (const auto& b : config().bindings[static_cast<std::size_t>(action)])
            if (b.source == Source::Key) return dikFromScancode(b.code);
        return 0;
    }

    // Mirrors InputConfig into the original option slots (controller type, sensitivity, key DIKs).
    void syncOptions()
    {
        auto& o = menu_.options();
        auto& c = config();
        if (c.controller != input::ControllerType::Auto) o.set(opt::Controller, static_cast<std::uint32_t>(c.controller));
        o.set(opt::Sensitivity, static_cast<std::uint32_t>(std::clamp(c.sensitivity, 0, 9)));
        for (int a = 0; a < kActions; ++a) o.set(kActionOpt[a], static_cast<std::uint32_t>(keyDik(a)));
    }

    void setController(int type)
    {
        menu_.options().set(opt::Controller, static_cast<std::uint32_t>(type));
        config().controller = static_cast<input::ControllerType>(type);
        if (menu_.services().input) menu_.services().input->reopenDevices();
    }

    void setSensitivity(int s)
    {
        menu_.options().set(opt::Sensitivity, static_cast<std::uint32_t>(s));
        config().sensitivity = s;
    }

    void bindKey(int action, int dk) // capture step 3/4: swap with the action that had the key
    {
        auto& c = config();
        const auto a = static_cast<Action>(action);
        auto& list = c.bindings[input::idx(a)];
        std::size_t slot = list.size();
        for (std::size_t s = 0; s < list.size(); ++s)
            if (list[s].source == Source::Key) {
                slot = s;
                break;
            }
        Binding b;
        b.source = Source::Key;
        b.code = scancodeFromDik(dk);
        input::bind(c, a, slot, b, input::BindPolicy::Swap);
        syncOptions();
    }

    void back()
    {
        capture_ = -1;
        menu_.switchTo(screen_id::Options);
    }

    void drawList() // 00437180
    {
        const double blink = std::sin(menu_.time() * 1000.0 * 0.01);
        const int type = static_cast<int>(menu_.options().get(opt::Controller));
        for (int r = 0; r < 10; ++r) {
            const int a = r + scroll_;
            if (a >= kActions) break;
            const auto& L = ref(kLeftRid[r]);
            const auto& K = ref(kLeftRid[r] + 1);
            print(a == capture_ ? 2 : 0, static_cast<int>(L.x0) + 4, static_cast<int>(L.y0) + 4,
                  input::actionLabel(static_cast<Action>(a)));
            if (a == capture_ && blink <= 0) continue;
            const int v = keyDik(a);
            const int kx = static_cast<int>(K.x0) + 4, ky = static_cast<int>(K.y0) + 4;
            int w = 0;
            if (const int gi = glyphIndex(v); gi >= 0) {
                const auto* t = menu_.painter().texture(elements()[static_cast<std::size_t>(gi)].image);
                drawElementAt(gi, kx, ky);
                w = (t ? t->width : 0) + 4;
            } else {
                std::string s;
                if (kActionOpt[a] == 0x21) s = "Esc";
                else if (const char ch = dikChar(v)) s = std::string(1, ch);
                print(0, kx, ky, s);
                w = textWidth(0, s) + 4;
            }
            const Binding* shown = nullptr;
            for (const auto& b : config().bindings[static_cast<std::size_t>(a)]) {
                if (!forType(b, type)) continue;
                if (!shown || b.source == Source::JoyAxis) shown = &b;
            }
            if (shown) print(0, kx + w, ky, " & " + controllerName(*shown, type));
        }
    }

    int capture_ = -1; // index of the capturing action (+0x384.. flags, +0x3b4)
    bool justBound_ = false;
    int scroll_ = 0;   // +0x3bc
    input::InputConfig local_ = input::InputConfig::defaults();
};

} // namespace

std::unique_ptr<Screen> makeControlsScreen(MenuSystem& m) { return std::make_unique<ControlsScreen>(m); }

} // namespace hr::ui
