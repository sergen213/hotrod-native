#include "game/selftest_ops.h"

#include <format>

#include "devtools/selftest.h"

namespace hr::game {

using devtools::StepResult;
using nlohmann::json;

namespace {

json partJson(const GameData& d, const Part& p)
{
    json j{{"id", p.idStr()}, {"cur", p.cur}};
    if (const auto* pd = p.info(d)) {
        j["max"] = pd->dura;
        j["slot"] = pd->slotId;
        j["sell_value"] = partSellValue(*pd, p.cur);
    }
    return j;
}

json carJson(const Career& c, const Car& car)
{
    const auto& d = c.data();
    json parts = json::array();
    for (const auto& p : car.parts) parts.push_back(partJson(d, p));
    return {{"name", car.nameStr()},    {"ini", car.iniStr()},          {"gencar", car.gencar},
            {"value", carValue(d, car)}, {"lot_price", lotPrice(d, car)}, {"base_value", car.baseValue},
            {"gloss", car.gloss},        {"decal", car.decal},            {"decal_name", getStr(car.decalName)},
            {"rgb", car.rgb},            {"best_et", car.bestET},         {"best_mph", car.bestMPH},
            {"hours_worked", car.hoursWorked}, {"tweaks", car.tweak},     {"raceable", c.raceable(car)},
            {"parts", parts}};
}

Outcome outcomeOf(const std::string& s)
{
    if (s == "win") return Outcome::Win;
    if (s == "lose") return Outcome::Lose;
    if (s == "collision") return Outcome::Collision;
    if (s == "foul") return Outcome::Foul;
    if (s == "breakdown") return Outcome::Breakdown;
    return Outcome::None;
}

RaceResult resultOf(const json& a)
{
    RaceResult r;
    r.outcome = outcomeOf(a.value("outcome", std::string("win")));
    r.playerET = a.value("et", 0.0);
    r.oppET = a.value("opp_et", 0.0);
    r.topSpeed = a.value("top_speed", 0.0);
    return r;
}

int findShelf(const Profile& p, const json& a)
{
    if (a.contains("shelf")) return a["shelf"].get<int>();
    const std::string id = a.value("part", std::string{});
    for (std::size_t i = 0; i < p.shelf.size(); ++i)
        if (p.shelf[i].idStr() == id) return static_cast<int>(i);
    return -1;
}

StepResult status(Status s, std::string okMsg)
{
    if (s == Status::Ok) return StepResult::pass(std::move(okMsg));
    return StepResult::fail(std::string("status ") + statusName(s));
}

// "money", "cars.0.name", "/cars/0/name" or "cars[0].name".
const json* lookup(const json& root, std::string path)
{
    json::json_pointer ptr;
    if (!path.empty() && path[0] == '/') {
        ptr = json::json_pointer(path);
    } else {
        std::string p = "/";
        for (char ch : path) p += (ch == '.' || ch == '[') ? '/' : (ch == ']' ? '\0' : ch);
        std::erase(p, '\0');
        ptr = json::json_pointer(p);
    }
    return root.contains(ptr) ? &root.at(ptr) : nullptr;
}

using Op = StepResult (*)(CareerSession&, const json&);

void reg(const char* name, Op fn)
{
    devtools::registerOp(name, [fn, name](devtools::Context& ctx, const json& a) {
        auto* s = careerSession(ctx);
        if (!s || !s->career) return StepResult::fail(std::format("{}: run career_new or load_profile first", name));
        return fn(*s, a);
    });
}

} // namespace

CareerSession* careerSession(devtools::Context& ctx)
{
    auto it = ctx.scratch.find("career");
    return it == ctx.scratch.end() ? nullptr : static_cast<CareerSession*>(it->second.get());
}

CareerSession* ensureCareerSession(devtools::Context& ctx, std::string& error)
{
    if (auto* s = careerSession(ctx)) return s;
    if (!ctx.vfs) {
        error = "no game data mounted";
        return nullptr;
    }
    auto s = std::make_shared<CareerSession>();
    if (!s->data.load(*ctx.vfs, error)) return nullptr;
    auto* raw = s.get();
    ctx.scratch["career"] = std::move(s);
    return raw;
}

json toJson(const Career& c)
{
    const auto& p = c.profile();
    const auto& d = c.data();
    const Calendar cal = calendarOf(p.hours);
    json cars = json::array(), shelf = json::array(), events = json::array(), lot = json::array(), used = json::array();
    for (const auto& car : p.cars) cars.push_back(carJson(c, car));
    for (const auto& part : p.shelf) shelf.push_back(partJson(d, part));
    for (const auto& e : p.events)
        events.push_back({{"week", e.week}, {"title", e.title}, {"name", eventTitle(e.title)}, {"registered", e.registered},
                          {"bracket", e.bracket}, {"place", e.place}});
    for (std::size_t i = 0; i < p.lot.size(); ++i) {
        json j = carJson(c, p.lot[i]);
        j["sold"] = p.lotSold[i];
        j["image"] = p.lotImage[i];
        lot.push_back(std::move(j));
    }
    for (std::size_t i = 0; i < p.usedParts.size(); ++i) {
        json j = partJson(d, p.usedParts[i]);
        if (const auto* pd = p.usedParts[i].info(d)) j["price"] = usedPartPrice(*pd);
        j["sold"] = i < p.usedSold.size() ? p.usedSold[i] : 0u;
        used.push_back(std::move(j));
    }
    const Car* cur = p.currentCar();
    return {{"name", p.name()},
            {"money", p.money},
            {"respect_level", p.respectLevel},
            {"earned_respect", p.earnedRespect},
            {"car_respect", p.carRespect(d)},
            {"total_respect", p.totalRespect(d)},
            {"best_et", p.bestET},
            {"racer_wins", p.racerWins},
            {"race_wins", p.raceWins},
            {"race_losses", p.raceLosses},
            {"penalty_tier", p.penaltyTier},
            {"current_car", p.currentCarIndex},
            {"has_car", cur != nullptr},
            {"hours", p.hours},
            {"week", cal.week},
            {"day", cal.day},
            {"hour", cal.hour},
            {"race_day", c.isRaceDay()},
            {"place_counts", p.placeCounts},
            {"lifetime_earnings", p.lifetimeEarnings},
            {"covers_dir", getStr(p.coversDir)},
            {"covers", p.covers},
            {"map_tier", p.respectMilestone},
            {"cars", cars},
            {"shelf", shelf},
            {"events", events},
            {"lot", lot},
            {"used_parts", used}};
}

void registerSelfTestOps()
{
    devtools::registerOp("career_new", [](devtools::Context& ctx, const json& a) {
        std::string err;
        auto* s = ensureCareerSession(ctx, err);
        if (!s) return StepResult::fail(err);
        s->rng.seed(a.value("seed", 1u));
        s->career = std::make_unique<Career>(s->data, s->rng);
        s->career->newProfile(a.value("name", std::string("Tester")));
        return StepResult::pass(std::format("money {} lot {} events {}", s->career->profile().money,
                                            s->career->profile().lot.size(), s->career->profile().events.size()));
    });

    reg("career_buy_car", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        int i = -1;
        if (a.contains("lot") && a["lot"].is_number_integer()) {
            i = a["lot"].get<int>();
        } else { // cheapest unsold
            int best = 0;
            for (int k = 0; k < kLotCars; ++k)
                if (!c.profile().lotSold[static_cast<std::size_t>(k)] &&
                    (i < 0 || lotPrice(c.data(), c.profile().lot[static_cast<std::size_t>(k)]) < best))
                    i = k, best = lotPrice(c.data(), c.profile().lot[static_cast<std::size_t>(k)]);
        }
        const int before = c.profile().money;
        Status st = c.buyLotCar(i, a.value("name", std::string("Test Car")));
        if (st == Status::Ok) c.enterGarage(); // the garage selects car 0 when none is selected
        return status(st, std::format("lot {} for ${}", i, before - c.profile().money));
    });

