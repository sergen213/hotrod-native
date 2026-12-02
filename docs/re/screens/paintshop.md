# Paint shop (screen 0x10)

Class vtable vt_PaintShopMenu `0x479c38` (cpMenu3D-derived: ctor cpMenu3DCar::cpMenu3DCar (0x4321b0), dtor cpMenu3DCar::~cpMenu3DCar (0x432360)).

| slot | role | address |
|---|---|---|
| ctor | PaintShop_Ctor (0x4461b0) | defaults below; `+0x384 = 3` |
| 0 | dtor | PaintShop_ScalarDeletingDtor (0x4462b0) (→ PaintShop_Dtor (0x4462d0), releases knob surfaces +0x404/+0x408) |
| 1 | hover | Shopper_OnHover (0x44eab0): default hover unless a popup is active |
| 2 | drawStatics | PaintShop_DrawStatics (0x446610) |
| 3 | click | PaintShop_OnClick (0x4475c0) |
| 5 | update | PaintShop_Update (0x448430) (popup answer, Esc) |
| 6 | enter | PaintShop_Enter (0x447bf0) |
| 7 | frame | PaintShop_Frame (0x446ad0) (sliders, rotate/zoom, text) |
| 9 | 3D | PaintShop_Draw3D (0x446350) (viewport, autorotate, preview colour, gloss) |
| 10 (+0x28) | back | PaintShop_OnBack (0x4484a0) |
| helpers | | PaintShop_GetTotalCost (0x448830) cost, PaintShop_GetTotalHours (0x448850) hours, PaintShop_Buy (0x448870) buy, Paint_RgbToHsv (0x4486e0) RGB→HSV, Paint_HsvToRgb (0x4484c0) HSV→RGB |

Entry: garage PAINT SHOP (Garage_OnClick (0x43d360) rid 38, requires a car); parts store double-click on a `BODY_00`/`BODY_04` part (PartStore_OnClick (0x449a60)).

Prices come from the part catalog `g_PartsDb` (0x4a0c18) (Parts_FindById (0x45cc60)(id)), `rod/cfg/body/`:

| gloss `+0x40c` | button | part | PART_COST | PART_INSTALL (h) |
|---|---|---|---|---|
| 1 | Rattlecan | B_Paint_00 (P_PaintA.ini, "STOCK GLOSS PAINT") | 100 | 8 |
| 2 | Standard | B_Paint_01 (P_PaintB.ini, "CUSTOM PAINT") | 1000 | 48 |
| 3 | Custom | B_Paint_02 (P_PaintC.ini, "DELUXE CUSTOM PAINT") | 3000 | 96 |
| decal | any decal tile | B_Decal_00 (P_DecalA.ini, "DECAL SET") | 300 | 24 |

(values shipped; the game reads them at enter: hours trunc(+0x60) into `+0x410/+0x414/+0x418`, decal `+0x41c`; costs +0x44 into `+0x420/+0x424/+0x428`, decal `+0x42c`.)
Total cost PaintShop_GetTotalCost (0x448830) = cost[gloss] + (decal on ? decal cost : 0); total hours PaintShop_GetTotalHours (0x448850) = hours[gloss] + (decal on ? decal hours : 0).

## 2. Art

Backdrop `menu\paintshop\paint_background.jpg`. `PAINT_REF.REF` 31 records, `PAINT_HIT.HIT` 28 records.

## 3. Elements

| idx | registration | image | rid | pick | blend |
|---|---|---|---|---|---|
| 0 | static | generic\voicetip.jpg | 3 | – | 0 |
| 1 | popup | paint_nomoney_popup.JPG, flag +0x430, OK, (212,310) | | | |
| 2 | popup | paint_areyousure_popup.JPG, flag +0x434, Yes/No, (212,310) | | | |
| 3–17 | rollovers, see table | | | | 0 |

