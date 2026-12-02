# Garage (screen 0x0c, career hub)

Class vtable vt_GarageMenu `0x479ad0` (cpMenu3D-derived: ctor calls cpMenu3DCar::cpMenu3DCar (0x4321b0), dtor cpMenu3DCar::~cpMenu3DCar (0x432360)).

| slot | role | address |
|---|---|---|
| ctor | Garage_Ctor (0x43a9a0) | sets paths, camera (below), `tab(+0x400)=0`, `+0x384=2` |
| 0 | scalar dtor | Garage_ScalarDtor (0x43abc0) (→ Garage_Dtor (0x43abe0)) |
| 1 | hover | Garage_OnHover (0x43d330): default cpMenu::hover (0x42ffa0) unless a popup is active (Menu_IsPopupBlocking (0x431050)) or a drag is in progress (`+0x414`) |
| 2 | drawStatics | Garage_DrawStatics (0x43ad40) (tab backdrop, shelf, installed grid, drag & drop, overlays) |
| 3 | click | Garage_OnClick (0x43d360) |
| 4 | postCursor | default no-op |
| 5 | update | Garage_Update (0x43e4c0) (popup answers, Esc) |
| 6 | enter | Garage_Enter (0x43df80) |
| 7 | frame | Garage_Frame (0x43c130) (timers, all text, popups) |
| 9 | 3D | Garage_Draw3D (0x43eef0) (car view) |
| 10 (+0x28) | back | Garage_OnBack (0x43e560) |
| helpers | | Garage_InstallOrUninstallPart (0x43e5a0) install/uninstall, Garage_SellShelfPart (0x43ed20) sell part, Garage_SellCar (0x43edf0) sell car, Garage_OnRightClickDescription (0x43ee40) right-click description |

Entry (switch to 0x0c): parts store back/Esc (PartStore_OnBack (0x44a8e0)), paint shop back/Esc/after purchase (PaintShop_OnClick (0x4475c0), PaintShop_OnBack (0x4484a0), PaintShop_Update (0x448430)), sell car / car select (re-enter, Garage_SellCar (0x43edf0), Garage_OnClick (0x43d360)), last-minute enter when no raceable car (LastMinute_Enter (0x43ffb0)), and other screens' back buttons: calendar Calendar_GoGarage (0x435000), dragstrip Career_AdvanceTime8hToGarage (0x43a980), map Map_BackToGarage (0x441bd0), profile ProfileMenu_OnNext (0x44c2b0), shopper Shopper_ReturnToGarage (0x44f7f0) / Shopper_EventsBack (0x451660), stats Stats_OnExit (0x4530e0) / Stats_EnterLastMinute (0x452d10), cpMenu3D base Menu_OnClickBackToGarage (0x431d20) / Menu_SwitchToGarage (0x4321a0) (see those screens' docs for conditions).

Global data used (career object `g_Profile` (0x4a0c30)):

| symbol | meaning |
|---|---|
| Career_GetCurrentCar (0x463ad0)(&career) | current car (0 = none) |
| `g_ProfileMoney` (0x4a0c64) (career+0x34) | cash |
| `g_ProfileClockHours` (0x4a0d48) (career+0x118) | game clock in hours (see §8) |
| `g_Profile_GarageShelfBegin (0x4a0e6c)..e70` (career+0x23c/0x240) | shelf: vector of 0xf0-byte part records (count Util_PartRecordVecCount (0x4090e0)(g_Profile_GarageShelf 0x4a0e68)) |
| `g_SlotRecordsBegin (0x4a0c00)..c04` | slot table: 0x50-byte records loaded from `Slots_Engine/Body/Chassis.ini` + `Slot_Desc.ini`: +0 slot id string, +0x10 name, +0x20 short category, +0x24 "Needed", +0x28 ini, +0x38 u16 REF rid, +0x3a HIT col, +0x3c pick key, +0x40 vector of description lines |
| `g_Profile_OwnedCars` (0x4a0e54) (career+0x224) | owned cars (0x160 bytes each); current index career+0x114 |
| `g_RaceType` (0x4a04e8) | game mode: 1 test track, 3 multiplayer, 4 showroom (view car) |

Category / tab id (`+0x400`, part +0x38, slot +0x20): **0 = engine, 1 = body, 2 = chassis**.

