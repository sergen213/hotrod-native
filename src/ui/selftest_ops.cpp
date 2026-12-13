#include "ui/selftest_ops.h"

#include <algorithm>
#include <cctype>
#include <format>

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_keyboard.h>
#include <nlohmann/json.hpp>

#include "core/image.h"
#include "core/settings.h"
#include "devtools/selftest.h"
#include "game/career.h"
#include "input/input_system.h"
#include "save/profile_manager.h"
#include "save/settings_cfg.h"
#include "ui/loading.h"
#include "ui/menu.h"
#include "audio/game_sounds.h"

namespace hr::ui {

namespace {

using devtools::StepResult;
using json = nlohmann::json;

MenuSystem* menuOf(devtools::Context& c) { return c.get<MenuSystem>(); }

// Drive the real event pump and input ticks even when the test window is hidden.
struct TestWheel {
    SDL_JoystickID id = 0;
    SDL_Joystick* joy = nullptr;
    bool background = SDL_GetHintBoolean(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, false);

    ~TestWheel()
    {
        if (joy) SDL_CloseJoystick(joy);
        if (id) SDL_DetachVirtualJoystick(id);
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, background ? "1" : "0");
    }
};

StepResult frames(devtools::Context& c, int n)
{
    if (!c.renderer) return StepResult::fail("ui ops need a renderer");
    return c.renderFrames(n);
}

std::optional<int> screenArg(const json& a)
{
    const auto& s = a.at("screen");
    if (s.is_number_integer()) return s.get<int>();
    return screenFromName(s.get<std::string>());
}

int dikOf(const std::string& name)
{
    if (name.size() == 1) {
        const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        for (int d = 1; d < 256; ++d)
            if (dikChar(d) == c && d < 0x47) return d; // main block, not the keypad
    }
    return dikFromScancode(SDL_GetScancodeFromName(name.c_str()));
}

StepResult tap(devtools::Context& c, MenuSystem& m, int d, bool shift)
{
    if (shift) m.keyboard().press(dik::LShift);
    m.keyboard().press(d);
    auto r = frames(c, 1);
    m.keyboard().release(d);
    if (shift) m.keyboard().release(dik::LShift);
    if (r.ok) r = frames(c, 1);
    return r;
}

#define NEED_MENU                                                                                                     \
    auto* m = menuOf(c);                                                                                              \
    if (!m) return StepResult::fail("no menu system in this run")

} // namespace