| rid | rect | image (rollover) | pick | what |
|---|---|---|---|---|
| 0 | 187,61,601,309 | – | – | 3D viewport "YOUR CAR" |
| 1,2,7,8,12,13,15,16 | 55x55 at x 636/696, y 70/130/190/250 | decal thumbnails (manual) | 0xe8,0xe4,0xe0,0xdc,0xd8,0xd4,0xd0,0xcc (tiles 0–7) | DECALS grid, 2 per row |
| 3 | 37,72,91,126 | generic\voicetip_roll.jpg | 0x94 | voice tip / host photo |
| 4 | 120,91,155,119 | paint_zoomin_roll.jpg | 0xff | zoom in (+) |
| 5 | 762,94,792,180 | paint_decalarrow_up.jpg | 0xc8 | decal rows up |
| 6 | 120,121,155,149 | paint_zoomout_roll.jpg | 0xfc | zoom out (−) |
| 9 | 120,151,155,185 | paint_rotateup_roll.jpg | 0xf8 | rotate up |
| 10 | 762,183,792,269 | paint_decalarrow_down.jpg | 0xc4 | decal rows down |
| 11 | 120,189,155,223 | paint_rotatedown_roll.jpg | 0xf4 | rotate down |
| 14 | 120,232,155,259 | paint_rotateleft_roll.jpg | 0xf0 | rotate left |
| 17 | 120,261,155,288 | paint_rotateright_roll.jpg | 0xec | rotate right |
| 18 | 630,317,761,342 | paint_nodecal_roll.jpg | 0xc0 | NO DECAL |
| 19 | 173,337,317,357 | paint_autorotate_roll.jpg | 0xbc | Auto-Rotate on/off |
| 20 | 465,337,609,358 | paint_resetdefault_roll.jpg | 0xb8 | Reset Default View |
| 21 | 617,387,788,412 | text | – | Your Money |
| 22 | 204,389,583,417 | slider track | HIT 0xb4 | TINT |
| 23 | 204,428,583,456 | slider track | HIT 0xb0 | COLOR INTENSITY |
| 24 | 204,468,583,496 | slider track | HIT 0xac | BRIGHTNESS |
| 25 | 617,469,788,494 | text | – | Total Cost and Time to Install |
| 26 | 646,511,763,563 | paint_buyit_roll.jpg | 0x98 | BUY IT!! |
| 27 | 20,517,102,561 | paint_back_roll.jpg | 0xa8 | Back |
| 28 | 287,537,312,562 | paint_gloss_rattlecan_select.JPG (26x26) | 0xa4 | Gloss: Rattlecan |
| 29 | 441,537,466,562 | paint_gloss_standard_select.jpg | 0xa0 | Gloss: Standard |
| 30 | 568,537,593,562 | paint_gloss_custom_select.jpg | 0x9e | Gloss: Custom |

Element indices of the gloss images: 15 (rattlecan), 16 (standard), 17 (custom); they double as the "selected" marker (§6).

## 4. Buttons / actions (click PaintShop_OnClick (0x4475c0))

Ignored while either popup flag is set.
- Decal tile key (tile t = 0..7): decal index `d = t + row(+0x3dc)·2`; if `d <` thumbnail count → texture override `+0x39c[d]` on the car (cpHierController::setTextureOverride(car, tex, 1)), `+0x3e0 = d`, decal on (`+0x3d8 = 1`).
- By rid:

| rid | action |
|---|---|
| 3 | play 0x18 |
| 5 | decal row−1 if > 0 |
| 10 | decal row+1 if row+4 < (count+1)/2 (count = thumbnails, Paint_GetDecalThumbCount (0x464ad0)(+0x3a8)) |
| 18 | remove texture override, decal off |
| 19 | autorotate `+0x3e4` toggled |
| 20 | car rotation = identity then rotateY(−1.57); zoom `+0x400 = 65.0`; camera FOV = π·(1/180)·65; autorotate on |
| 26 BUY IT | cost > cash → no-money popup; else are-you-sure popup |
| 27 Back | cpMenu3DCar::unloadCar (0x432400) (unload 3D), switch 0x0c (voice tip 0x18 is **not** stopped here) |
| 28/29/30 | gloss = 1/2/3 |

Rotate/zoom buttons (rids 4,6,9,11,14,17) have no click action; they act while held (§8).

## 5. Text (frame PaintShop_Frame (0x446ad0), font +0xb4)

| rid | position | format | value |
|---|---|---|---|
| 21 | x0+4, y0+4 | `$%d` | cash `g_ProfileMoney` (0x4a0c64) |
| 25 | x0+4, y0+4 | `$%d  %d hours` (two spaces) | PaintShop_GetTotalCost (0x448830) total cost, PaintShop_GetTotalHours (0x448850) total hours |

## 6. Dynamic images (drawStatics PaintShop_DrawStatics (0x446610), order)

1. voicetip.jpg (element 0) at REF[3]; default statics.
2. Decal thumbnails: for tile t = 0..7 at REF {1,2,7,8,12,13,15,16}[t] top-left, thumbnail surface `+0x3ac[t + row·2]` blitted opaque at its own size; stops at the first missing index.
3. Slider knobs: `paint_redslider.jpg` (9x29) or `paint_greenslider.jpg` while that slider is dragged, opaque, at `x = REF.x0 + trunc((REF.x1−REF.x0)·value)`, `y = REF.y0` for TINT (REF[22], float `+0x3f4`), INTENSITY (REF[23], `+0x3f8`), BRIGHTNESS (REF[24], `+0x3fc`). While dragging, the cursor is forced to the knob position.
4. Selected gloss marker: element 15/16/17 for gloss 1/2/3 at its REF.
5. Popups cpMenu::drawPopup (0x430f00).

Knob surfaces are created once (first enter) as srColorSurface copies.

## 7. Popups

| popup | trigger | answer |
|---|---|---|
| no money (OK) | BUY with cost > cash | dismiss |
| are you sure (Yes/No) | BUY with cost ≤ cash | YES (update PaintShop_Update (0x448430), flag already cleared): PaintShop_Buy (0x448870); if it returns 1 → switch 0x0c (garage). NO: nothing |

