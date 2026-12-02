# Garage (screen 0x0c, career hub)

Class vtable `0x479ad0` (cpMenu3D-derived: ctor calls FUN_004321b0, dtor FUN_00432360).

| slot | role | address |
|---|---|---|
| ctor | FUN_0043a9a0 | sets paths, camera (below), `tab(+0x400)=0`, `+0x384=2` |
| 0 | scalar dtor | FUN_0043abc0 (→ FUN_0043abe0) |
| 1 | hover | FUN_0043d330: default FUN_0042ffa0 unless a popup is active (FUN_00431050) or a drag is in progress (`+0x414`) |
| 2 | drawStatics | FUN_0043ad40 (tab backdrop, shelf, installed grid, drag & drop, overlays) |
| 3 | click | FUN_0043d360 |
| 4 | postCursor | default no-op |
| 5 | update | FUN_0043e4c0 (popup answers, Esc) |
| 6 | enter | FUN_0043df80 |
| 7 | frame | FUN_0043c130 (timers, all text, popups) |
| 9 | 3D | FUN_0043eef0 (car view) |
| 10 (+0x28) | back | FUN_0043e560 |
| helpers | | FUN_0043e5a0 install/uninstall, FUN_0043ed20 sell part, FUN_0043edf0 sell car, FUN_0043ee40 right-click description |

Entry (switch to 0x0c): parts store back/Esc (FUN_0044a8e0), paint shop back/Esc/after purchase (FUN_004475c0, FUN_004484a0, FUN_00448430), sell car / car select (re-enter, FUN_0043edf0, FUN_0043d360), last-minute enter when no raceable car (FUN_0043ffb0), and other screens' back buttons: calendar FUN_00435000, dragstrip FUN_0043a980, map FUN_00441bd0, profile FUN_0044c2b0, shopper FUN_0044f7f0 / FUN_00451660, stats FUN_004530e0 / FUN_00452d10, cpMenu3D base FUN_00431d20 / FUN_004321a0 (see those screens' docs for conditions).

Global data used (career object `DAT_004a0c30`):

| symbol | meaning |
|---|---|
| FUN_00463ad0(&career) | current car (0 = none) |
| `DAT_004a0c64` (career+0x34) | cash |
| `DAT_004a0d48` (career+0x118) | game clock in hours (see §8) |
| `DAT_004a0e6c..e70` (career+0x23c/0x240) | shelf: vector of 0xf0-byte part records (count FUN_004090e0(0x4a0e68)) |
| `DAT_004a0c00..c04` | slot table: 0x50-byte records loaded from `Slots_Engine/Body/Chassis.ini` + `Slot_Desc.ini`: +0 slot id string, +0x10 name, +0x20 short category, +0x24 "Needed", +0x28 ini, +0x38 u16 REF rid, +0x3a HIT col, +0x3c pick key, +0x40 vector of description lines |
| `DAT_004a0e54` (career+0x224) | owned cars (0x160 bytes each); current index career+0x114 |
| `DAT_004a04e8` | game mode: 1 test track, 3 multiplayer, 4 showroom (view car) |

Category / tab id (`+0x400`, part +0x38, slot +0x20): **0 = engine, 1 = body, 2 = chassis**.

Part record (0xf0, cpParts loader FUN_0045c0f0, token order of `P_*.ini`): +0x08 part id (`E_AirFilter_00`…), +0x18 PART_NAME (c_str at +0x1c), +0x38 u16 category, +0x3c durability left, +0x40 PART_DURA (max), +0x44 PART_COST, +0x60 double PART_INSTALL hours, +0x70 index of its icon element (relative to `+0x3e0`), +0x90 icon path (PART_GRAPHIC; files in `rod/images/`, prefix UNKNOWN), +0xa0/+0xb0/+0xc0 PART_DESC1/2/3 (c_str at +4).

## 2. Art