Part record (0xf0, cpParts loader cpParts::load (0x45c0f0), token order of `P_*.ini`): +0x08 part id (`E_AirFilter_00`…), +0x18 PART_NAME (c_str at +0x1c), +0x38 u16 category, +0x3c durability left, +0x40 PART_DURA (max), +0x44 PART_COST, +0x60 double PART_INSTALL hours, +0x70 index of its icon element (relative to `+0x3e0`), +0x90 icon path (PART_GRAPHIC; files in `rod/images/`, prefix UNKNOWN), +0xa0/+0xb0/+0xc0 PART_DESC1/2/3 (c_str at +4).

## 2. Art

Backdrop `menu\garage\garage_background.jpg`. `GARAGE_REF.REF` 66 records (rid 0–65), `GARAGE_HIT.HIT` 51 records.
3D camera (ctor): `moveUp(0.2)`, `pitchAt((0, 0.3, 0), 1.0)`, FOV = π·(1/180)·45 (constants k_GarageCamPi 0x479ac0, 0x4796a0, k_GarageCamFovDeg 0x479ac8).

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
| 10… | static ×N | part icons: list Career_CollectPartIcons (0x461e60)(&career) = unique icon paths of shelf parts then current car's installed parts; sets each part's +0x70 to its list index. `+0x3e0 = 10` = first icon element | 0 (overwritten) | 0 |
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

Shelf slot → rid table `k_GarageShelfRids` (0x48bb4c) = {7,8,9,10,11,12,13,18,19,20,21,22,23,24}; HIT keys of slots 0..13 = 0xf4,f0,ec,e8,e4,e0,dc,d4,d0,cc,c8,c4,c0,bc (0xd8 is skipped: it is the up arrow).

Installed-grid slots (rid / pick, from `rod/cfg/Slots_*.ini`):
- Engine (tab 0): ENGINE_00 Block 32/0xa8, _01 Cam 33/0xa4, _02 Heads 34/0xa0, _03 Forced Induction 56/0x4c, _04 Distributer 45/0x78, _05 Plugs 35/0x9c, _06 Ignition 36/0x98, _07 Intake Manifold 41/0x88, _08 Air Intake 42/0x84, _09 Air filter 43/0x80, _10 Oil Cooler 44/0x7c, _11 Radiator 47/0x68, _12 FI_CARB 48/0x64, _13 Fuel Rail 49/0x60, _14 Fuel Filter 50/0x5c, _15 Fuel Pump 53/0x58, _16 Oil 54/0x54, _17 N2O 55/0x50.
- Body (tab 1): BODY_00 Paint 47/0x68, _01 Tail Lights 32/0xa8, _02 Head Lights 33/0xa4, _03 Fog Lights 41/0x88, _04 Decals 48/0x64, _07 Audio 42/0x84.
- Chassis (tab 2): CHASSIS_00 Drive Shaft 32/0xa8, _01 Transmission 33/0xa4, _02 Rear Gearing 34/0xa0, _03 Tires 35/0x9c, _04 Rims 41/0x88, _05 Rotors 42/0x84, _06 Shocks 43/0x80, _07 Springs 44/0x7c, _08 Sway Bars 49/0x60, _09 Traction Bars 50/0x5c, _10 Exhaust 47/0x68, _11 Header 48/0x64, _12 Catalytic 53/0x58.

## 4. Buttons / actions (click Garage_OnClick (0x43d360))

Click is ignored while any popup flag (+0x404/+0x408/+0x40c) is set, while dragging (+0x414), or while the post-drag cooldown `+0x418 > 0` (see §8). Generic option click cpMenu::click (0x4305a0) first (none bound). Then:
- key equals the pick key of an installed slot of the current tab → `sel(+0x3dc) = slotIndex+14`, `+0x430 = 0` (show part stats).
- key 0xb4/0xb0/0xac → `tab = 1/2/0` (body/chassis/engine), `sel = -1`.
- shelf keys → `sel = slot` (normally unreachable: a press on a slot starts a drag, §6).
- otherwise switch on element rid:

