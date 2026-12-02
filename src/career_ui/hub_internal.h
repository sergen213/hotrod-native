// Shared state and helpers of the career hub screens (calendar, map, racers, career/awards, magazine, stats and the
// four Auto Shopper pages). These mirror globals of HotRod.exe that several screens read or poke (race setup track
// DAT_004a04f0, once-per-session voice-tip flags, the shopper's +0x388/+0x38c fields written by callers after a switch).
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "game/career.h"
#include "ui/menu.h"

#if __has_include("race/race_mode.h")
#include "race/race_mode.h"
#include "race/setup.h"
#define HR_CAREER_UI_HAVE_RACE 1
#else
#define HR_CAREER_UI_HAVE_RACE 0
#endif

namespace hr::career_ui {

using ui::MenuSystem;
using ui::Screen;
namespace sid = ui::screen_id;

// Game sound ids (ui.md §6).
namespace snd {
inline constexpr int RubberStamp = 0x0c, OpponentTip = 0x17, RacingEventsTip = 0x1b, ShopperTip = 0x1c,
                     SkipTip = 0x1d, StartingRaceTip = 0x1e;
}

struct HubState {
    // Once-per-session voice tips: DAT_004a0dc8 calendar, DAT_004a0db0 map, DAT_004a0db8 racers, DAT_004a0dd8 shopper.
    bool tipCalendar = false, tipMap = false, tipRacers = false, tipShopper = false;
    int track = 0; // DAT_004a04f0 lo16: 0..4 street locations, 5 drag strip
    // Shopper events / HR fields (+0x388 event index, +0x38c came-from screen) written by callers after the switch.
    int shopperEvent = -1, shopperFrom = -1;
    // Street race in progress (Stats screen + rematch): the racers draw, selected slot, racer id, pink slip,
    // map tier before the race (unlock banner).
    std::optional<game::RacersScreen> racers;
    int racerSel = 0, racer = -1;
    bool pinkSlip = false;
    std::uint32_t milestoneBefore = 0;
};
HubState& hub();

// Starts a street race against slot `sel` of `rs` (Career::startStreetRace + race setup), then Last Minute 0x0d.
// False when the model refuses (no car / no money).
bool startStreetRace(MenuSystem& m, const game::RacersScreen& rs, int sel, bool pinkSlip);
// FUN_00417a10 + FUN_004184e0 + switch to the dragstrip ladder 0x0e.
void startDragEvent(MenuSystem& m, int bracket);

// Factories.
std::unique_ptr<Screen> makeCalendar(MenuSystem& m);
std::unique_ptr<Screen> makeMap(MenuSystem& m);
std::unique_ptr<Screen> makeRacers(MenuSystem& m);
std::unique_ptr<Screen> makeCareer(MenuSystem& m);
std::unique_ptr<Screen> makeMagazine(MenuSystem& m);
std::unique_ptr<Screen> makeStats(MenuSystem& m);
std::unique_ptr<Screen> makeShopperCars(MenuSystem& m);
std::unique_ptr<Screen> makeShopperParts(MenuSystem& m);
std::unique_ptr<Screen> makeShopperEvents(MenuSystem& m);
std::unique_ptr<Screen> makeShopperHotRod(MenuSystem& m);

// FUN_00451660: Back of the events/HR pages.
void shopperEventsBack(MenuSystem& m);

} // namespace hr::career_ui