Backdrop `menu\garage\garage_background.jpg`. `GARAGE_REF.REF` 66 records (rid 0–65), `GARAGE_HIT.HIT` 51 records.
3D camera (ctor): `moveUp(0.2)`, `pitchAt((0, 0.3, 0), 1.0)`, FOV = π·(1/180)·45 (constants 0x479ac0, 0x4796a0, 0x479ac8).

## 3. Elements

Element vector order (index matters: code mutates `element[i].rid` every frame):

| idx | registration | image | rid (registered) | blend |
|---|---|---|---|---|
| 0 | static | garage\garage_select.tga (55x55) | 2 (overwritten) | 1 |
| 1 | static | garage\garage_no_durable.tga (55x55) | 2 (overwritten) | 1 |
| 2 | static | garage\garage_broken.tga (55x55) | 2 (overwritten) | 1 |
| 3 | static | garage\garage_body_block.jpg (315x278) | 27 | 0 |
| 4 | static | garage\garage_chassis_block.jpg | 27 | 0 |
| 5 | static | garage\garage_engine_block.jpg | 27 | 0 |
| 6 | static | generic\voicetip.jpg | 2 | 0 |
| 7 | popup | garage\garage_sellparts_popup.jpg, flag +0x404, Yes/No, (212,194) | – | |
| 8 | popup | garage\garage_sellcar_popup.jpg, flag +0x408, Yes/No, (212,194) | – | |
| 9 | popup | garage\garage_onblocks_popup.jpg, flag +0x40c, OK, (212,194) | – | |
| 10… | static ×N | part icons: list FUN_00461e60(&career) = unique icon paths of shelf parts then current car's installed parts; sets each part's +0x70 to its list index. `+0x3e0 = 10` = first icon element | 0 (overwritten) | 0 |
| then | rollovers | see table below | | 0 |

All rids (REF rect inclusive):

| rid | rect | image / kind | pick key | what |
|---|---|---|---|---|
| 0 | 373,37,427,91 | garage_sellparts_roll.JPG rollover | 0xfc | SELL PART button (also drop target) |
| 1 | 562,38,781,63 | text | – | date |
| 2 | 141,40,195,94 | voicetip.jpg static (idx 6) + voicetip_roll.JPG rollover | 0xff | voice-tip host photo |
| 3 | 204,53,319,89 | text | – | current cash |
| 4,6,14,15,17,25,26 | x 487–778, 19 px rows at y 101,121,141,161,181,201,221 | text | – | PART STATS lines |
| 5 | 440,113,471,177 | garage_shelf_uparrow_roll.JPG | 0xd8 | shelf page up |
| 7–13 | 13+60k,122 … 55x55 | shelf slots 0–6 (top row) | 0xf4,f0,ec,e8,e4,e0,dc | THE SHELF |
| 16 | 440,180,471,244 | garage_shelf_downarrow_roll.JPG | 0xb8 | shelf page down |
| 18–24 | 13+60k,182 … 55x55 | shelf slots 7–13 (bottom row) | 0xd4,d0,cc,c8,c4,c0,bc | THE SHELF |
| 27 | 3,246,317,271 | origin of body/chassis/engine block image (315x278 → covers y 246–523) | tabs: HIT 0xb4 (3–66), 0xb0 (71–165), 0xac (171–263), all y 246–271 | BODY / CHASSIS / ENGINE tabs; y0=246 is the install/uninstall drop line |
| 28 | 684,249,770,273 | garage_sellcar_roll.JPG | 0xf8 | SELL CAR |
| 29 | 327,264,419,294 | garage_parts_store_roll.JPG | 0x94 | PARTS STORE |
| 30 | 428,276,474,316 | garage_carselect_leftarrow_roll.JPG | 0x90 | previous car |
| 31 | 757,276,799,316 | garage_carselect_rightarrow_roll.JPG | 0x8c | next car |
| 32–36, 41–45, 47–50, 53–56 | 55x55 cells x 12/72/132/192/252, y 279/339/399/459 | part icons of installed parts (manual) | per slot from Slots_*.ini PICK (0xa8…0x4c) | installed-part grid (rid = Slots_*.ini REF column) |
| 37 | 478,279,753,313 | text (font +0xbc) | – | car name |
| 38 | 327,298,419,328 | garage_paintshop_roll.JPG | 0x74 | PAINT SHOP |
| 39 | 473,328,757,541 | 3D viewport | HIT 0x6c (no element, no action) | car view |
| 40 | 327,332,419,362 | garage_shopper_roll.JPG | 0x70 | AUTO SHOPPER |
| 46 | 327,366,419,396 | garage_calendar_roll.JPG | 0x44 | RACE CALENDAR |
| 51,52,57,58,59,61 | x 335–413, 16 px | text | – | BEST TIME, CURRENT HP, TRACTION, RESPECT, VALUE, TOP SPEED |
| 60 | 151,532,247,550 | text | – | HOURS WORKED |
| 62 | 685,559,796,596 | garage_race_roll.JPG | 0x38 | RACE!! |
| 63 | 18,564,110,594 | garage_profiles_roll.JPG | 0x48 | PROFILES |
| 64 | 460,569,546,593 | garage_viewcar_roll.JPG | 0x40 | VIEW CAR |
| 65 | 573,569,659,593 | garage_testrack_roll.JPG | 0x3c | TEST TRACK |

