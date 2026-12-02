#include <array>
#include <cmath>
#include <filesystem>
#include <format>
#include <limits>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <nlohmann/json.hpp>

#include "career_ui/garage.h"
#include "core/image.h"
#include "core/log.h"
#include "career_ui/garage_internal.h"
#include "career_ui/hub_internal.h"
#include "devtools/selftest.h"
#include "render/canvas.h"
#include "race/race_mode.h"
#include "race/setup.h"
#include "scene/car.h"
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

// The race assembly of a car (shadow, brake lights; disk brakes and flames with `top`) checked for missing models,
// textures (CMX, paint override, every paint-shop decal), empty meshes and unsane body bounds. "" = fine.
std::string inspectCar(scene::SceneContext& sc, const race::CarSpec& spec, bool top, glm::vec3& ext)
{
    std::string err;
    auto v = scene::CarVisual::create(sc, spec.cmx, err);
    if (!v) return " " + err + ";";
    std::string bad;
    scene::CarPaint paint{spec.color, spec.gloss, -1};
    const auto& decals = v->decals();
    for (std::size_t i = 0; i < decals.size(); ++i) {
        if (!sc.textures.file(decals[i])) bad += " decal " + decals[i] + " unreadable;";
        if (!spec.decal.empty() && game::equalsNoCase(decalFile(decals[i]), decalFile(spec.decal)))
            paint.decal = static_cast<int>(i);
    }
    if (!spec.decal.empty() && paint.decal < 0) bad += " decal " + spec.decal + " not in paintshop;";
    v->setPaint(paint);
    if ((paint.gloss == 0 || paint.decal >= 0) && !v->body().style.textureOverride) bad += " paint texture missing;";
    if (!v->setPart(scene::CarPart::Rims, spec.rims)) bad += " rims " + spec.rims + " missing;";
    if (top) {
        v->setPart(scene::CarPart::DiskBrakes, "on");
        v->setPart(scene::CarPart::Boost, "on");
    }
    const auto inst = v->instances();
    const std::size_t want = top ? 10 : 6; // body, shadow, 4 wheels (+ 4 disks)
    if (inst.size() < want) bad += std::format(" {} model instances, expected >= {};", inst.size(), want);
    for (const auto* mi : inst) {
        const auto& md = mi->model();
        std::size_t tris = 0;
        for (const auto& g : md.meshes())
            for (const auto& part : g.parts) {
                tris += part.indexCount / 3;
                if (part.texture >= 0 && !part.tex)
                    bad += " " + md.name() + ": texture " + md.scene().textures[static_cast<std::size_t>(part.texture)].name + " missing;";
            }
        if (tris == 0) bad += " " + md.name() + ": no triangles;";
    }
    glm::vec3 lo(1e30f), hi(-1e30f);
    v->body().worldBounds(lo, hi);
    ext = hi - lo;
    // A car body is ~2 render units across (bounding spheres of its meshes): reject empty, degenerate or exploded bounds.
    for (int k = 0; k < 3; ++k)
        if (!std::isfinite(ext[k]) || ext[k] < 1.0f || ext[k] > 5.0f) {
            bad += std::format(" body bounds {:.2f} x {:.2f} x {:.2f};", ext.x, ext.y, ext.z);
            break;
        }
    return bad;
}