void registerSelfTestOps()
{
    devtools::registerOp("ui_wheel", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        auto* in = m->services().input;
        if (!in) return StepResult::fail("no input system");
        auto& slot = c.scratch["ui_wheel"];
        if (a.value("disconnect", false)) {
            slot.reset();
            return frames(c, 2);
        }
        if (!slot) {
            auto w = std::make_shared<TestWheel>();
            SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
            SDL_VirtualJoystickDesc desc;
            SDL_INIT_INTERFACE(&desc);
            desc.type = SDL_JOYSTICK_TYPE_WHEEL;
            desc.name = "USB Test Wheel";
            desc.naxes = 3;
            w->id = SDL_AttachVirtualJoystick(&desc);
            if (!w->id || !(w->joy = SDL_OpenJoystick(w->id))) return StepResult::fail(SDL_GetError());
            char guid[33];
            SDL_GUIDToString(SDL_GetJoystickGUIDForID(w->id), guid, sizeof guid);
            // Each renderer shares the app; start with only the virtual wheel driving these actions.
            auto& cfg = in->config();
            cfg = input::InputConfig::defaults();
            for (auto& list : cfg.bindings)
                for (auto& b : list)
                    if (b.source != input::Source::Key) b.device = guid;
            slot = std::move(w);
        }
        if (a.value("reload", false)) {
            std::string err;
            if (!input::loadInputConfig(m->services().inputConfigPath, in->config(), err)) return StepResult::fail(err);
        }
        const auto axes = a.at("axes").get<std::array<Sint16, 3>>();
        auto* w = static_cast<TestWheel*>(slot.get());
        for (int i = 0; i < 3; ++i)
            if (!SDL_SetJoystickVirtualAxis(w->joy, i, axes[i])) return StepResult::fail(SDL_GetError());
        return frames(c, 2);
    });
    devtools::registerOp("ui_goto", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        auto id = screenArg(a);
        if (!id) return StepResult::fail("unknown screen");
        m->switchTo(*id);
        if (auto r = frames(c, a.value("frames", 1)); !r.ok) return r;
        return StepResult::pass(std::format("screen 0x{:02x}", m->current()));
    });
    devtools::registerOp("ui_move", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        m->moveCursor(a.at("x").get<int>(), a.at("y").get<int>());
        return frames(c, a.value("frames", 1));
    });
    devtools::registerOp("ui_click", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        int x = 0, y = 0;
        if (a.contains("button")) {
            auto p = m->currentScreen()->buttonCentre(a["button"].get<int>());
            if (!p) return StepResult::fail(std::format("screen 0x{:02x} has no button rid {}", m->current(),
                                                        a["button"].get<int>()));
            std::tie(x, y) = *p;
        } else {
            x = a.at("x").get<int>();
            y = a.at("y").get<int>();
        }
        const int before = m->current();
        m->moveCursor(x, y);
        if (auto r = frames(c, 1); !r.ok) return r; // hover first, like a real pointer
        m->injectClick();
        if (auto r = frames(c, a.value("frames", 1)); !r.ok) return r;
        return StepResult::pass(std::format("({},{}) screen 0x{:02x} -> 0x{:02x}", x, y, before, m->current()));
    });
    devtools::registerOp("ui_key", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        if (a.contains("text")) {
            for (char ch : a["text"].get<std::string>()) {
                const int d = dikOf(std::string(1, ch));
                if (!d) return StepResult::fail(std::format("no key for '{}'", ch));
                if (auto r = tap(c, *m, d, std::isupper(static_cast<unsigned char>(ch)) != 0); !r.ok) return r;
            }
            return StepResult::pass();
        }
        const std::string k = a.at("key").get<std::string>();
        const int d = dikOf(k);
        if (!d) return StepResult::fail("unknown key " + k);
        return tap(c, *m, d, a.value("shift", false));
    });
    devtools::registerOp("ui_expect_screen", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        auto id = screenArg(a);
        if (!id) return StepResult::fail("unknown screen");
        if (m->current() != *id)
            return StepResult::fail(std::format("current screen 0x{:02x} ({}), expected 0x{:02x}", m->current(),
                                                screenName(m->current()), *id));
        return StepResult::pass(std::string(screenName(*id)));
    });
    devtools::registerOp("ui_text_contains", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        const std::string t = a.at("text").get<std::string>();
        std::string all;
        for (const auto& s : m->frameText()) {
            if (s.find(t) != std::string::npos) return StepResult::pass(s);
            all += "'" + s + "' ";
        }
        return StepResult::fail(std::format("'{}' not printed; frame text: {}", t, all));
    });
    devtools::registerOp("ui_expect_option", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        const int i = a.at("index").get<int>();
        const auto want = a.at("value").get<std::uint32_t>();
        save::GameOptions o = m->options();
        if (a.value("saved", false)) {
            const auto p = m->services().saveDir / "SETTINGS.CFG";
            if (!o.load(p)) return StepResult::fail("cannot read " + p.string());
        }
        if (o.get(i) != want) return StepResult::fail(std::format("option 0x{:x} = {}, expected {}", i, o.get(i), want));
        return StepResult::pass(std::format("option 0x{:x} = {}", i, want));
    });
    devtools::registerOp("ui_expect_setting", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        const auto& p = m->services().settingsPath;
        core::Settings s;
        std::string err;
        if (p.empty() || !std::filesystem::exists(p)) return StepResult::fail("settings.json was not written");
        if (!core::loadSettings(p, s, err)) return StepResult::fail(err);
        const json j = json::parse(core::settingsToJson(s));
        const json::json_pointer ptr(a.at("pointer").get<std::string>());
        if (!j.contains(ptr)) return StepResult::fail("no setting " + ptr.to_string());
        if (j[ptr] != a.at("value")) return StepResult::fail(std::format("{} = {}, expected {}", ptr.to_string(),
                                                                         j[ptr].dump(), a["value"].dump()));
        return StepResult::pass(std::format("{} = {}", ptr.to_string(), j[ptr].dump()));
    });
    devtools::registerOp("ui_expect_profiles", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        auto& s = m->services();
        if (!s.profiles || !s.career) return StepResult::fail("no profile manager");
        // Fresh manager: what is on disk, not only in memory.
        save::ProfileManager disk(s.profiles->dir());
        disk.loadMaster();
        if (a.contains("count") && disk.count() != a["count"].get<int>())
            return StepResult::fail(std::format("{} profiles on disk, expected {}", disk.count(), a["count"].get<int>()));
        if (a.contains("current") && s.profiles->currentIndex() != a["current"].get<int>())
            return StepResult::fail(std::format("current profile {}", s.profiles->currentIndex()));
        if (a.contains("name") && s.career->profile().name() != a["name"].get<std::string>())
            return StepResult::fail("loaded profile is '" + s.career->profile().name() + "'");
        return StepResult::pass(std::format("{} profiles, current {} '{}'", disk.count(), s.profiles->currentIndex(),
                                            s.career->profile().name()));
    });
    devtools::registerOp("ui_expect_no_missing_screens", [](devtools::Context& c, const json&) {
        NEED_MENU;
        if (m->missingScreens().empty()) return StepResult::pass();
        std::string ids;
        for (int id : m->missingScreens()) ids += std::format(" 0x{:02x}", id);
        return StepResult::fail("not registered:" + ids);
    });
    // {"op": "ui_title"}: start the title video (self-tests boot with it off), as at process start.
    devtools::registerOp("ui_title", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        m->setTitleEnabled(true);
        return frames(c, a.value("frames", 1));
    });
    // {"op": "ui_loading", "percent": 10}: one race loading frame (ui/loading.h) read back as the last frame, so
    // screenshot/compare ops see it (the race load draws these blocking frames without readback).
    devtools::registerOp("ui_loading", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        if (!c.renderer) return StepResult::fail("needs a renderer");
        if (c.lastFrame.empty())
            if (auto r = c.renderFrames(1); !r.ok) return r; // the window size
        LoadingScreen(m->painter()).draw(a.value("percent", 10), c.lastWidth, c.lastHeight);
        if (!c.renderer->readback(c.lastFrame, c.lastWidth, c.lastHeight)) return StepResult::fail("readback failed");
        return StepResult::pass();
    });
    // {"op":"audio_events", "expect":["P19","I1"], "forbid":["P3"], "exact":false, "clear":true}
    // Checks the cpGameSounds audible-event log since the last clear: op letter P (play/restart), I (play-if-idle
    // request), S (stop of a playing sound) + GameSound id in decimal ("A" = menu ambience). `expect` must
    // appear in order (as a subsequence, or the whole log with exact); `forbid` must not appear at all.
    devtools::registerOp("audio_events", [](devtools::Context& c, const json& a) {
        NEED_MENU;
        auto* gs = m->services().sounds;
        if (!gs) return StepResult::fail("no game sounds in this run");
        std::vector<std::string> log;
        for (const auto& e : gs->events())
            log.push_back(e.id == audio::GameSounds::kAmbienceEvent ? std::format("{}A", e.op)
                                                                     : std::format("{}{}", e.op, e.id));
        std::string all;
        for (const auto& s : log) all += (all.empty() ? "" : " ") + s;
        if (a.value("clear", true)) gs->clearEvents();
        const auto expect = a.value("expect", std::vector<std::string>{});
        if (a.value("exact", false)) {
            if (log != expect) return StepResult::fail(std::format("sound events [{}] != expected", all));
        } else {
            std::size_t i = 0;
            for (const auto& s : log)
                if (i < expect.size() && s == expect[i]) ++i;
            if (i < expect.size()) return StepResult::fail(std::format("missing {} in sound events [{}]", expect[i], all));
        }
        for (const auto& f : a.value("forbid", std::vector<std::string>{}))
            if (std::ranges::find(log, f) != log.end())
                return StepResult::fail(std::format("forbidden {} in sound events [{}]", f, all));
        return StepResult::pass(std::format("sounds [{}]", all));
    });
    devtools::registerOp("ui_compare_reference", [](devtools::Context& c, const json& a) {
        if (!c.renderer) return StepResult::fail("needs a renderer");
        const auto ref = c.resolveInput(a.at("reference").get<std::string>());
        if (!std::filesystem::exists(ref)) {
            if (a.value("optional", false)) return StepResult::pass("skipped: reference absent " + ref.string());
            return StepResult::fail("reference missing: " + ref.string());
        }
        if (c.lastFrame.empty())
            if (auto r = c.renderFrames(1); !r.ok) return r;
        std::string err;
        auto img = core::loadImageFile(ref, err);
        if (!img) return StepResult::fail(err);
        // Nearest-neighbour resample of the reference to the frame size (Wine captures are 1024x768).
        std::vector<std::uint8_t> scaled(static_cast<std::size_t>(c.lastWidth) * c.lastHeight * 4);
        for (int y = 0; y < c.lastHeight; ++y)
            for (int x = 0; x < c.lastWidth; ++x) {
                const auto sx = static_cast<std::size_t>(x) * img->width / static_cast<std::size_t>(c.lastWidth);
                const auto sy = static_cast<std::size_t>(y) * img->height / static_cast<std::size_t>(c.lastHeight);
                for (int k = 0; k < 4; ++k)
                    scaled[(static_cast<std::size_t>(y) * c.lastWidth + x) * 4 + k] = img->rgba[(sy * img->width + sx) * 4 + k];
            }
        const auto d = devtools::compareRgba(c.lastFrame, c.lastWidth, c.lastHeight, scaled, c.lastWidth, c.lastHeight);
        const std::string msg = std::format("rmse {:.2f} psnr {:.2f} dB vs {}", d.rmse, d.psnr, ref.filename().string());
        if (d.rmse > a.value("max_rmse", 40.0)) return StepResult::fail(msg);
        return StepResult::pass(msg);
    });
}

} // namespace hr::ui
