# Display (screen 0x03)

## 1. Header

| item | value |
|---|---|
| screen id | 0x03 |
| vtable | vt_DisplayMenu 0x479a68 |
| ctor | 00438840 (backdrop `menu\display\display_background.jpg`, hit/ref TGAs; gamma index u16 +0x384 = 4, +0x388 = 0) |
| slot 0 dtor | 004388e0 |
| slot 1 hover | 00438c80 — draws active popup; default hover only if no popup and key is not 0xb8000000 / 0xb4000000 (the two check boxes have no hover image) |
| slot 2 drawStatics | 00438910 |
| slot 3 click | 00438cc0 |
| slot 5 update | 004393c0 |
| slot 6 enter | 00439470 |
| slot 7 frame | 00454020 (empty) |
| helper | 00439440 Back |

Entry point: options 0x01 rid 1 ("VIDEO", 00446050).

Member state: +0x384 u16 gamma index 0..9 (init 4 in ctor, **not** reset by enter, not saved);
+0x388 resolution index (copied from option 5 on enter); +0x38c anti-alias popup flag; +0x390 restart popup flag;
+0x394 "changed" flag.

## 2. Art

`DISPLAY_REF.REF` 23 records, `DISPLAY_HIT.HIT` 21 records (no HIT for rid 13 resolution text, rid 19 advanced
panel).

## 3. Elements (enter 00439470)

| idx | rid | REF rect | image | kind | pick key | blend | on screen |
|---|---|---|---|---|---|---|---|
| 0–9 | 0–9 | (483+21k,223,502+21k,269), k=0..9 | display_gammabar1..10.JPG (20x47) | static (manual) | — | 0 | gamma bars |
| 10 | 0x13 | (200,435,253,461) | display_advanced_options.jpg (406x82) | static (manual) | — | 0 | panel "Enable Full-Screen Anti-Aliasing / Enable Nitrous Boost Blur Effect" with two empty boxes; drawn with top-left (200,435) |
| 11 | — | — | display_antialias_popup.jpg | popup kind 0 (OK) at (212,194), flag +0x38c | — | — | "Antialiasing must be enabled for motion blur…" |
| 12 | — | — | display_restart_popup.jpg | popup kind 1 (Yes/No) at (212,194), flag +0x390 | — | — | "You must restart the game…" |
| 13 | 0xc | (37,228,83,262) | display_lt_res_arrow_roll.jpg | rollover | 0xff000000 | 0 | resolution ◄ |
| 14 | 0xe | (318,228,364,262) | display_rt_res_arrow_roll.jpg | rollover | 0xfc000000 | 0 | resolution ► |
| 15 | 10 | (424,227,471,265) | display_lt_gamma_arrow_roll.jpg | rollover | 0xf8000000 | 0 | gamma − |
| 16 | 0xb | (704,227,751,265) | display_rt_gamma_arrow_roll.jpg | rollover | 0xcc000000 | 0 | gamma + |
| 17 | 0x11 | (101,363,177,407) | display_worlddetail_low_roll.jpg | rollover | 0xc8000000 | 0 | World Detail Low |
| 18 | 0x12 | (216,364,292,408) | display_worlddetail_high_roll.jpg | rollover | 0xc4000000 | 0 | World Detail High |
| 19 | 0xf | (489,362,565,406) | display_texturedetail_low_roll.jpg | rollover | 0xc0000000 | 0 | Texture Detail Low |
| 20 | 0x10 | (600,362,676,406) | display_texturedetail_high_roll.jpg | rollover | 0xbc000000 | 0 | Texture Detail High |
| 21 | 0x14 | (563,444,591,472) | display_advanced_select.TGA (29x29 RGBA) | rollover | 0xb8000000 | 1 | anti-alias check mark |
| 22 | 0x15 | (563,479,591,507) | display_advanced_select.TGA | rollover | 0xb4000000 | 1 | blur check mark |
| 23 | 0x16 | (17,504,112,557) | display_back_roll.jpg | rollover | 0xb0000000 | 0 | BACK |

Unregistered REF: 13 (88,228,314,262) resolution text field. Gamma-bar HIT keys: f4, f0, ec, e8, e4, e0, dc, d8,
d4, d0 (bars 1..10).

## 4. Buttons (click 00438cc0)

Ignored while either popup is visible. cpMenu::click (0x4305a0) first (no optVars).