std::string fill(std::string s, std::string_view key, std::string_view v)
{
    if (const auto i = s.find(key); i != std::string::npos) s.replace(i, key.size(), v);
    return s;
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
    // {"op": "roster_sweep", "seed": 7, "expect_et": [lo, hi], "path": "roster/{backend}/{car}_{variant}.png"}
    // Every gGenCarInfo body (cfg/cars/*.ini in discovery order, specials included) as a fresh stock car
    // (MOISDNE-style: constructCar + buildRandomParts level 1, same rng seed for every body): garage screen render +
    // asset check, a live test-track race (race_start/race_drive: finish, finite physics, ET range, golden), then
    // the most expensive part in every slot plus a deluxe paint job with the first decal: garage render + check.
    // Any log warning/error while a car is processed fails it. Screenshots per car: stock and top garage, test track and drag strip at ET 3.
    devtools::registerOp("roster_sweep", [](devtools::Context& c, const json& a) {
        auto* m = c.get<ui::MenuSystem>();
        auto* k = m ? m->services().career : nullptr;
        const auto* vfs = m ? m->services().vfs : nullptr;
        const auto* start = devtools::findOp("race_start");
        const auto* drive = devtools::findOp("race_drive");
        const auto* click = devtools::findOp("ui_click");
        if (!k || !vfs || !c.renderer || !start || !drive || !click)
            return StepResult::fail("roster_sweep needs the menus, a career, a renderer and the race/ui ops");
        const auto& d = k->data();
        const unsigned seed = a.value("seed", 7u);
        const auto etRange = a.value("expect_et", std::array<double, 2>{23.0, 23.6});
        const std::string pathT = a.value("path", std::string("roster/{backend}/{car}_{variant}.png"));
        const auto dragRange = a.value("expect_drag_et", std::array<double, 2>{23.0, 23.5});
        auto warnings = [] { return core::log::count(core::log::Level::Warn) + core::log::count(core::log::Level::Error); };
        auto cur = [&]() -> game::Car& { return *k->profile().currentCar(); };
        std::string table, failures;
        for (std::size_t i = 0; i < d.cars.size(); ++i) {
            const game::GenCar& gc = d.cars[i];
            std::string bad;
            const auto w0 = warnings();
            k->rng().seed(seed);
            k->newProfile("ROSTER");
            k->profile().money = 1000000;
            game::Car car;
            k->constructCar(car);
            k->buildRandomParts(car, 1);
            // New stock parts: buildRandomParts leaves random durability, and once the car has a time <= 90 s the
            // drag race's career wear (cpCarStats::heartBeat (0x408850)) blows a worn part mid-run (Outcome::Breakdown, no ET).
            for (auto& p : car.parts)
                if (const auto* pd = p.info(d)) p.cur = pd->dura;
            car.bestET = 100.0;
            game::setStr(car.ini, gc.ini);
            game::setStr(car.name, gc.cmx);
            car.gencar = static_cast<std::uint32_t>(i);
            k->profile().cars = {car};
            k->profile().currentCarIndex = 0;
            if (!k->raceable(cur())) bad += " stock car not raceable;";
            glm::vec3 ext{0.0f};
            auto look = [&](const char* variant, bool top) {
                const race::CarSpec spec = race::carSpec(*k, cur());
                if (!game::equalsNoCase(spec.cmx, gc.cmx)) bad += std::format(" {} resolves to {};", gc.ini, spec.cmx);
                m->switchTo(ui::screen_id::Garage); // enter() loads the garage viewport car (CarStage)
                if (auto r = c.renderFrames(2); !r.ok) {
                    bad += " " + r.message + ";";
                    return;
                }
                const auto out = c.resolveOutput(fill(fill(fill(pathT, "{backend}", c.backend), "{car}", gc.cmx), "{variant}", variant));
                std::filesystem::create_directories(out.parent_path());
                std::string err;
                if (!core::writePng(out, {static_cast<std::uint32_t>(c.lastWidth), static_cast<std::uint32_t>(c.lastHeight), c.lastFrame}, err))
                    bad += " screenshot: " + err + ";";
                scene::SceneContext sc(*c.renderer, *vfs);
                bad += inspectCar(sc, spec, top, ext);
            };
            look("stock", false);
            double et = std::numeric_limits<double>::quiet_NaN();
            if (auto r = (*start)(c, json{{"type", "testtrack"}, {"current_car", true}, {"seed", seed}}); !r.ok)
                bad += " race_start: " + r.message + ";";
            else if (auto r2 = (*drive)(c, json{{"policy", "timed"}, {"golden", true}, {"expect_state", 1},
                                                {"expect_screen", ui::screen_id::Garage}, {"expect_et", etRange},
                                                {"shot", {{"et", 3.0}, {"path", fill(fill(pathT, "{car}", gc.cmx), "{variant}", "race")}}}});
                     !r2.ok)
                bad += " race: " + r2.message + ";";
            else
                et = race::lastRace().result.playerET;
            // Drag strip (TRACK_DRAG_01, location 5) through the real event flow: race-day registration in the 20-22 s
            // class, the hub's startDragEvent into the dragstrip ladder 0x0e and its RACE button (rid 14 ->
            // dragRaceSetup: the qualify run beside an AI car, started by the christmas tree).
            double dragEt = std::numeric_limits<double>::quiet_NaN();
            k->skipToRaceDay();
            const int ev = k->eventIndexForWeek(game::calendarOf(k->profile().hours).week);
            if (ev < 0 || k->registerEvent(ev, 0) != game::Status::Ok) {
                bad += " no drag event to register;";
            } else {
                startDragEvent(*m, 0);
                const auto* rr = (*click)(c, json{{"button", 14}}).ok ? race::activeRace() : nullptr;
                if (!rr || rr->session().setup().location != 5) {
                    bad += " dragstrip RACE did not start a drag strip race;";
                } else {
                    c.scratch["race_setup"] = std::make_shared<race::RaceSetup>(rr->session().setup()); // for the golden
                    if (auto r = (*drive)(c, json{{"policy", "timed"}, {"golden", true},
                                                  {"expect_screen", ui::screen_id::Dragstrip}, {"expect_et", dragRange},
                                                  {"shot", {{"et", 3.0}, {"path", fill(fill(pathT, "{car}", gc.cmx), "{variant}", "drag")}}}});
                        !r.ok)
                        bad += " drag race: " + r.message + ";";
                    else
                        dragEt = race::lastRace().result.playerET;
                }
            }
            for (int s = 0; s < static_cast<int>(d.slots.size()); ++s) { // top parts (paint/decal slots: paintCar)
                const auto& sl = d.slots[static_cast<std::size_t>(s)];
                if (sl.id == "BODY_00" || sl.id == "BODY_04" || sl.parts.empty()) continue;
                int best = sl.parts.front();
                for (int p : sl.parts)
                    if (d.parts[static_cast<std::size_t>(p)].cost > d.parts[static_cast<std::size_t>(best)].cost) best = p;
                k->addPart(cur(), game::Part::make(d, best));
            }
            const auto* decals = d.decalsFor(gc.cmx);
            const bool decal = decals && !decals->empty();
            if (k->paintCar(3, decal, decal ? "Paintshop\\" + gc.cmx + "\\" + decals->front() : "", {0.15f, 0.35f, 0.85f}) !=
                game::Status::Ok)
                bad += " paint job refused;";
            look("top", true);
            if (const auto w = warnings() - w0) bad += std::format(" {} log warnings/errors;", w);
            const std::string row = std::format("{} {} test-track ET {:.3f} drag-strip ET {:.3f} size {:.2f}x{:.2f}x{:.2f} render {}",
                                                gc.cmx, gc.ini, et, dragEt, ext.x, ext.y, ext.z, bad.empty() ? "ok" : "FAIL");
            core::log::info("roster: {}{}", row, bad);
            table += row + "; ";
            if (!bad.empty()) failures += gc.ini + ":" + bad + " ";
        }
        if (d.cars.empty()) return StepResult::fail("no cars in cfg/cars");
        return failures.empty() ? StepResult::pass(std::format("{} cars: {}", d.cars.size(), table))
                                : StepResult::fail(failures + "| " + table);
    });
}

} // namespace hr::career_ui
