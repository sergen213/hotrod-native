// hr_career_ui garage screens: garage 0x0c, last minute tweaks 0x0d, paint shop 0x10, parts store 0x11
// (docs/re/screens/{garage,lastminute,paintshop,partstore}.md). The app calls these at start-up.
#pragma once

namespace hr::career_ui {

void registerGarageScreens();
// Self-test ops on the menu's career (devtools::Context::get<ui::MenuSystem>()):
//   {"op": "career_ui_mouse", "x": 30, "y": 150, "down": true | false, "dx": 40, "frames": 1}
//        optional absolute move, left button press/release and relative motion (slider drags), then frames
//   {"op": "career_ui_drag", "from": [x, y], "to": [x, y]}       press, move, release (garage drag & drop)
//   {"op": "career_ui_part", "slot": "ENGINE_00", "cur": 0}      set an installed part's durability (wear setup)
//   {"op": "career_ui_save_reload"}                               ProfileManager save + reload of the current profile
//   {"op": "career_ui_race_running", "level": "TRACK_TEST_00.LVL"} a race was started (stores it for race_drive)
//   {"op": "career_ui_pixel", "x": 600, "y": 430, "r": 8, "min": [r, g, b], "max": [r, g, b]}
//        mean colour of a canvas box of the last frame (3D car paint checks)
void registerGarageSelfTestOps();

} // namespace hr::career_ui
