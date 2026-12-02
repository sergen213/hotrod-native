// Car performance stats feeding the drag-race model: the seven part "mods", getModValue and carstats.ini.
// Reverse-engineered from HotRod.exe; see docs/re/physics.md §2-3.
#pragma once

#include <array>
#include <span>
#include <string_view>

namespace hr::physics {

// Seven part modifiers in part-file order (PART_SPD, PART_HP, PART_GL, PART_GH, PART_WTRAC, PART_STRAC,
// PART_CLUTCH); vehicle fields +0x39c, +0x384, +0x394, +0x398, +0x388, +0x38c, +0x390.
struct Mods {
    float maxSpd = 0, hp = 0, gearLo = 0, gearHi = 0, wTrac = 0, sTrac = 0, clutch = 0;
    static Mods uniform(float m) { return {m, m, m, m, m, m, m}; }
    Mods clamped() const; // cpVehiclePhysics::addModsClamped (0x4688d0) clamp each to [0,1]
};

using PartStats = Mods; // raw per-part values (unclamped)

// Last-minute tweak sliders (car stats +0x78 tire pressure, +0x80 fuel mixture, +0x88 shocks), each [0,1].
struct Tweaks {
    float tire = 0, mix = 0, shock = 0;
};

// cpCarStats getters 0x406380..0x406b30: per-field sum over installed parts, tweak multiplier (+10 % max),
// hp forced to 0 unless the engine is complete (cpCarStats::isRaceable (0x406130)), clamp [0,1].
Mods modsFromParts(std::span<const PartStats> parts, const Tweaks& tweaks = {}, bool engineComplete = true);

// 0x419170 getModValue: quarter-mile time (s) -> mod level, the opponent generator's calibration table.
float modValue(float t);

// The player's car record +0, read by the race as its "quarter time" (g_PlayerCarQuarterTime 0x4a06d8) for grabCarStats, is actually
// cpCarStats::getGarageHorsepower (0x406360) = 700 * hp + 180 (the garage horsepower) written by Car_BuildRaceCarRecord (0x408b20), so the player always gets the
// CLASS_A accel row (t clamped to 17). AI records hold their real target time.
inline float playerRecordTime(float hp) { return 700.0f * hp + 180.0f; }

// Stock (level-1) lot car: part 0 of every Needed slot (Car_BuildRandomParts (0x407cc0)) sums to these mods for every car model.
inline constexpr Mods kStockMods{0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 0.05f, 0.1f};

// cfg/carstats.ini rows CLASS_A..CLASS_S (class ETs 17, 15, 13, 10, 7): Gear0..Gear5 free-rev accel.
struct CarStatsTable {
    std::array<std::array<float, 6>, 5> accel{};
};
bool parseCarStats(std::string_view ini, CarStatsTable& out); // cpVehicleStats::load (0x46c460)
// 0x46c630 grabCarStats: clamp t to [7,17], lerp the bracketing rows. Result goes to vehicle +0x150.
std::array<float, 6> grabCarStats(const CarStatsTable& table, float t);

} // namespace hr::physics