Shelf slot → rid table `DAT_0048bb4c` = {7,8,9,10,11,12,13,18,19,20,21,22,23,24}; HIT keys of slots 0..13 = 0xf4,f0,ec,e8,e4,e0,dc,d4,d0,cc,c8,c4,c0,bc (0xd8 is skipped: it is the up arrow).

Installed-grid slots (rid / pick, from `rod/cfg/Slots_*.ini`):
- Engine (tab 0): ENGINE_00 Block 32/0xa8, _01 Cam 33/0xa4, _02 Heads 34/0xa0, _03 Forced Induction 56/0x4c, _04 Distributer 45/0x78, _05 Plugs 35/0x9c, _06 Ignition 36/0x98, _07 Intake Manifold 41/0x88, _08 Air Intake 42/0x84, _09 Air filter 43/0x80, _10 Oil Cooler 44/0x7c, _11 Radiator 47/0x68, _12 FI_CARB 48/0x64, _13 Fuel Rail 49/0x60, _14 Fuel Filter 50/0x5c, _15 Fuel Pump 53/0x58, _16 Oil 54/0x54, _17 N2O 55/0x50.
- Body (tab 1): BODY_00 Paint 47/0x68, _01 Tail Lights 32/0xa8, _02 Head Lights 33/0xa4, _03 Fog Lights 41/0x88, _04 Decals 48/0x64, _07 Audio 42/0x84.
- Chassis (tab 2): CHASSIS_00 Drive Shaft 32/0xa8, _01 Transmission 33/0xa4, _02 Rear Gearing 34/0xa0, _03 Tires 35/0x9c, _04 Rims 41/0x88, _05 Rotors 42/0x84, _06 Shocks 43/0x80, _07 Springs 44/0x7c, _08 Sway Bars 49/0x60, _09 Traction Bars 50/0x5c, _10 Exhaust 47/0x68, _11 Header 48/0x64, _12 Catalytic 53/0x58.

## 4. Buttons / actions (click FUN_0043d360)

Click is ignored while any popup flag (+0x404/+0x408/+0x40c) is set, while dragging (+0x414), or while the post-drag cooldown `+0x418 > 0` (see §8). Generic option click FUN_004305a0 first (none bound). Then:
- key equals the pick key of an installed slot of the current tab → `sel(+0x3dc) = slotIndex+14`, `+0x430 = 0` (show part stats).
- key 0xb4/0xb0/0xac → `tab = 1/2/0` (body/chassis/engine), `sel = -1`.
- shelf keys → `sel = slot` (normally unreachable: a press on a slot starts a drag, §6).
- otherwise switch on element rid:

