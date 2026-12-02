#include <format>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <nlohmann/json.hpp>

#include "career_ui/garage.h"
#include "career_ui/garage_internal.h"
#include "devtools/selftest.h"
#include "render/canvas.h"
#include "race/race_mode.h"
#include "save/profile_manager.h"
#include "ui/registry.h"

namespace hr::career_ui {

void registerGarageScreens()
{
    ui::registerScreen(ui::screen_id::Garage, makeGarage);
    ui::registerScreen(ui::screen_id::LastMinute, makeLastMinute);
    ui::registerScreen(ui::screen_id::PaintShop, makePaintShop);
    ui::registerScreen(ui::screen_id::PartStore, makePartStore);
}

namespace {

using devtools::StepResult;
using json = nlohmann::json;

void button(ui::MenuSystem& m, bool down)
{
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.down = down;
    m.handleEvent(e);
}

void motion(ui::MenuSystem& m, float dx)
{
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.xrel = dx; // no window id: only the delta is applied (as while the cursor is frozen)
    m.handleEvent(e);
}

} // namespace

void registerGarageSelfTestOps()
{
    devtools::registerOp("career_ui_mouse", [](devtools::Context& c, const json& a) {
        auto* m = c.get<ui::MenuSystem>();
        if (!m) return StepResult::fail("no menu system in this run");
        if (a.contains("x")) m->moveCursor(a["x"].get<int>(), a.at("y").get<int>());
        if (a.contains("down")) button(*m, a["down"].get<bool>());
        if (a.contains("dx")) motion(*m, a["dx"].get<float>());
        return c.renderFrames(a.value("frames", 1));
    });
    devtools::registerOp("career_ui_drag", [](devtools::Context& c, const json& a) {
        auto* m = c.get<ui::MenuSystem>();
        if (!m) return StepResult::fail("no menu system in this run");
        const auto& f = a.at("from");
        const auto& t = a.at("to");
        m->moveCursor(f[0].get<int>(), f[1].get<int>());
        if (auto r = c.renderFrames(1); !r.ok) return r;
        button(*m, true);
        if (auto r = c.renderFrames(2); !r.ok) return r;
        m->moveCursor(t[0].get<int>(), t[1].get<int>());
        if (auto r = c.renderFrames(2); !r.ok) return r;
        button(*m, false);
        return c.renderFrames(a.value("frames", 2));
    });
    devtools::registerOp("career_ui_part", [](devtools::Context& c, const json& a) {
        auto* m = c.get<ui::MenuSystem>();
        auto* k = m ? m->services().career : nullptr;
        if (!k) return StepResult::fail("no menu career");
        auto* car = k->profile().currentCar();
        const int slot = k->data().findSlot(a.at("slot").get<std::string>());
        const int i = car && slot >= 0 ? car->findSlotPart(k->data(), slot) : -1;
        if (i < 0) return StepResult::fail("no part installed in " + a["slot"].get<std::string>());
        car->parts[static_cast<std::size_t>(i)].cur = a.at("cur").get<std::uint32_t>();
        return StepResult::pass(car->parts[static_cast<std::size_t>(i)].idStr());
    });
    devtools::registerOp("career_ui_save_reload", [](devtools::Context& c, const json&) {
        auto* m = c.get<ui::MenuSystem>();
        if (!m) return StepResult::fail("no menu system in this run");
        auto& s = m->services();
        if (!s.career || !s.profiles || s.profiles->count() == 0) return StepResult::fail("no profile");
        const int idx = s.profiles->currentIndex();
        if (!s.profiles->saveCurrent(*s.career)) return StepResult::fail("save failed");
        if (!s.profiles->load(idx, *s.career)) return StepResult::fail("reload failed");
        return StepResult::pass(s.profiles->profilePath(idx).string());
    });
    devtools::registerOp("career_ui_race_running", [](devtools::Context& c, const json& a) {
        const auto* r = race::activeRace();
        if (!r) return StepResult::fail("no race running");
        const auto& s = r->session().setup();
        if (a.contains("level") && s.level != a["level"].get<std::string>())
            return StepResult::fail(std::format("level {}, expected {}", s.level, a["level"].get<std::string>()));
        c.scratch["race_setup"] = std::make_shared<race::RaceSetup>(s); // lets race_drive finish it
        return StepResult::pass(std::format("type {} level {} hp {:.3f}", static_cast<int>(s.type), s.level, s.player.mods.hp));
    });
    // {"op": "career_ui_pixel", "x": 600, "y": 430, "r": 8, "min": [0, 0, 0], "max": [80, 255, 255]}: mean RGB of a
    // (2r+1)^2 canvas-pixel box of the last frame (canvas coordinates, letterboxing applied).
    devtools::registerOp("career_ui_pixel", [](devtools::Context& c, const json& a) {
        if (c.lastFrame.empty()) return StepResult::fail("no frame rendered");
        const auto fit = render::fitCanvas({ui::kCanvasW, ui::kCanvasH}, c.lastWidth, c.lastHeight);
        const int cx = fit.x + a.at("x").get<int>() * fit.w / ui::kCanvasW;
        const int cy = fit.y + a.at("y").get<int>() * fit.h / ui::kCanvasH;
        const int r = a.value("r", 4) * fit.w / ui::kCanvasW;
        double sum[3]{};
        int n = 0;
        for (int y = std::max(0, cy - r); y <= std::min(c.lastHeight - 1, cy + r); ++y)
            for (int x = std::max(0, cx - r); x <= std::min(c.lastWidth - 1, cx + r); ++x, ++n)
                for (int k = 0; k < 3; ++k)
                    sum[k] += c.lastFrame[(static_cast<std::size_t>(y) * static_cast<std::size_t>(c.lastWidth) + static_cast<std::size_t>(x)) * 4 + static_cast<std::size_t>(k)];
        if (n == 0) return StepResult::fail("box outside the frame");
        const std::array<double, 3> m{sum[0] / n, sum[1] / n, sum[2] / n};
        const auto lo = a.value("min", std::array<double, 3>{0, 0, 0});
        const auto hi = a.value("max", std::array<double, 3>{255, 255, 255});
        const std::string msg = std::format("mean rgb ({:.0f}, {:.0f}, {:.0f})", m[0], m[1], m[2]);
        for (int k = 0; k < 3; ++k)
            if (m[static_cast<std::size_t>(k)] < lo[static_cast<std::size_t>(k)] || m[static_cast<std::size_t>(k)] > hi[static_cast<std::size_t>(k)])
                return StepResult::fail(msg);
        return StepResult::pass(msg);
    });
}

} // namespace hr::career_ui
