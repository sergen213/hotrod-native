#include "career_ui/hub.h"

#include <format>
#include <map>
#include <fstream>

#include <nlohmann/json.hpp>

#include "core/log.h"
#include "devtools/selftest.h"
#include "game/selftest_ops.h"
#include "career_ui/hub_internal.h"
#include "ui/registry.h"

namespace hr::career_ui {

HubState& hub()
{
    static HubState s;
    return s;
}

bool startStreetRace(MenuSystem& m, const game::RacersScreen& rs, int sel, bool pinkSlip)
{
    auto& s = m.services();
    if (!s.career) return false;
    auto& c = *s.career;
    const std::uint32_t tier = c.profile().respectMilestone;
    if (c.startStreetRace(rs, sel, pinkSlip) != game::Status::Ok) return false;
    auto& h = hub();
    h.racers = rs;
    h.racerSel = sel;
    h.racer = rs.racerIndex(sel);
    h.pinkSlip = pinkSlip;
    h.milestoneBefore = tier;
#if HR_CAREER_UI_HAVE_RACE
    if (s.vfs) race::setPendingRace(race::streetRaceSetup(c, *s.vfs, h.racer, rs.location));
#else
    core::log::error("career_ui: race module not available, street race {} not prepared", h.racer);
#endif
    m.stopSound(snd::SkipTip); // racers.md: stop 0x1d, 0x1b
    m.stopSound(snd::RacingEventsTip);
    m.switchTo(sid::LastMinute);
    return true;
}

void startDragEvent(MenuSystem& m, int bracket)
{
    hub().track = 5;
    if (auto* c = m.services().career) c->startDrag(bracket);
    m.switchTo(sid::Dragstrip);
}

void shopperEventsBack(MenuSystem& m) // Shopper_EventsBack (0x451660)
{
    auto& h = hub();
    auto* c = m.services().career;
    if (h.shopperFrom == sid::Calendar) {
        m.switchTo(sid::Calendar);
    } else if (h.shopperFrom == sid::Map && c) {
        const auto& ev = c->profile().events;
        if (h.shopperEvent >= 0 && h.shopperEvent < static_cast<int>(ev.size()) &&
            ev[static_cast<std::size_t>(h.shopperEvent)].registered) {
            const int cur = c->eventIndexForWeek(game::calendarOf(c->profile().hours).week);
            const int bracket = cur >= 0 ? static_cast<int>(ev[static_cast<std::size_t>(cur)].bracket) : 0;
            startDragEvent(m, bracket);
        } else {
            // not registered (0x14 and 0x15 both pass their own +0x388 here)
            m.switchTo(sid::Map);
        }
    } else {
        m.switchTo(sid::Garage);
    }
}

void registerHubScreens()
{
    ui::registerScreen(sid::Calendar, makeCalendar);
    ui::registerScreen(sid::Map, makeMap);
    ui::registerScreen(sid::Racers, makeRacers);
    ui::registerScreen(sid::Career, makeCareer);
    ui::registerScreen(sid::Magazine, makeMagazine);
    ui::registerScreen(sid::Stats, makeStats);
    ui::registerScreen(sid::ShopperCars, makeShopperCars);
    ui::registerScreen(sid::ShopperParts, makeShopperParts);
    ui::registerScreen(sid::ShopperEvents, makeShopperEvents);
    ui::registerScreen(sid::ShopperHotRod, makeShopperHotRod);
}

void registerHubSelfTestOps()
{
    using devtools::StepResult;
    using json = nlohmann::json;
    auto career = [](devtools::Context& c) -> game::Career* {
        auto* m = c.get<MenuSystem>();
        return m ? m->services().career : nullptr;
    };
    // career_ui_expect {path, value|min|max, delta_from: snapshot, equals_path: path, from: snapshot, scale: n, plus: n}
    // delta_from compares (now - snapshot) at path; equals_path compares against scale * (other value [in snapshot `from`],
    // or its delta when delta_from is given too) + plus, so economy formulas can be asserted exactly.
    auto pointer = [](const std::string& path) {
        std::string p = "/";
        for (char ch : path) p += (ch == '.' || ch == '[') ? '/' : ch;
        std::erase(p, ']');
        return json::json_pointer(p);
    };
    auto snaps = [](devtools::Context& c) -> std::map<std::string, json>& {
        auto& s = c.scratch["career_ui_snapshots"];
        if (!s) s = std::make_shared<std::map<std::string, json>>();
        return *std::static_pointer_cast<std::map<std::string, json>>(s);
    };
    devtools::registerOp("career_ui_snapshot", [career, snaps](devtools::Context& c, const json& a) {
        auto* k = career(c);
        if (!k) return StepResult::fail("no menu career");
        snaps(c)[a.value("name", std::string("default"))] = game::toJson(*k);
        return StepResult::pass();
    });
    devtools::registerOp("career_ui_dump", [career, pointer](devtools::Context& c, const json& a) { // debugging aid
        auto* k = career(c);
        if (!k) return StepResult::fail("no menu career");
        const json root = game::toJson(*k);
        const std::string p = a.value("path", std::string());
        const auto ptr = pointer(p);
        const std::string out = p.empty() ? root.dump(1) : root.contains(ptr) ? root.at(ptr).dump(1) : std::string("<none>");
        if (a.contains("file")) std::ofstream(c.resolveOutput(a["file"].get<std::string>())) << out;
        return StepResult::pass(out);
    });
    devtools::registerOp("career_ui_expect", [career, pointer, snaps](devtools::Context& c, const json& a) {
        auto* k = career(c);
        if (!k) return StepResult::fail("no menu career");
        const json root = game::toJson(*k);
        auto snapshot = [&](const std::string& n) -> const json* {
            auto& m = snaps(c);
            const auto it = m.find(n);
            return it == m.end() ? nullptr : &it->second;
        };
        if (a.contains("snapshot")) { // whole state equals a snapshot
            const json* s = snapshot(a["snapshot"].get<std::string>());
            if (!s) return StepResult::fail("unknown snapshot");
            if (*s != root) return StepResult::fail("state differs: " + json::diff(*s, root).dump());
            return StepResult::pass("state equals snapshot");
        }
        const std::string p = a.at("path").get<std::string>();
        const auto ptr = pointer(p);
        if (!root.contains(ptr)) return StepResult::fail("no value at " + p);
        json v = root.at(ptr);
        const json* base = nullptr;
        if (a.contains("delta_from")) {
            base = snapshot(a["delta_from"].get<std::string>());
            if (!base || !base->contains(ptr)) return StepResult::fail("no snapshot value at " + p);
            v = v.get<double>() - base->at(ptr).get<double>();
        }
        json want = a.value("value", json());
        if (a.contains("equals_path")) {
            const json* src = a.contains("from") ? snapshot(a["from"].get<std::string>()) : &root;
            const auto q = pointer(a["equals_path"].get<std::string>());
            if (!src || !src->contains(q)) return StepResult::fail("no value at " + a["equals_path"].get<std::string>());
            double w = src->at(q).get<double>();
            if (base && !a.contains("from")) {
                if (!base->contains(q)) return StepResult::fail("no snapshot value at " + a["equals_path"].get<std::string>());
                w -= base->at(q).get<double>();
            }
            want = w * a.value("scale", 1.0) + a.value("plus", 0.0);
        }
        if (!want.is_null() && (v.is_number() && want.is_number() ? v.get<double>() != want.get<double>() : v != want))
            return StepResult::fail(std::format("{} = {}, expected {}", p, v.dump(), want.dump()));
        if (a.contains("min") && v < a["min"]) return StepResult::fail(std::format("{} = {} < {}", p, v.dump(), a["min"].dump()));
        if (a.contains("max") && v > a["max"]) return StepResult::fail(std::format("{} = {} > {}", p, v.dump(), a["max"].dump()));
        return StepResult::pass(std::format("{} = {}", p, v.dump()));
    });
    devtools::registerOp("career_ui_advance", [career](devtools::Context& c, const json& a) {
        auto* k = career(c);
        if (!k) return StepResult::fail("no menu career");
        k->advanceTime(a.value("hours", 0u));
        return StepResult::pass(std::format("hours {}", k->profile().hours));
    });
    devtools::registerOp("career_ui_set", [career](devtools::Context& c, const json& a) {
        auto* k = career(c);
        if (!k) return StepResult::fail("no menu career");
        if (a.contains("money")) k->profile().money = a["money"].get<int>();
        if (a.contains("map_tier")) k->profile().respectMilestone = a["map_tier"].get<std::uint32_t>();
        if (a.contains("seed")) k->rng().seed(a["seed"].get<std::uint32_t>());
        if (a.contains("covers")) k->profile().covers = a["covers"].get<int>();
        return StepResult::pass();
    });
}

} // namespace hr::career_ui