| rid | action | target |
|---|---|---|
| 0 SELL PART | Garage_SellShelfPart (0x43ed20): if `sel` is a shelf slot holding a part (`page·14+sel < count`) → show sell-part popup (`+0x404=1`); if `sel ≥ 14` → `sel=-1`; `sel==-1` → nothing | – |
| 2 voicetip | play sound 0x14 | – |
| 5 shelf up | `page(+0x3e2)--` if > 0 | – |
| 16 shelf down | `page++` if `(page+1)·14 < shelfCount` | – |
| 28 SELL CAR | Garage_SellCar (0x43edf0): if a current car exists → sell-car popup (`+0x408=1`) | – |
| 29 PARTS STORE | stop 0x14 | 0x11 |
| 30 ◄ | Career_PrevCar (0x463a60): car index−1, wraps to last; if owned cars ≥ 2 → re-enter | 0x0c |
| 31 ► | Career_NextCar (0x4639f0): car index+1, wraps to 0; if owned cars (Career_CountOwnedCars (0x43f1d0)) ≥ 2 → re-enter | 0x0c |
| 38 PAINT SHOP | stop 0x14; only if a car exists: unload 3D (cpMenu3DCar::unloadCar (0x432400)) | 0x10 |
| 40 AUTO SHOPPER | stop 0x14 | 0x12 |
| 46 RACE CALENDAR | stop 0x14 | 0x0f |
| 62 RACE | stop 0x14. Multiplayer (mode 3): Mp_SendLobbyState (0x411540)(g_LobbyNet 0x49e978) → 0x19. Else, if car exists and cpCarStats::isRaceable (0x406130)(car) (raceable) → 0x09 map; car exists but not raceable → on-blocks popup (`+0x40c=1`); no car → nothing | 0x09 / 0x19 |
| 63 PROFILES | stop 0x14 | 0x0a |
| 64 VIEW CAR | stop 0x14; mode 3 or no car → nothing. Else level `SHOWROOM.LVL` (to `g_RaceGame (0x4bd0ac)+0x138`), cpGameStats::init (0x417a10), mode `g_RaceType (0x4a04e8)=4`, Car_BuildRaceCarRecord (0x408b20)(car), cpGameStats::setPlayerCar (0x417b80), `g_RaceStartRequested (0x4a0354)=1` (leave menus) | game (showroom) |
| 65 TEST TRACK | stop 0x14; mode 3 or no car → nothing; not raceable → on-blocks popup; else level `TRACK_TEST_00.LVL`, cpGameStats::init (0x417a10), mode 1, Car_BuildRaceCarRecord (0x408b20)(car), cpGameStats::setPlayerCar (0x417b80) | 0x0d (last-minute tweaks; race starts from there) |

Raceable cpCarStats::isRaceable (0x406130): a car exists (`g_CurrentCar` (0x4a0c0c)) and every slot with Needed=1 has a part installed with durability > 0.

## 5. Text (all Ui_DrawTextf (0x456520) = font +0xb4 unless noted; frame Garage_Frame (0x43c130))

Drawn every frame (car-dependent lines only when a car exists):

| rid | position | format | source |
|---|---|---|---|
| 37 | REF.x0+4, y0+4, **font +0xbc** (Ui_DrawTextfAlt (0x456580)) | `%s` | car name (char[] car+0x34, Car_GetName (0x408270)) |
| 51 | REF.x0, y0 | `%4.2f` if car+0x50 ≤ 90.0 else `--.--` | best 1/4-mile time (double car+0x50) |
| 52 | x0, y0 | `%dhp` | trunc(cpCarStats::getHorsePower (0x406450)(car)·700 + 180) (cpCarStats::getGarageHorsepower (0x406360)) |
| 57 | x0, y0 | `%s` | traction word cpCarStats::getHandlingLabel (0x406920): t = (cpCarStats::getWheelTraction (0x406700)+cpCarStats::getSuspensionTraction (0x406810))·0.5; t>0.9 `Excellent`, >0.7 `Good`, >0.3 `Fair`, else `Poor` |
| 58 | x0, y0 | `%d` | respect Profile_GetTotalRespect (0x463b60) = career+0x38 + cpCarStats::getPartRespect (0x4062d0)(car) |
| 59 | x0, y0 | `$%d` | car value Car_GetValue (0x406c00) = car+0x134 + Σ Part_GetInstalledValue (0x45e0c0)(installed part) |
| 61 | x0, y0 | `%4.2fmph` | double car+0x58 (top speed) |
| 60 | x0, y0 | `%d` | displayed hours worked `+0x3f4` (animated toward car+0x48, §8) |
| 1 | x0, y0 | `Week %d Day %d Hour %d` | Calendar_SplitHours (0x462000)(displayed clock `+0x3f0`) → week+1, day+1, hour+1 |
| 3 | x0+4, y0+4 | `$%d` | cash `g_ProfileMoney` (0x4a0c64) |

