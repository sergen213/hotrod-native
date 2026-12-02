// Race setups as the original prepares them before the level load (gGameStats 0x4a04e0): quick race
// (FUN_00440a60), street race (Racers screen FUN_004550c0), drag events (FUN_00418670), and the player car record
// (FUN_00408b20). Every rand() goes through the career's Rng in the original order.
#pragma once

#include "race/session.h"

namespace hr::core {
class Vfs;
}

namespace hr::race {

// cfg/carstats.ini (FUN_0046c460); empty table when missing.
physics::CarStatsTable loadCarStats(const core::Vfs& vfs);

// FUN_00418a40 / FUN_00418fb0 random car (quick race, drag opponents).
CarSpec randomCarSpec(const game::GameData& data, const game::RandomCar& c);
// FUN_00408b20: the player's current car (mods from parts + tweaks, time hp*700+180, N2O = ENGINE_17 installed,
// rims = CHASSIS_04 part, paint). Null-free: a profile without a car gives a stock CARA_01.
CarSpec playerCarSpec(const game::Career& career);
CarSpec carSpec(const game::Career& career, const game::Car& car);

// FUN_00440a60: random location/time, random player and opponent cars, nitro 1; then the race-load rands
// (player burnout sound pick FUN_004293d0, AI time jitter FUN_0041e830).
RaceSetup quickRaceSetup(game::Career& career, const core::Vfs& vfs);
// Street race against cfg/racers row `racer` at `location` (Career::startStreetRace done by the caller).
RaceSetup streetRaceSetup(game::Career& career, const core::Vfs& vfs, int racer, int location);
// Drag event stage (Career::startDrag done; stage 0 = qualify, type 6, else type 7), location 5.
RaceSetup dragRaceSetup(game::Career& career, const core::Vfs& vfs, int bracket);
// Shopper VIEW CAR: type 4 showroom on AUTOSALES.LVL with `car` (a lot car), no opponent; Esc leaves to 0x12.
RaceSetup showroomSetup(game::Career& career, const core::Vfs& vfs, const game::Car& car);

} // namespace hr::race