| rid / key | behaviour | sets "changed" (+0x394) |
|---|---|---|
| rid 10 | gamma index −1 if > 0 | no |
| rid 0xb | gamma index +1 if ≤ 8 (max 9) | no |
| gamma bar keys f4…d0 | gamma index = 0…9 | no |
| rid 0xc | if res index != 0: −1; then skip unsupported modes downward (see below) | yes |
| rid 0xe | res index = (res+1) mod 4; skip unsupported modes upward | yes |
| rid 0xf / 0x10 | option 8 (texture detail) = 0 / 1 | yes |
| rid 0x11 / 0x12 | option 7 (world detail) = 0 / 1 | yes |
| rid 0x14 | option 0xb (anti-alias) toggled; if now 0xb == 0 and 0xc != 0 → option 0xb = 1 and show anti-alias popup | yes |
| rid 0x15 | option 0xc (blur) toggled; if 0xb == 0 and 0xc != 0 → option 0xb = 1 and show anti-alias popup | yes |
| rid 0x16 | Back Display_OnBack (0x439440) | — |

Resolution index → mode: 0 = 800x600x16, 1 = 1024x768x16, 2 = 800x600x32, 3 = 1024x768x32. After a change the
loop calls `srGERD::getDisplayMode(w,h,bpp)`; while it returns -1: if the index did not decrease, `index =
(index+1) mod 4`; else `index -= 1`, clamped at 0 (loops forever if no mode is supported; original behaviour).

Back Display_OnBack (0x439440): if nothing changed (+0x394 == 0) → 0x01 options; else clear +0x394 and show the restart popup.

## 5. Text fields (drawStatics 00438910)

| field | x,y | font | format | source |
|---|---|---|---|---|
| resolution | `(REF[13].x0 + 0x28, REF[13].y0 + 8)` = (128,236) | +0xb4 | `"  %ux%ux%u"` (two leading spaces) → e.g. `"  800x600x16"` | width, height, bpp of +0x388 (table above) |

Also every frame: `option 5 value (g_Opt5Value (0x4a0200)) = +0x388`.

## 6. Dynamic images (drawStatics 00438910, in order)

1. Gamma bars idx 0 … gamma (gamma+1 bars, 1..10) at their REF, opaque.
2. Advanced panel idx 10 at REF[0x13] (200,435), opaque.
3. World detail: option 7 == 0 → idx 17 (Low) at REF[0x11], else idx 18 (High) at REF[0x12].
4. Texture detail: option 8 == 0 → idx 19 (Low) at REF[0xf], else idx 20 (High) at REF[0x10].
5. option 0xb != 0 → idx 21 check mark (alpha) at REF[0x14] (563,444).
6. option 0xc != 0 → idx 22 check mark at REF[0x15] (563,479).
7. Gamma applied every frame: `srGERD::setGamma(g,g,g)`, `g = (gamma+1)*0.1f + 0.5` (float k_GammaStep 0x479a90 = 0.1,
   double 0x477df8 = 0.5) → 0.6 … 1.5; default index 4 → 1.0.
8. Resolution text (§5), then default statics (none).

## 7. Popups

| index | image | kind | trigger | answer |
|---|---|---|---|---|
| 1 | display_antialias_popup.jpg | OK | blur enabled without AA | dismiss only |
| 2 | display_restart_popup.jpg | Yes/No | Back/Esc after a change | YES → PostMessageA WM_CLOSE (the game quits; it does not relaunch). NO → 0x01 options (settings kept; resolution applies next start) |

## 8. Keyboard / update (004393c0)

Menu_PollPopupAnswer (0x431190) first. If popup 2 was answered → as §7. Else if no popup answered and Esc pressed → Back
(Display_OnBack (0x439440)). Enter set: option 5 numChoices = 4 (`g_Opt5NumChoices` (0x4a01fc)), option 6 numChoices = 1 (`g_Opt6NumChoices` (0x4a0204)),
+0x388 = option 5, popup/changed flags cleared.

## 9. Sounds

Framework only.

## 10. UNKNOWN

- Gamma is not stored in any option: the index lives only in the screen object (default 4) and is applied to the
  device only while this screen is open; whether anything else re-applies gamma is unknown.
- How options 7, 8, 0xb, 0xc are consumed by the renderer (renderer doc).
- Option 5 default is 0xff (invalid) until SETTINGS.CFG sets it; the switch has no default case so the printed
  resolution would be garbage in that state (Race_LoadRace (0x46d380) resets invalid modes to 0 before a race).