| rid | action | target |
|---|---|---|
| 0 SELL PART | FUN_0043ed20: if `sel` is a shelf slot holding a part (`page·14+sel < count`) → show sell-part popup (`+0x404=1`); if `sel ≥ 14` → `sel=-1`; `sel==-1` → nothing | – |
| 2 voicetip | play sound 0x14 | – |
| 5 shelf up | `page(+0x3e2)--` if > 0 | – |
| 16 shelf down | `page++` if `(page+1)·14 < shelfCount` | – |
| 28 SELL CAR | FUN_0043edf0: if a current car exists → sell-car popup (`+0x408=1`) | – |
| 29 PARTS STORE | stop 0x14 | 0x11 |
| 30 ◄ | FUN_00463a60: car index−1, wraps to last; if owned cars ≥ 2 → re-enter | 0x0c |
| 31 ► | FUN_004639f0: car index+1, wraps to 0; if owned cars (FUN_0043f1d0) ≥ 2 → re-enter | 0x0c |
| 38 PAINT SHOP | stop 0x14; only if a car exists: unload 3D (FUN_00432400) | 0x10 |
| 40 AUTO SHOPPER | stop 0x14 | 0x12 |
| 46 RACE CALENDAR | stop 0x14 | 0x0f |
| 62 RACE | stop 0x14. Multiplayer (mode 3): FUN_00411540(0x49e978) → 0x19. Else, if car exists and FUN_00406130(car) (raceable) → 0x09 map; car exists but not raceable → on-blocks popup (`+0x40c=1`); no car → nothing | 0x09 / 0x19 |
| 63 PROFILES | stop 0x14 | 0x0a |
| 64 VIEW CAR | stop 0x14; mode 3 or no car → nothing. Else level `SHOWROOM.LVL` (to `DAT_004bd0ac+0x138`), FUN_00417a10, mode `DAT_004a04e8=4`, FUN_00408b20(car), FUN_00417b80, `DAT_004a0354=1` (leave menus) | game (showroom) |
| 65 TEST TRACK | stop 0x14; mode 3 or no car → nothing; not raceable → on-blocks popup; else level `TRACK_TEST_00.LVL`, FUN_00417a10, mode 1, FUN_00408b20(car), FUN_00417b80 | 0x0d (last-minute tweaks; race starts from there) |

Raceable FUN_00406130: a car exists (`DAT_004a0c0c`) and every slot with Needed=1 has a part installed with durability > 0.

## 5. Text (all FUN_00456520 = font +0xb4 unless noted; frame FUN_0043c130)

Drawn every frame (car-dependent lines only when a car exists):

| rid | position | format | source |
|---|---|---|---|
| 37 | REF.x0+4, y0+4, **font +0xbc** (FUN_00456580) | `%s` | car name (char[] car+0x34, FUN_00408270) |
| 51 | REF.x0, y0 | `%4.2f` if car+0x50 ≤ 90.0 else `--.--` | best 1/4-mile time (double car+0x50) |
| 52 | x0, y0 | `%dhp` | trunc(FUN_00406450(car)·700 + 180) (FUN_00406360) |
| 57 | x0, y0 | `%s` | traction word FUN_00406920: t = (FUN_00406700+FUN_00406810)·0.5; t>0.9 `Excellent`, >0.7 `Good`, >0.3 `Fair`, else `Poor` |
| 58 | x0, y0 | `%d` | respect FUN_00463b60 = career+0x38 + FUN_004062d0(car) |
| 59 | x0, y0 | `$%d` | car value FUN_00406c00 = car+0x134 + Σ FUN_0045e0c0(installed part) |
| 61 | x0, y0 | `%4.2fmph` | double car+0x58 (top speed) |
| 60 | x0, y0 | `%d` | displayed hours worked `+0x3f4` (animated toward car+0x48, §8) |
| 1 | x0, y0 | `Week %d Day %d Hour %d` | FUN_00462000(displayed clock `+0x3f0`) → week+1, day+1, hour+1 |
| 3 | x0+4, y0+4 | `$%d` | cash `DAT_004a0c64` |