    reg("career_buy_part", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        const int before = c.profile().money;
        Status st;
        if (a.contains("used")) {
            st = c.buyUsedPart(a["used"].get<int>());
        } else {
            const int def = c.data().findPart(a.value("part", std::string{}));
            if (def < 0) return StepResult::fail("unknown part");
            st = c.buyPart(def);
        }
        return status(st, std::format("paid ${}", before - c.profile().money));
    });

    reg("career_sell_part", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        const int before = c.profile().money;
        Status st = c.sellShelfPart(findShelf(c.profile(), a));
        return status(st, std::format("got ${}", c.profile().money - before));
    });

    reg("career_install_part", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        const std::uint32_t h = c.profile().hours;
        Status st = c.installShelfPart(findShelf(c.profile(), a));
        return status(st, std::format("took {} h", c.profile().hours - h));
    });

    reg("career_uninstall_part", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        return status(c.uninstallSlot(c.data().findSlot(a.value("slot", std::string{}))), "removed");
    });

    // No paid repair exists (economy.md "Wear"): buy a new copy of the slot's part and install it.
    reg("career_repair", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        Car* car = c.profile().currentCar();
        if (!car) return StepResult::fail("no car");
        const int slot = c.data().findSlot(a.value("slot", std::string{}));
        const int k = car->findSlotPart(c.data(), slot);
        if (k < 0) return StepResult::fail("slot empty");
        const int def = car->parts[static_cast<std::size_t>(k)].def;
        const int before = c.profile().money;
        if (Status st = c.buyPart(def); st != Status::Ok) return status(st, "");
        const Status st = c.installShelfPart(static_cast<int>(c.profile().shelf.size()) - 1);
        return status(st, std::format("repair cost ${}", before - c.profile().money));
    });

    reg("career_paint", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        std::array<float, 3> rgb{1.0f, 0.0f, 0.0f};
        if (a.contains("rgb")) rgb = a["rgb"].get<std::array<float, 3>>();
        return status(c.paintCar(a.value("gloss", 2), a.value("decal", false), a.value("decal_name", std::string("NONE")), rgb),
                      "painted");
    });

    reg("career_advance_days", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        if (a.value("skip_to_race_day", false))
            return c.skipToRaceDay() ? StepResult::pass("race day") : StepResult::fail("no event to skip to");
        std::uint32_t h = a.value("hours", 0u) + 36u * a.value("weeks", 0u);
        for (std::uint32_t d = 0, t = c.profile().hours; d < a.value("days", 0u); ++d) { // to the start of the next day
            const Calendar cal = calendarOf(t);
            const std::uint32_t len = (cal.day == 0 || cal.day == 6) ? 8u : 4u;
            h += len - cal.hour;
            t += len - cal.hour;
        }
        c.advanceTime(h);
        return StepResult::pass(std::format("hours {}", c.profile().hours));
    });

    reg("career_enter_event", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        const auto& ev = c.profile().events;
        int idx = -1;
        if (a.contains("event") && a["event"].is_number_integer()) {
            idx = a["event"].get<int>();
        } else {
            const std::uint32_t w = calendarOf(c.profile().hours).week;
            for (std::size_t i = 0; i < ev.size(); ++i)
                if (ev[i].week >= w && !ev[i].registered && (ev[i].title != 0) == (a.value("bracket", 0) != 4)) {
                    idx = static_cast<int>(i);
                    break;
                }
        }
        const int before = c.profile().money;
        Status st = c.registerEvent(idx, a.value("bracket", 0));
        return status(st, std::format("event {} fee ${}", idx, before - c.profile().money));
    });

    reg("career_apply_race_result", [](CareerSession& s, const json& a) {
        auto& c = *s.career;
        const std::string race = a.value("race", std::string("street"));
        if (race == "street") {
            s.racers = c.openRacers(a.value("location", 0));
            Status st = c.startStreetRace(*s.racers, a.value("sel", 0), a.value("pink", false));
            if (st != Status::Ok) return status(st, "");
            for (int t = 0, n = a.value("wear_ticks", 0); t < n; ++t)
                if (Car* car = c.profile().currentCar()) c.wearTick(*car);
            c.applyRaceResult(resultOf(a));
            return StepResult::pass(std::format("racer {} delta ${}", s.racers->racerIndex(a.value("sel", 0)), c.lastStreetDelta()));
        }
        if (race == "drag") {
            const int ev = c.eventIndexForWeek(calendarOf(c.profile().hours).week);
            if (ev < 0 || (!c.isRaceDay() && !a.value("force", false))) return StepResult::fail("not a race day");
            const auto& e = c.profile().events[static_cast<std::size_t>(ev)];
            if (!e.registered) return StepResult::fail("not registered");
            c.startDrag(static_cast<int>(e.bracket));
            for (const auto& r : a.value("results", json::array())) {
                if (c.dragDone()) break;
                c.dragOpponent();
                c.applyRaceResult(resultOf(r));
            }
            const int place = c.finishDrag(ev);
            return StepResult::pass(std::format("place {}", place));
        }
        if (race == "quick") {
            c.quickRace();
            c.applyRaceResult(resultOf(a));
            return StepResult::pass("quick race");
        }
        return StepResult::fail("race must be street|drag|quick");
    });

    reg("career_snapshot", [](CareerSession& s, const json& a) {
        s.snapshots[a.value("name", std::string("default"))] = toJson(*s.career);
        return StepResult::pass();
    });

    reg("expect", [](CareerSession& s, const json& a) {
        const json state = toJson(*s.career);
        if (a.contains("snapshot")) {
            auto it = s.snapshots.find(a["snapshot"].get<std::string>());
            if (it == s.snapshots.end()) return StepResult::fail("unknown snapshot");
            if (it->second != state) return StepResult::fail("state differs: " + json::diff(it->second, state).dump());
            return StepResult::pass("state equals snapshot");
        }
        const std::string path = a.value("path", std::string{});
        const json* v = lookup(state, path);
        if (a.contains("exists")) return (v != nullptr) == a["exists"].get<bool>() ? StepResult::pass() : StepResult::fail(path);
        if (!v) return StepResult::fail("no such path: " + path);
        json delta; // {"delta_from": snapshot}: compare the change since that snapshot
        if (a.contains("delta_from")) {
            auto it = s.snapshots.find(a["delta_from"].get<std::string>());
            const json* old = it == s.snapshots.end() ? nullptr : lookup(it->second, path);
            if (!old) return StepResult::fail("no snapshot value for " + path);
            delta = v->is_number_integer() ? json(v->get<std::int64_t>() - old->get<std::int64_t>())
                                           : json(v->get<double>() - old->get<double>());
            v = &delta;
        }
        if (a.contains("equals") && *v != a["equals"]) return StepResult::fail(std::format("{} = {}, want {}", path, v->dump(), a["equals"].dump()));
        if (a.contains("min") && !(v->get<double>() >= a["min"].get<double>())) return StepResult::fail(std::format("{} = {} < min", path, v->dump()));
        if (a.contains("max") && !(v->get<double>() <= a["max"].get<double>())) return StepResult::fail(std::format("{} = {} > max", path, v->dump()));
        if (a.contains("size") && !(v->size() == a["size"].get<std::size_t>())) return StepResult::fail(std::format("{} size {}", path, v->size()));
        return StepResult::pass(std::format("{} = {}", path, v->dump()));
    });
}

} // namespace hr::game
