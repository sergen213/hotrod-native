// hr_career_ui hub screens: calendar 0x0f, map 0x09, racers 0x0b, stats 0x05, auto shopper 0x12-0x15,
// career/awards 0x1d and magazine 0x1e (docs/re/screens/*.md). The app calls these at start-up.
#pragma once

namespace hr::career_ui {

void registerHubScreens(); // ui::registerScreen for every hub screen
// Self-test ops on the menu's career (devtools::Context::get<ui::MenuSystem>()):
//   {"op": "career_ui_expect", "path": "money", "value": 5000 | "min": 1 | "max": 9}   game::toJson(menu career)
//   {"op": "career_ui_advance", "hours": 36}                                           Career::advanceTime
//   {"op": "career_ui_set", "money": 100000, "seed": 1, "map_tier": 4, "covers": 1}       test setup (seed: career rng)
void registerHubSelfTestOps();

} // namespace hr::career_ui