Part stats panel (only when `sel ≠ -1`):
- `+0x430 == 0` and `sel` is a shelf slot with a part (index page·14+sel), or `sel ≥ 14` and the slot `g_SlotTableSlots (0x4a0bfc)[sel-14]` has a part installed (Car_FindSlotPart (0x407040)): lines at (REF.x0+4, REF.y0):
  rid 4 PART_NAME; rid 6 DESC1; rid 14 DESC2 (only if non-empty); rid 15 DESC3 (only if non-empty); rid 17 `InstallTime: %3.1f hours` (+0x60); rid 25 `Value: $%d` (Part_GetSellValue (0x45dfd0), below); rid 26 `Durability: %d of %d` (+0x3c, +0x40).
- `sel ≥ 14` and slot empty → `+0x430 = 1`.
- `+0x430 == 1` and `sel ≥ 14`: slot description (Slot_Desc.ini lines of that slot, max 7) at (REF.x0, REF.y0) of rids 4,6,14,15,17,25,26 in order.

Part value Part_GetSellValue (0x45dfd0) (also the sell price): if dur ≥ max → PART_COST; else PART_COST·0.75·dur/max; values below 5 become 5; truncated to int.

## 6. Dynamic images (drawStatics Garage_DrawStatics (0x43ad40), in this order)

1. Tab backdrop at REF[27] (opaque): tab 0 → engine_block, 1 → body_block, 2 → chassis_block. Invalid tab → reset to 0 and `sel=-1`.
2. Drag & drop (only when no popup is visible), §6a.
3. Shelf: items `page·14 … page·14+13` into slots 0..13 (rid table above). Each draws its icon element (rid set to the slot rid) opaque; overlay at the same rid (steady): durability 0 → `garage_broken.tga`; durability < 10 and dur/max ≤ 0.2 → `garage_no_durable.tga`. The item being dragged is not drawn in its slot.
4. Installed grid: for every slot record with category == tab whose part is installed, its icon at the slot rid; overlays as above but **blinking**: drawn only while timer `+0x3e8 > 0.5` (timer cycles 0..1.0 s). The dragged part is not drawn in place.
5. Selection highlight `garage_select.tga` (alpha) at the slot rid of `sel` (shelf rid table or slot +0x38) whenever `sel ≠ -1` (also for empty slots).
6. Dragged icon at (mouseX − grabX, mouseY − grabY) via cpMenu::drawElementAt (0x430230), then its overlay (no_durable/broken, not blinking) at the same point.
7. voicetip.jpg static (element 6) at REF[2]; then default statics cpMenu::drawStatics (0x4304a0) (none bound).

### 6a. Drag & drop (globals: mouse `g_MenuMouseX (0x4a0b4c)/50`, left button held `g_MenuLeftButtonHeld` (0x4a0b5c))

- Button held, not dragging: hit-test the mouse (cpMenu::hitTest (0x42fc90)). If the key matches an installed slot of the current tab → `sel = index+14`, remember slot id in `g_GarageSelSlotId` (0x4a0af0), `+0x430=0`. Else if it is a shelf key → `sel = slot`, `+0x430=0`. Either case: `dragging(+0x414)=1`, grab offset = mouse − top-left of the HIT rect (cpMenu::findElementByPickKey (0x42feb0)). Empty slots can be "picked" (nothing drawn).
- Button released while dragging (`+0x414` cleared afterwards):
  - shelf item (sel 0..13): if mouseY ≥ 246 (REF[27].y0) → install Garage_InstallOrUninstallPart (0x43e5a0); else if the mouse is inside REF[0] (SELL PART) → Garage_SellShelfPart (0x43ed20) (popup).
  - installed (sel ≥ 14): if mouseY ≤ 246 → uninstall Garage_InstallOrUninstallPart (0x43e5a0).
  - anywhere else: nothing; the selection stays (a plain click therefore selects and shows stats).
- Install (shelf → car), Garage_InstallOrUninstallPart (0x43e5a0): requires a part at that shelf index and a car. `tab = part.category`; clock += trunc(PART_INSTALL) hours (Career_AdvanceClock (0x4628c0), may roll weeks/events); car+0x48 (hours worked) += trunc(PART_INSTALL); Car_InstallPart (0x407500) installs it; the part is removed from the shelf; the replaced part (if its id ≠ `NONE`) is pushed onto the shelf (PartList_PushBack (0x45d570)); play-if-idle sound 0x0d (Work_On_It.WAV); `sel=-1`.
- Uninstall (car → shelf): refused for slots `BODY_00` (paint) and `BODY_04` (decals) (selection kept). Otherwise Car_RemovePart (0x407a60) removes it, the part goes to the shelf, sound 0x0d, `sel=-1`. No time cost.
- Install is accepted for a drop anywhere with y ≥ 246 (x is not checked); the part goes to its own slot.