Part stats panel (only when `sel ≠ -1`):
- `+0x430 == 0` and `sel` is a shelf slot with a part (index page·14+sel), or `sel ≥ 14` and the slot `DAT_004a0bfc[sel-14]` has a part installed (FUN_00407040): lines at (REF.x0+4, REF.y0):
  rid 4 PART_NAME; rid 6 DESC1; rid 14 DESC2 (only if non-empty); rid 15 DESC3 (only if non-empty); rid 17 `InstallTime: %3.1f hours` (+0x60); rid 25 `Value: $%d` (FUN_0045dfd0, below); rid 26 `Durability: %d of %d` (+0x3c, +0x40).
- `sel ≥ 14` and slot empty → `+0x430 = 1`.
- `+0x430 == 1` and `sel ≥ 14`: slot description (Slot_Desc.ini lines of that slot, max 7) at (REF.x0, REF.y0) of rids 4,6,14,15,17,25,26 in order.

Part value FUN_0045dfd0 (also the sell price): if dur ≥ max → PART_COST; else PART_COST·0.75·dur/max; values below 5 become 5; truncated to int.

## 6. Dynamic images (drawStatics FUN_0043ad40, in this order)

1. Tab backdrop at REF[27] (opaque): tab 0 → engine_block, 1 → body_block, 2 → chassis_block. Invalid tab → reset to 0 and `sel=-1`.
2. Drag & drop (only when no popup is visible), §6a.
3. Shelf: items `page·14 … page·14+13` into slots 0..13 (rid table above). Each draws its icon element (rid set to the slot rid) opaque; overlay at the same rid (steady): durability 0 → `garage_broken.tga`; durability < 10 and dur/max ≤ 0.2 → `garage_no_durable.tga`. The item being dragged is not drawn in its slot.
4. Installed grid: for every slot record with category == tab whose part is installed, its icon at the slot rid; overlays as above but **blinking**: drawn only while timer `+0x3e8 > 0.5` (timer cycles 0..1.0 s). The dragged part is not drawn in place.
5. Selection highlight `garage_select.tga` (alpha) at the slot rid of `sel` (shelf rid table or slot +0x38) whenever `sel ≠ -1` (also for empty slots).
6. Dragged icon at (mouseX − grabX, mouseY − grabY) via FUN_00430230, then its overlay (no_durable/broken, not blinking) at the same point.
7. voicetip.jpg static (element 6) at REF[2]; then default statics FUN_004304a0 (none bound).

### 6a. Drag & drop (globals: mouse `DAT_004a0b4c/50`, left button held `DAT_004a0b5c`)

- Button held, not dragging: hit-test the mouse (FUN_0042fc90). If the key matches an installed slot of the current tab → `sel = index+14`, remember slot id in `DAT_004a0af0`, `+0x430=0`. Else if it is a shelf key → `sel = slot`, `+0x430=0`. Either case: `dragging(+0x414)=1`, grab offset = mouse − top-left of the HIT rect (FUN_0042feb0). Empty slots can be "picked" (nothing drawn).
- Button released while dragging (`+0x414` cleared afterwards):
  - shelf item (sel 0..13): if mouseY ≥ 246 (REF[27].y0) → install FUN_0043e5a0; else if the mouse is inside REF[0] (SELL PART) → FUN_0043ed20 (popup).
  - installed (sel ≥ 14): if mouseY ≤ 246 → uninstall FUN_0043e5a0.
  - anywhere else: nothing; the selection stays (a plain click therefore selects and shows stats).
- Install (shelf → car), FUN_0043e5a0: requires a part at that shelf index and a car. `tab = part.category`; clock += trunc(PART_INSTALL) hours (FUN_004628c0, may roll weeks/events); car+0x48 (hours worked) += trunc(PART_INSTALL); FUN_00407500 installs it; the part is removed from the shelf; the replaced part (if its id ≠ `NONE`) is pushed onto the shelf (FUN_0045d570); play-if-idle sound 0x0d (Work_On_It.WAV); `sel=-1`.
- Uninstall (car → shelf): refused for slots `BODY_00` (paint) and `BODY_04` (decals) (selection kept). Otherwise FUN_00407a60 removes it, the part goes to the shelf, sound 0x0d, `sel=-1`. No time cost.
- Install is accepted for a drop anywhere with y ≥ 246 (x is not checked); the part goes to its own slot.