Buy PaintShop_Buy (0x448870): re-checks cost ≤ cash (else returns 0); cash −= cost; clock += total hours (Career_AdvanceClock (0x4628c0); car hours worked are **not** changed); RGB = HSV→RGB(h = 360 − tint·360, s = intensity, v = brightness) stored as floats car+0x60/+0x64/+0x68; car+0x6c (u16) = gloss; car+0x90 = decal on; car+0x94 = decal texture name (`%s` of its runtime name) or `NONE`; installs part B_Paint_0{gloss−1} into the car (Car_AddPart (0x407190)) and, if decal on, B_Decal_00; returns 1.

## 8. Keys, sliders, 3D

- update PaintShop_Update (0x448430): Esc (DIK 1) when no popup answer → cpMenu3DCar::unloadCar (0x432400), slot 10 PaintShop_OnBack (0x4484a0): stop 0x18, switch 0x0c.
- frame PaintShop_Frame (0x446ad0)(key). If a popup is visible the key is treated as 0.
  - Slider start (no slider active, left button held): key 0xb4 → tint, 0xb0 → intensity, 0xac → brightness; value = (mouseX − x0)/(x1 − x0) of its REF; sets `g_MenuCursorHidden (0x4a0b6c) = 1` (hide cursor), `g_MenuSliderDragging (0x4a0b48) = 1`.
  - Active slider: value += mouseDX(`g_MenuMouseDX` (0x4a0b54)) · 0.005 (float k_TopDrivePitchPerTach 0x4798a8), clamped [0,1].
  - Held buttons (left button down while hovering, per frame, dt = `g_MenuFrameDt` (0x4a0bf0)):
    0xf8 rotate up: rotation about the X axis by dt·1.1775 rad (double k_PaintShopRotSpeed 0x479c80);
    0xf4 rotate down: about X by dt·(−1.1775) (k_PaintRotateDownSpeed 0x479c78);
    0xf0 rotate left: about Y by dt·(−1.1775) (Util_Mat3RotateY (0x426070));
    0xec rotate right: about Y by dt·1.1775.
    The axes are built in a frame derived from the car's current world rotation via two `atan2` (heading) terms, then `setWorldSpaceRotation`. Each sets `g_MenuSliderDragging (0x4a0b48) = 1`.
    0xff zoom in: `+0x400 −= 5.0` per frame, below 15.0 → 15.0; 0xfc zoom out: `+= 5.0`, above 90.0 → 90.0; camera FOV = π·(1/180)·`+0x400` (degrees → radians).
  - Button released: slider flags cleared, `g_MenuSliderDragging (0x4a0b48) = 0`, cursor shown.
- Slot 9 PaintShop_Draw3D (0x446350) (car model loaded): viewport = REF[0] scaled like the garage; if autorotate → `rotateY(dt)` (1 rad/s); preview colour = HSV→RGB(360 − tint·360, s, v), each channel clamped [0,1], `round(c·255)` → vertex colour bytes `+0x3ce` R, `+0x3cd` G, `+0x3cc` B (cpHierController::setVertexColor with dword `+0x3cc`); env factor (shine) 0x10ffffff for gloss 1, 0x30ffffff for 2, 0x60ffffff for 3; render cpMenu3DCar::render (0x431c10)(0).
- Enter PaintShop_Enter (0x447bf0): popup flags = 0; register elements; not during pre-load: cpMenu3DCar::unloadCar (0x432400) and cpMenu3DCar::loadCar (0x4325b0) (load the current car into the scene: car node `+0x3b8` rotated Y by −1.57, decal textures `+0x39c` and thumbnails `+0x3ac` collected from the car model). Without a car the method returns after registration. With a car:
  - (tint, intensity, brightness) from RGB car+0x60/+0x64/+0x68 via Paint_RgbToHsv (0x4486e0) (standard max/min HSV, hue in degrees, +360 if negative; grey (s = 0) gives hue −1), then tint = 1 − hue/360 (float 0x479c8c = 1/360). Grey therefore gives tint ≈ 1.0028 (knob 1 px past the right end).
  - gloss = car+0x6c, 1 if 0 or > 3. Decal on = car+0x90; if on, the texture whose runtime name equals car+0x94 is applied and `+0x3e0` set.
  - prices/hours loaded (§1).
  - Decal row `+0x3dc`, autorotate and zoom are not reset on enter (ctor: row 0, autorotate 1, zoom 65.0, tint 0.5, intensity 0.9, brightness 0.9, gloss 1).

## 9. Sound

0x18 Paint_Car_Screen.ogg once per profile (flag in profile +0x15c, save.md) on enter (flag `g_VoiceTipPlayed_PaintShop` (0x4a0dcc), not during pre-load); voicetip button; stopped by Esc (not by Back).

## 10. UNKNOWN

- Camera FOV after enter before any zoom/reset (ctor does not call setFOV; base class / cpMenu3DCar::loadCar (0x4325b0) may). `+0x400` persists across visits.
- Exact multiplication order of the rotate-button matrices (code at 0x446d00–0x447330).
- `g_MenuSliderDragging` (0x4a0b48) meaning (menu-system +0x38).