Right click (Garage_OnRightClickDescription (0x43ee40), start of frame, `g_MenuRightClicked` (0x4a0b68), no popup): if the cursor is on an installed slot of the current tab → `sel = index+14`, `+0x430 = 1` (description).

## 7. Popups (Garage_Update (0x43e4c0) reads answers)

| popup | trigger | YES | NO |
|---|---|---|---|
| sellparts (Yes/No) | rid 0 click or drop on SELL PART with a shelf part selected | Garage_SellShelfPart (0x43ed20): cash += part value (Part_GetSellValue (0x45dfd0)), remove part from shelf (Parts_EraseShelfPart (0x45d780)), `sel=-1` | nothing |
| sellcar (Yes/No) | rid 28 with a car | Career_SellCurrentCar (0x460c40): cash += car value (Car_GetValue (0x406c00)), car removed from the owned list; switch 0x0c (re-enter) | nothing |
| onblocks (OK) | RACE / TEST TRACK with a non-raceable car | dismiss | – |

All at (212,194), 400x110.

## 8. Keys, timers, 3D

- update Garage_Update (0x43e4c0): Esc (DIK 1) when no popup answer this frame (and popup id ≠ 3) → cpMenu3DCar::unloadCar (0x432400) (unload 3D) then slot 10 Garage_OnBack (0x43e560): stop sound 0x14; mode 3 → Mp_SendLobbyState (0x411540)(g_LobbyNet 0x49e978), switch 0x19; else switch 0x0a (profile). Esc while a Yes/No popup is open is not consumed by the popup and leaves the screen (UNKNOWN whether Menu_PollPopupAnswer (0x431190) swallows Esc for Yes/No).
- frame Garage_Frame (0x43c130) timers (dt = `g_MenuFrameDt` (0x4a0bf0), seconds):
  - `+0x3e8` blink timer += dt, reset to 0 when > 1.0.
  - `+0x418` click cooldown: while dragging = 0.2; otherwise −= dt, clamped at 0.
  - `+0x3f8` tick timer += dt; when > 0.3: reset; if displayed clock `+0x3f0` < `g_ProfileClockHours` (0x4a0d48) → +1 hour and play sound 2 (KeyHit.WAV); if displayed hours worked `+0x3f4` < car+0x48 → +1. Enter sets `+0x3f0 = clock`, `+0x3f4 = car+0x48` (0 without car), so the counters only roll after installs.
- Clock layout Calendar_SplitHours (0x462000)(h): week = h/36; r = h%36; r<8 → day 0, hour r; else day = (r−8)/4+1, hour = (r−8)%4. Displayed 1-based.
- Slot 9 Garage_Draw3D (0x43eef0) (only when a car model is loaded, `+0x3d4`): viewport = REF[39] (x0, y0, x1−x0, y1−y0) multiplied by (screenW·(1/800), screenH·(1/600)) (floats 0x479b00 = 0.00125, 0x479afc = 0.0016667; screen size from `g_Keyboard` (0x4bd0b0) vfunc +0x30), truncated; car node `+0x3b8` `rotateY(dt)` every frame (1 rad/s, always on); render cpMenu3DCar::render (0x431c10)(0).
- Enter Garage_Enter (0x43df80): unload previous resources, `sel=-1`, `page=0`, clear drag/popup/cooldown flags, register elements; when not pre-loading (`g_MenuPreloading (0x4a0a9c)==0`): cpMenu3DCar::unloadCar (0x432400) then, if a car exists, load it into the 3D scene cpMenu3DCar::loadCar (0x4325b0). Tab persists between visits.

## 9. Sound

- 0x14 Garage_Screen.ogg: auto once per profile (flag in profile +0x15c, save.md) on enter (flag `g_VoiceTipPlayed_Garage` (0x4a0dbc), not during pre-load); voicetip button; stopped by every navigation button and Esc.
- 0x0d Work_On_It.WAV (play-if-idle) on install/uninstall; 2 KeyHit.WAV per clock hour ticked; 1/3 generic click/hover.

## 10. UNKNOWN

- Icon path prefix of part +0x90 (built by the parts loader cpParts::load (0x45c0f0)).
- Meaning of cpCarStats::getHorsePower (0x406450)/cpCarStats::getWheelTraction (0x406700)/cpCarStats::getSuspensionTraction (0x406810)/cpCarStats::getPartRespect (0x4062d0) (car stat internals; owned by the game-logic docs).