Right click (FUN_0043ee40, start of frame, `DAT_004a0b68`, no popup): if the cursor is on an installed slot of the current tab → `sel = index+14`, `+0x430 = 1` (description).

## 7. Popups (FUN_0043e4c0 reads answers)

| popup | trigger | YES | NO |
|---|---|---|---|
| sellparts (Yes/No) | rid 0 click or drop on SELL PART with a shelf part selected | FUN_0043ed20: cash += part value (FUN_0045dfd0), remove part from shelf (FUN_0045d780), `sel=-1` | nothing |
| sellcar (Yes/No) | rid 28 with a car | FUN_00460c40: cash += car value (FUN_00406c00), car removed from the owned list; switch 0x0c (re-enter) | nothing |
| onblocks (OK) | RACE / TEST TRACK with a non-raceable car | dismiss | – |

All at (212,194), 400x110.

## 8. Keys, timers, 3D

- update FUN_0043e4c0: Esc (DIK 1) when no popup answer this frame (and popup id ≠ 3) → FUN_00432400 (unload 3D) then slot 10 FUN_0043e560: stop sound 0x14; mode 3 → FUN_00411540(0x49e978), switch 0x19; else switch 0x0a (profile). Esc while a Yes/No popup is open is not consumed by the popup and leaves the screen (UNKNOWN whether FUN_00431190 swallows Esc for Yes/No).
- frame FUN_0043c130 timers (dt = `DAT_004a0bf0`, seconds):
  - `+0x3e8` blink timer += dt, reset to 0 when > 1.0.
  - `+0x418` click cooldown: while dragging = 0.2; otherwise −= dt, clamped at 0.
  - `+0x3f8` tick timer += dt; when > 0.3: reset; if displayed clock `+0x3f0` < `DAT_004a0d48` → +1 hour and play sound 2 (KeyHit.WAV); if displayed hours worked `+0x3f4` < car+0x48 → +1. Enter sets `+0x3f0 = clock`, `+0x3f4 = car+0x48` (0 without car), so the counters only roll after installs.
- Clock layout FUN_00462000(h): week = h/36; r = h%36; r<8 → day 0, hour r; else day = (r−8)/4+1, hour = (r−8)%4. Displayed 1-based.
- Slot 9 FUN_0043eef0 (only when a car model is loaded, `+0x3d4`): viewport = REF[39] (x0, y0, x1−x0, y1−y0) multiplied by (screenW·(1/800), screenH·(1/600)) (floats 0x479b00 = 0.00125, 0x479afc = 0.0016667; screen size from `DAT_004bd0b0` vfunc +0x30), truncated; car node `+0x3b8` `rotateY(dt)` every frame (1 rad/s, always on); render FUN_00431c10(0).
- Enter FUN_0043df80: unload previous resources, `sel=-1`, `page=0`, clear drag/popup/cooldown flags, register elements; when not pre-loading (`DAT_004a0a9c==0`): FUN_00432400 then, if a car exists, load it into the 3D scene FUN_004325b0. Tab persists between visits.

## 9. Sound

- 0x14 Garage_Screen.ogg: auto once per profile (flag in profile +0x15c, save.md) on enter (flag `DAT_004a0dbc`, not during pre-load); voicetip button; stopped by every navigation button and Esc.
- 0x0d Work_On_It.WAV (play-if-idle) on install/uninstall; 2 KeyHit.WAV per clock hour ticked; 1/3 generic click/hover.

## 10. UNKNOWN

- Icon path prefix of part +0x90 (built by the parts loader FUN_0045c0f0).
- Meaning of FUN_00406450/FUN_00406700/FUN_00406810/FUN_004062d0 (car stat internals; owned by the game-logic docs).
