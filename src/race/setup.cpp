#include "race/setup.h"

#include <cctype>
#include <vector>

#include "core/vfs.h"
#include "game/data.h"

namespace hr::race {

namespace {

std::string upper(std::string s)
{
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string tireName(const game::GameData& d, int idx)
{
    if (idx >= 0 && idx < static_cast<int>(d.tires.size())) return d.tires[static_cast<std::size_t>(idx)];
    return "Stock_B";
}

// Race_SpawnAiOpponent (0x41e830): m_time = T - (rand() % 6) * 0.1f; the accel table keeps T.
void jitterOpponent(game::Career& career, RaceSetup& s)
{
    if (!s.opponent) return;
    s.opponentTime = s.opponent->quarterTime;
    s.opponent->quarterTime = s.opponentTime - static_cast<float>(career.rng().rand() % 6) * 0.1f;
}

} // namespace

physics::CarStatsTable loadCarStats(const core::Vfs& vfs)
{
    physics::CarStatsTable t;
    if (auto b = vfs.read("cfg/carstats.ini"))
        physics::parseCarStats(std::string_view(reinterpret_cast<const char*>(b->data()), b->size()), t);
    return t;
}

CarSpec randomCarSpec(const game::GameData& d, const game::RandomCar& c)
{
    CarSpec s;
    if (c.gencar >= 0 && c.gencar < static_cast<int>(d.cars.size())) s.cmx = d.cars[static_cast<std::size_t>(c.gencar)].cmx;
    s.color = {c.rgb[0], c.rgb[1], c.rgb[2]};
    s.gloss = c.gloss;
    if (c.decal && c.decalName != "NONE") s.decal = c.decalName;
    s.rims = tireName(d, c.tires);
    s.mods = physics::Mods::uniform(c.mod).clamped();
    s.quarterTime = c.time;
    s.nitroLevel = c.nitro;
    return s;
}

CarSpec playerCarSpec(const game::Career& career)
{
    const game::Car* car = career.profile().currentCar();
    return car ? carSpec(career, *car) : CarSpec{};
}

CarSpec carSpec(const game::Career& career, const game::Car& c)
{
    const game::GameData& d = career.data();
    CarSpec s;
    const game::Car* car = &c;
    const int g = d.findCar(car->iniStr());
    if (g >= 0) s.cmx = d.cars[static_cast<std::size_t>(g)].cmx;
    s.color = {car->rgb[0], car->rgb[1], car->rgb[2]};
    s.gloss = car->gloss;
    if (car->decal) s.decal = game::getStr(car->decalName);
    std::vector<physics::PartStats> parts;
    for (const auto& p : car->parts)
        if (const game::PartDef* def = p.info(d))
            parts.push_back({static_cast<float>(def->spd), static_cast<float>(def->hp), static_cast<float>(def->gl),
                             static_cast<float>(def->gh), static_cast<float>(def->wtrac),
                             static_cast<float>(def->strac), static_cast<float>(def->clutch)});
    const physics::Tweaks tw{static_cast<float>(car->tweak[0]), static_cast<float>(car->tweak[1]),
                             static_cast<float>(car->tweak[2])};
    s.mods = physics::modsFromParts(parts, tw, career.raceable(*car));
    s.quarterTime = s.mods.hp * 700.0f + 180.0f; // cpCarStats::getGarageHorsepower (0x406360) (clamped to 17 by grabCarStats)
    const int n2o = d.findSlot("ENGINE_17");
    s.nitroLevel = n2o >= 0 && car->findSlotPart(d, n2o) >= 0 ? 1 : 0;
    const int rimSlot = d.findSlot("CHASSIS_04");
    if (const int k = rimSlot >= 0 ? car->findSlotPart(d, rimSlot) : -1; k >= 0)
        if (const game::PartDef* def = car->parts[static_cast<std::size_t>(k)].info(d); def && d.tireIndex(def->cmx) >= 0)
            s.rims = def->cmx;
    return s;
}

RaceSetup showroomSetup(game::Career& career, const core::Vfs& vfs, const game::Car& car)
{
    RaceSetup s;
    s.type = RaceType::Showroom;
    s.level = "AUTOSALES.LVL";
    s.player = carSpec(career, car);
    s.carStats = loadCarStats(vfs);
    s.burnoutPick = career.rng().rand() % 3; // Race_CreatePlayerCar (0x41e570) player car init
    return s;
}

RaceSetup quickRaceSetup(game::Career& career, const core::Vfs& vfs)
{
    const game::QuickRaceSetup q = career.quickRace();
    RaceSetup s;
    s.type = RaceType::QuickRace;
    s.location = q.location;
    s.player = randomCarSpec(career.data(), q.player);
    s.opponent = randomCarSpec(career.data(), q.opponent);
    s.carStats = loadCarStats(vfs);
    s.burnoutPick = career.rng().rand() % 3; // player car init (Race_CreatePlayerCar (0x41e570) before the AI)
    jitterOpponent(career, s);
    return s;
}

RaceSetup streetRaceSetup(game::Career& career, const core::Vfs& vfs, int racer, int location)
{
    const game::GameData& d = career.data();
    RaceSetup s;
    s.type = RaceType::Street;
    s.location = location;
    s.player = playerCarSpec(career);
    if (racer >= 0 && racer < static_cast<int>(d.racers.size())) {
        const game::Racer& r = d.racers[static_cast<std::size_t>(racer)];
        CarSpec o;
        if (r.car >= 0 && r.car < static_cast<int>(d.cars.size())) o.cmx = d.cars[static_cast<std::size_t>(r.car)].cmx;
        o.color = {r.r, r.g, r.b};
        o.gloss = r.gloss;
        if (r.decalFlag)
            if (const auto* list = d.decalsFor(upper(o.cmx));
                list && r.decalIndex >= 0 && r.decalIndex < static_cast<int>(list->size()))
                o.decal = (*list)[static_cast<std::size_t>(r.decalIndex)];
        o.rims = tireName(d, r.tires);
        o.mods = physics::Mods::uniform(physics::modValue(r.time)).clamped(); // Race_SetCarRecordTimeAndMods (0x418fb0)
        o.quarterTime = r.time;
        o.nitroLevel = 1; // Racers_BuildCarRecord (0x4660f0) (racer row -> car record) sets +0xd0 nitro level = 1 for every racer
        s.opponent = o;
    }
    s.carStats = loadCarStats(vfs);
    s.burnoutPick = career.rng().rand() % 3;
    jitterOpponent(career, s);
    return s;
}

RaceSetup dragRaceSetup(game::Career& career, const core::Vfs& vfs, int bracket)
{
    RaceSetup s;
    s.type = career.dragStage() == 0 ? RaceType::DragQualify : RaceType::DragStage;
    s.location = 5;
    s.bracket = bracket;
    s.player = playerCarSpec(career);
    s.opponent = randomCarSpec(career.data(), career.dragOpponent());
    s.carStats = loadCarStats(vfs);
    s.burnoutPick = career.rng().rand() % 3;
    jitterOpponent(career, s);
    return s;
}

} // namespace hr::race
