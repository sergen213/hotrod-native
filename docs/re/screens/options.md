# Options (screen 0x01)

## 1. Header

| item | value |
|---|---|
| screen id | 0x01 |
| vtable | vt_OptionsMenu 0x479c08 |
| ctor | 00445f90 (backdrop `menu\options\options_background.jpg`, `options_hit.tga`, `options_ref.tga`) |
| slot 0 dtor | 00446020 |
| slot 1 hover | 0042ffa0 (default) |
| slot 2 drawStatics | 0043f630 (= jmp cpMenu::drawStatics (0x4304a0), default) |
| slot 3 click | 00446050 |
| slot 5 update | 0043f6a0 (Esc → main) |
| slot 6 enter | 00446120 |
| slot 7 frame | 0042e190 (no-op) |

Entry points: main 0x00 rid 2 (004406f0); Back/Esc of controls 0x02 (00435d40 rid 0x26, 004365a0 via
Menu_SwitchToOptions (0x438830)), display 0x03 (Display_OnBack (0x439440), 004393c0), sound 0x04 (00451a80 rid 0x1c, 00438810),
credits 0x07 (00438770, 00438810). Menu_SwitchToOptions (0x438830) = "switch to 0x01".

## 2. Art

`OPTIONS_REF.REF` 5 records, `OPTIONS_HIT.HIT` 5 records (same rects).

## 3. Elements (enter 00446120)

| idx | rid | REF rect | image | kind | pick key | opt | blend | on screen |
|---|---|---|---|---|---|---|---|---|
| 0 | 0 | (100,235,220,276) | menu\options\options_sound_roll.jpg | rollover | 0xff000000 | 0 | 0 | SOUND |
| 1 | 1 | (100,282,212,324) | menu\options\options_video_roll.jpg | rollover | 0xf8000000 | 0 | 0 | VIDEO |
| 2 | 2 | (100,328,275,369) | menu\options\options_controller_roll.jpg | rollover | 0xf0000000 | 0 | 0 | CONTROLLER |
| 3 | 3 | (100,375,251,422) | menu\options\options_credits_roll.jpg | rollover | 0xe8000000 | 0 | 0 | CREDITS |
| 4 | 4 | (32,505,130,548) | menu\options\options_back_roll.jpg | rollover | 0xe0000000 | 0 | 0 | BACK |

## 4. Buttons (click 00446050; no cpMenu::click (0x4305a0) call)

| rid | target |
|---|---|
| 0 | 0x04 sound |
| 1 | 0x03 display |
| 2 | 0x02 controls |
| 3 | 0x07 credits |
| 4 | 0x00 main (Menu_BackToMain (0x4524d0)) |

## 5–7. Text, dynamic images, popups

None.

## 8. Keyboard (0043f6a0)

Esc (0x01) pressed → 0x00 main. No other keys.

## 9. Sounds

Framework only (1 click, 3 hover). No voice tip on this screen.

## 10. Game options table (`cpGameOptions` g_GameOptions (0x4a01d0)) — defaults

Constructor cpGameOptions::cpGameOptions (0x416260) then cpGameOptions::resetKeyBindings (0x4163b0) (cpGameOptions::define (0x416700)(idx, value, numChoices)); loaded/saved as
`SETTINGS.CFG` (cpGameOptions::load (0x416570) load at start-up, cpGameOptions::save (0x416520) save before each race). Value of option *i* lives at
g_GameOptions_Values `0x4a01d8 + 8*i`, numChoices at g_GameOptions_NumChoices `0x4a01d4 + 8*i`.

| idx | default value | numChoices | meaning (UI) |
|---|---|---|---|
| 1 | 1 | 3 | UNKNOWN (no UI in these screens) |
| 2 | 0 | 4 | controller type 0 none, 1 joystick, 2 gamepad, 3 wheel (controls.md) |
| 3 | 5 | 10 | controller sensitivity, 10 bars (controls.md) |
| 4 | 0 | 3 | UNKNOWN |
| 5 | 0xff | 6 (display enter sets 4) | resolution index (display.md) |
| 6 | 0 | 1 | display-device parameter (display enter forces numChoices 1) |
| 7 | 1 | 2 | world detail 0 low / 1 high |
| 8 | 0 | 2 | texture detail 0 low / 1 high |
| 9, 0xa | 0, 1 | 2 | UNKNOWN |
| 0xb | 0 | 2 | full-screen anti-aliasing |
| 0xc | 0 | 2 | nitrous boost blur (requires 0xb) |
| 0xd | 1 | 2 | sound FX enabled (0 = "Sound FX off" ticked) |
| 0xe | 6 | 12 | sound FX volume level (UI 0..9) |
| 0xf | 1 | 2 | CD audio enabled |
| 0x10 | 6 | 12 | CD audio volume level (UI 0..9) |
| 0x11 | 0 | 2 | UNKNOWN (reset by main → Play Game) |
| 0x12–0x23 | see controls.md | 1 | key bindings (DIK codes) |
| 0x24–0x2b | see controls.md | 1 | controller buttons 1..8 → bound action option index |
| 0x2c / 0x2d | 0x12 / 0x16 | 1 | controller up / down → action option index |
| 0x2e | 0 | 2 | disable menu background sounds |
| 0x2f | 0 | 2 | disable voice-tip playback |
