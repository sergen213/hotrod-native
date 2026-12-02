// Self-test ops of hr_ui (MenuSystem from devtools::Context::get<ui::MenuSystem>(), set by the app):
//   {"op": "ui_goto", "screen": "options"}                       switch screens (name or id), renders 1 frame
//   {"op": "ui_click", "button": 2}  |  {"op": "ui_click", "x": 200, "y": 250}   click a rid of the current screen
//   {"op": "ui_move", "x": 200, "y": 250}                         move the cursor (hover), renders 1 frame
//   {"op": "ui_key", "key": "Escape"}  |  {"op": "ui_key", "text": "Reftest"}   SDL key names; text = one char/frame
//   {"op": "ui_expect_screen", "screen": "main"}
//   {"op": "ui_text_contains", "text": "REFTEST"}                 text printed during the last frame
//   {"op": "ui_expect_option", "index": 14, "value": 3, "saved": true}   live value; saved: re-read SETTINGS.CFG
//   {"op": "ui_expect_setting", "pointer": "/display/width", "value": 800}   re-reads settings.json
//   {"op": "ui_expect_profiles", "count": 1, "current": 0, "name": "reftest"}
//   {"op": "ui_expect_no_missing_screens"}
//   {"op": "ui_compare_reference", "reference": "...png", "max_rmse": 40, "optional": true}  last frame vs image;
//        optional: passes (skipped) when the reference file is absent (references are never committed)
#pragma once

namespace hr::ui {
void registerSelfTestOps();
}
