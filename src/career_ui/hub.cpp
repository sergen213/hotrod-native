#include "career_ui/hub.h"

#include <format>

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

void shopperEventsBack(MenuSystem& m) // FUN_00451660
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
            // HR never sets +0x388: the original tests event[-1] (UNKNOWN); treated as unregistered.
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
    devtools::registerOp("career_ui_expect", [career](devtools::Context& c, const json& a) {
        auto* k = career(c);
        if (!k) return StepResult::fail("no menu career");
        const json root = game::toJson(*k);
        std::string p = "/";
        for (char ch : a.at("path").get<std::string>()) p += (ch == '.' || ch == '[') ? '/' : ch;
        std::erase(p, ']');
        const json::json_pointer ptr(p);
        if (!root.contains(ptr)) return StepResult::fail("no value at " + p);
        const json& v = root.at(ptr);
        if (a.contains("value") && v != a["value"]) return StepResult::fail(std::format("{} = {}, expected {}", p, v.dump(), a["value"].dump()));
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
