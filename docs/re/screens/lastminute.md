# Last-minute tweaks (screen 0x0d)

Class vtable `0x479b2c` (plain cpMenu, ctor calls FUN_0042e040).

| slot | role | address |
|---|---|---|
| ctor | FUN_0043f6f0 | paths; `+0x3b0 = 0xb` |
| 0 | dtor | FUN_0043f7d0 (→ FUN_0043f7f0) |
| 1 | hover | default FUN_0042ffa0 |
| 2 | drawStatics | FUN_0043f800 (keep-tweaks tick, voice-tip photo, slider knobs, grey-out) |
| 3 | click | FUN_0043fd90 |
| 5 | update | FUN_00440200 (keys) |
| 6 | enter | FUN_0043ffb0 |
| 7 | frame | FUN_0043faa0 (slider dragging; no text) |
| 8, 9 | – | no-op |
| helpers | | FUN_00440240 back, FUN_00440280 race |

Entry: garage TEST TRACK (FUN_0043d360, after setting up the test-track level), racers screen RACE (FUN_004550c0, two call sites; stops sounds 0x1d/0x1b first), dragstrip (FUN_0043a200), stats (FUN_00452d10). See those docs for conditions.

## 2. Art

Backdrop `menu\lastminute\lastmin_background.jpg` (panel captions "TIRE PRESSURE", "FUEL MIXTURE", "WEIGHT ADJUST", note text, labels are baked in). `LASTMIN_REF.REF` 8 records, `LASTMIN_HIT.HIT` 7 records.
Unused art (never loaded): `lastmin_fuel/shock/tire_minus/plus_roll.JPG` (29x29).

## 3. Elements

| idx | rid | rect (REF) | image | kind | pick | blend | what |
|---|---|---|---|---|---|---|---|
| 0 | 1 | – | lastmin_redslider.jpg (9x29) | static, manual | – | 0 | idle knob surface |
| 1 | 1 | – | lastmin_greenslider.jpg (9x29) | static, manual | – | 0 | knob being dragged |
| 2 | 2 | 690,199,719,228 | lastmin_keeptweaks.jpg (30x30) | static, manual | HIT 0xf4 (no element) | 0 | "Keep Tweaks" tick box |
| 3 | 4 | 189,402,217,429 (origin) | lastmin_greyout.jpg (494x135) | static, manual | – | 0 | covers the WEIGHT ADJUST panel (189..682, 402..536) |
| 4 | 0 | 388,44,442,98 | generic\voicetip.jpg | static, manual | – | 0 | host photo |
| 5 | 0 | 388,44,442,98 | generic\voicetip_roll.jpg | rollover | 0xdc | 0 | voice tip |
| 6 | 6 | 14,515,96,559 | lastmin_back_roll.jpg (83x45) | rollover | 0xe4 | 0 | Back |
| 7 | 7 | 703,515,785,559 | lastmin_race_roll.jpg (83x45) | rollover | 0xe0 | 0 | Race! |

Slider tracks (no elements, HIT only):

| rid | rect | HIT key | slider | value field | car field |
|---|---|---|---|---|---|
| 1 | 98,168,477,196 | 0xfc | TIRE PRESSURE (left "Standard Pressure, Standard Traction", right "More Traction, durability hit") | double `+0x398` | car+0x78 |
| 3 | 169,320,548,348 | 0xec | FUEL MIXTURE (left "Rich", right "Lean, more HP, greater wear") | double `+0x3a0` | car+0x80 |
| 5 | 236,470,615,498 | 0xd8 | WEIGHT ADJUST (left "Tight Suspension", right "More Traction") — only with adjustable shocks | double `+0x3a8` | car+0x88 |

## 4. Buttons / actions (click FUN_0043fd90)

- key 0xf4 (Keep Tweaks box): `car+0x70 = !car+0x70`.
- otherwise generic option click (none), then by rid: 0 → play sound 0x16; 6 → back FUN_00440240; 7 → race FUN_00440280.

Back FUN_00440240: stop 0x16; switch to `+0x3b0` (if it is 5 it becomes 0x0b). Enter always sets `+0x3b0 = 0x0b` and nothing else writes it, so Back always goes to **0x0b (racers)**, also when coming from the garage test track.

Race FUN_00440280: stop 0x16; FUN_00417a10(0x4a04e0); store the three slider values into car+0x78/+0x80/+0x88 (doubles); FUN_00408b20(car); FUN_00417b80 (start the level prepared by the caller); if game mode `DAT_004a04e8` ∉ {6,7} the clock advances 2 hours (FUN_004628c0(career,2)); `DAT_004a0354 = 1` (leave menus, race starts).

## 5. Text

None.

## 6. Dynamic images (drawStatics FUN_0043f800)

1. If car+0x70 (keep tweaks) ≠ 0 → keeptweaks.jpg at REF[2].
2. voicetip.jpg at REF[0].
3. Knob for each slider: surface blitted opaque (backbuffer vfunc 0x7c, full 9x29) at
   `x = REF.x0 + trunc((REF.x1 − REF.x0) · value)`, `y = REF.y0`.
   Red knob normally, green while that slider is dragged; while dragging, the cursor position is forced to the knob (`DAT_004a0b4c = x`, `DAT_004a0b50 = y`).
   Order: tire (REF[1]), fuel (REF[3]); then if no adjustable shocks (`+0x390 == 0`) the greyout at REF[4], else the weight knob (REF[5]).
4. Default statics FUN_004304a0 (none).

Knobs are drawn before frame() updates the value, so they lag one frame.

## 7. Popups

None.

## 8. Keys, sliders, enter

- update FUN_00440200: Esc (DIK 1) → Back; Enter (DIK 0x1c) → Race.
- frame FUN_0043faa0(key): when no slider is active and the left button is held (`DAT_004a0b5c`):
  key 0xfc → drag tire, value = (mouseX − x0)/(x1 − x0) of REF[1]; key 0xec → fuel (REF[3]); key 0xd8 and shocks → weight (REF[5]). Starting a drag sets cursor-hidden `DAT_004a0b6c = 1` and `DAT_004a0b48 = 1`.
  While a slider is active: `value += mouseDX(DAT_004a0b54) · 0.005` (double 0x479b58), clamped to [0,1] (also on the start frame).
  When the button is released: all drag flags cleared, `DAT_004a0b48 = 0`, cursor shown again.
- Enter FUN_0043ffb0:
  - no current car, or FUN_00406130(car) false (missing/broken needed part) → switch to 0x0c (garage) immediately.
  - adjustable shocks `+0x390 = 1` iff the part in slot `CHASSIS_06` has id `C_Shocks_02`.
  - keep tweaks off (car+0x70 == 0): tire = 0.0, fuel = 0.5, weight = 0.0. On: tire = car+0x78, fuel = car+0x80, weight = car+0x88 if shocks else 0.0.

## 9. Sound

0x16 Last_Minute_Tweaks.ogg auto-played once per profile (flag in profile +0x15c, save.md) on enter (flag `DAT_004a0dc0`, not during pre-load `DAT_004a0a9c`); voicetip button; stopped by Back/Race.

## 10. UNKNOWN

- Meaning of `DAT_004a0b48` (menu-system +0x38) set during slider drags; scale of `DAT_004a0b54` (raw DirectInput dx or doubled).
- How the race code uses car+0x78/+0x80/+0x88 and resets them after the race (game-logic docs).
