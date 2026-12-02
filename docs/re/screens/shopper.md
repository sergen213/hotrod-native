# Screens 0x12–0x15 — Auto Shopper (newspaper)

Four screens sharing one newspaper layout: tabs at the top (rid 0 "Auto Deals", rid 1 "Parts Galore",
rid 2 "Upcoming Events", identical rects on all four pages), Back at bottom-left, "Your Money" at bottom-right.
The active tab is shown by drawing its `*_roll` image as a static every frame.

Common facts:
- All popups are at (212,194) (`0xd4,0xc2`) and are *paper* popups: the framework marks a popup paper when its path
  contains `shopper_` (string at s_ShopperPrefix 0x48a0bc; ui.md §4 says `shopper\` — wrong), so YES/NO/OK rolls use
  `generic\popup_paper_*_roll.JPG`.
- Shopper data lives in the player object `g_Profile` (0x4a0c30) (offsets relative to it): money `+0x34` (`g_ProfileMoney` (0x4a0c64)),
  date in hours `+0x118` (`g_ProfileClockHours` (0x4a0d48)), event list vector `+0x250/+0x254` (`g_Profile_EventSchedule (0x4a0e80)/84`, 0x1c-byte records),
  6 shopper cars `+0x260` (`g_Profile_ShopperCars` (0x4a0e90), 0x160 bytes each), car sold flags `+0xab8` (`g_Profile_ShopperCarSold (0x4a16e8)[6]`),
  shopper parts object `+0xaa0` (`g_Profile_ShopperParts` (0x4a16d0); vector `g_Profile_ShopperPartsBegin (0x4a16d8)/dc` of 15 × 0xf0-byte parts),
  part sold flags `+0xad0` (`g_ShopperPartSoldFlags (0x4a1700)[15]`), car description index `+0xb0c` (`g_ShopperCarDescIndex` (0x4a173c), u16[6]).
  The weekly generator of these lists is outside this doc (week rollover Career_AdvanceClock (0x4628c0) → Career_WeeklyRefresh (0x462930)/Career_GenerateEvent (0x4623a0)).
- Calendar (Calendar_SplitHours (0x462000)): `week = date / 36`; `r = date % 36`; day = r<8:0, 8–11:1, 12–15:2, 16–19:3, 20–23:4,
  24–27:5, ≥28:6 (6 = Saturday, race day).
- Hot Rod Tour week test used by the "Upcoming Events" tab: cars page `week % 48 == 20` (0044d9f0, divisor 0x30),
  parts page and calendar `week % 52 == 20` (0044ed90 / Calendar_OnClick (0x434620), divisor 0x34). Faithful port keeps both.
- Event record (0x1c): +0 week, +4 u16 title (0 = Hot Rod tour, 1..13 = event art), +0xc registered,
  +0x14 registered bracket class (0..3, 4 = tour), +0x18 u16 final placing.
- Fee/prize table Career_GetBracketFeePrize (0x463d00)(class, place) — see dragstrip.md (fees 50/100/200/300/500; 1st prize
  300/600/1500/2550/5000).

---

## 0x12 Auto shopper: cars ("Big Daddy Rocco's Auto Sales")

Vtable vt_ShopperCarsMenu `0x479d44`: dtor 0044d3c0, hover 0044d800, drawStatics 0044d3f0, click 0044d9f0, update 0044e150,
enter 0044df80, frame 0042e190 (no-op). Ctor 0044d320 (+0x384 selected slot = -1, +0x3a0 = 0).
Fields: +0x384 selected slot (-1 none; **not** reset on enter, persists across visits), +0x388 name buffer (20 chars),
+0x39c name length, +0x3a0 number of car models, +0x3a4 "you sure" popup, +0x3a8 "no money" popup,
+0x3ac naming mode.

Entry: Garage rid 0x28 (Garage_OnClick (0x43d360)); Profile (0044c220/0044c2b0) when the loaded/new profile has no car;
post-race type 4 (view car) returns here unless the level was `SHOWROOM_LVL`; tabs from 0x13/0x14/0x15.

Art: backdrop `menu\shopper_cars\shopper_cars_background.jpg`; REF 24, HIT 11.

### Elements (enter 0044df80)

| idx | image (menu\shopper_cars\…) | kind | rid | pick | blend |
|---|---|---|---|---|---|
| 0 | shopper_cars_autodeals_roll.jpg | static (active tab) | 0 | – | 0 |
| 1 | shopper_cars_sold.tga (143x77) | static, rid rewritten | 0 | – | 1 |
| 2 | shopper_cars_selected.tga (143x77) | static, rid rewritten | 0 | – | 1 |
| 3 | shopper_cars_namecar_popup.JPG (400x110) | static, drawn manually at (212,194) | 0 | – | 0 |
| 4 | menu\generic\popup_paper_ok_roll.JPG (68x33) | static, drawn manually at (538,266) | 0 | – | 0 |
| 5 | shopper_cars_nomoney_popup.JPG | popup OK, flag +0x3a8 | – | – | – |
| 6 | shopper_cars_yousure_popup.JPG | popup YesNo, flag +0x3a4 | – | – | – |
| 7–23 | shopper_cars_desc_01 … _17.jpg (218x29) | static, rid rewritten | 0 | – | 0 |
| 24.. | one per car model: path at +0x44 of each 0x50-byte record of the model table `g_GenCarInfoBegin (0x49064c)..g_GenCarInfoEnd (0x490650)` (`shopper_cars_car_A…T.jpg`, 143x77) | static, rid rewritten | 0 | – | 0 |
| +0 | shopper_cars_autoparts_roll.jpg | rollover | 1 | 0xfc | 0 |
| +1 | shopper_cars_events_roll.jpg | rollover | 2 | 0xf8 | 0 |
| +2 | shopper_cars_viewcar_roll.jpg (68x33) | rollover | 0x15 | 0xd8 | 0 |
| +3 | shopper_cars_back_roll.jpg (82x35) | rollover | 0x17 | 0xdc | 0 |

`Copy of shopper_cars_car_*.jpg` are unused.

| rid | REF rect | HIT | on screen |
|---|---|---|---|
| 0 | (273,4,371,26) | 0xff (no element) | Auto Deals tab |
| 1 | (449,4,561,25) | 0xfc | Parts Galore tab |
| 2 | (608,4,754,28) | 0xf8 | Upcoming Events tab |
| 3, 4, 5 | (64,207,206,283), (314,207,456,283), (570,207,712,283) | 0xf4, 0xf0, 0xec | car picture slots 0,1,2 |
| 6, 7, 8 | (26,294,243,322), (280,294,497,322), (529,294,746,322) | – | description strip slots 0,1,2 |
| 9, 10, 11 | (105,329,203,346), (359,329,457,346), (608,329,706,346) | – | price ("Only!") slots 0,1,2 |
| 12, 13, 14 | (64,357,206,433), (314,357,456,433), (570,357,712,433) | 0xe8, 0xe4, 0xe0 | car picture slots 3,4,5 |
| 15, 16, 17 | (26,444,243,472), (280,444,497,472), (529,444,746,472) | – | description slots 3,4,5 |
| 18, 19, 20 | (105,479,203,496), (359,479,457,496), (608,479,706,496) | – | price slots 3,4,5 |
| 21 | (349,530,416,562) | 0xd8 | VIEW CAR |
| 22 | (600,557,773,584) | – | Your Money |
| 23 | (8,563,89,597) | 0xdc | Back |

Slot tables (rdata): picture rid k_ShopperSlotPictureRids `0x479cfc = {3,4,5,12,13,14}`, description rid k_ShopperSlotDescRids `0x479d14 = {6,7,8,15,16,17}`,
price rid k_ShopperSlotPriceRids `0x479d2c = {9,10,11,18,19,20}`.

### drawStatics (0044d3f0) — draw order

1. idx 0 (active tab).
2. For slot i = 0..5 (car `c = player+0x260 + i*0x160`):
   picture element `24 + Car_GetModelIndex (0x4080f0)(c)` (model index of the car's ini name) at picture rid[i];
   if sold[i]: idx 1 (SOLD overlay, alpha) at picture rid[i]; if i == selected: idx 2 (selection overlay, alpha);
   description element `desc[i] + 7` (desc index 0..16 → `desc_01..17`) at description rid[i];
   `$%d` of Car_GetLotPrice (0x406c40)(c) (car price) at `REF[price rid[i]]` (no offset), font +0xb4.
3. `$%d` money at `REF[22] + (4,4)`, font +0xb4.
4. Naming mode: idx 3 blitted opaque at (212,194); the name buffer (+0x388, raw, no cursor) at (238,274) font +0xb4.
5. Popups (cpMenu::drawPopup (0x430f00)), default statics.

### Hover (0044d800)

Nothing while a popup is active. Naming mode: only when the mouse is in x∈[538,604], y∈[266,298] draw idx 4
(paper OK roll) opaque at (538,266); no other rollovers. Otherwise default hover.

### Click (0044d9f0)

Ignored while either popup or naming mode is active. Prints `value: 0x%x` debug. Keys 0xf4,0xf0,0xec,0xe8,0xe4,0xe0
map to slots 0..5 (checked before the generic click):

| case | effect |
|---|---|
| slot == selected, not sold | price > money → "no money" popup (+0x3a8 = 1); else "you sure" popup (+0x3a4 = 1) |
| slot == selected, sold | selected = -1 |
| other slot | selected = slot |

So a second click on the selected car buys it (the art says "Double click").

| rid | action |
|---|---|
| 1 Parts Galore | switch 0x13 |
| 2 Upcoming Events | `week % 48 == 20` → 0x15 else 0x14 |
| 0x15 VIEW CAR | if selected != -1 and not sold: level name `AUTOSALES_LVL` → `g_RaceGame (0x4bd0ac)+0x138`, cpGameStats::init (0x417a10)(setup), `g_RaceLocation (0x4a04f0) lo16 = 0`, race type `g_RaceType (0x4a04e8) = 4`, Car_BuildRaceCarRecord (0x408b20)(selected car) + cpGameStats::setPlayerCar (0x417b80)(setup), `g_RaceStartRequested (0x4a0354) = 1` (enter the 3D car lot; Esc there returns, post-race type 4 → 0x12) |
| 0x17 Back | switch 0x0c |

### Update (0044e150)

1. Popups (Menu_PollPopupAnswer (0x431190)): "no money" visible/closed → selected = -1. "you sure" still visible → nothing. Closed YES →
   naming mode: +0x3ac = 1, length 0, clear the 20-byte buffer. Closed NO → selected = -1.
2. Naming mode, one character per frame at most:
   - scan DIK 0..255 for the first key that is down (+0x04) and has an entry in the keyboard's DIK→char hash
     (`g_Keyboard (0x4bd0b0) +0x248/+0x24c/+0x254`, entries {u8 dik, u8 char}); `pressed(dik)` is called on it (result ignored);
     its char is accepted only if 'A'–'Z' or '0'–'9'; otherwise (or if none) Space (0x39) pressed gives ' '.
   - accepted char → `toupper` if LShift (0x2a) or RShift (0x36) is down, else `tolower`; appended if length < 20.
   - Backspace (0x0e) pressed and length > 0 → remove last char.
   - Confirm when: a click (`g_MenuLeftClicked` (0x4a0b60), consumed) in x∈[538,604], y∈[266,298] (the OK button of the name popup),
     or Esc (1) or Enter (0x1c) pressed. Empty name → `Default Car Name`. Then: Car_SetName (0x408250)(car, name);
     car+0x50 (double, best time) = 100.0; copy the car and Career_BuyLotCar (0x4609d0)(player, car, price) (if money >= price:
     money -= price, add to garage); sold[selected] = 1; selected = -1; naming off.
3. Not naming: Esc (1) pressed → switch 0x0c (Menu_SwitchToGarage (0x4321a0)).

No voice tip on this page.

---

## 0x13 Auto shopper: parts ("Sooper Parts")

Vtable vt_ShopperPartsMenu `0x479d6c`: dtor 0044e7f0, hover 0044eab0 (default unless a popup is active), drawStatics 0044e820,
click 0044ed90, update 0044f740, enter 0044f3e0, frame 0044eae0. Ctor 0044e750 (+0x384 selected = -1, not reset on enter).
Fields: +0x384 selected slot, +0x388 "no money" popup, +0x38c "you sure" popup. Back/Esc helper 0044f7f0.

Entry: tab from 0x12/0x14/0x15.

Art: backdrop `menu\shopper_parts\shopper_parts_background.jpg`; REF 36, HIT 20.

### Elements (enter 0044f3e0)

| idx | image | kind | rid | pick | blend |
|---|---|---|---|---|---|
| 0 | menu\shopper_parts\shopper_parts_autoparts_roll.jpg | static (active tab) | 1 | – | 0 |
| 1 | menu\generic\voicetip.jpg (55x55) | static | 3 | – | 0 |
| 2 | menu\generic\garage_select.tga (55x55) | static, rid rewritten | 2 | – | 1 |
| 3 | menu\shopper_parts\shopper_parts_popup_nomoney.JPG | popup OK, flag +0x388 | – | – | – |
| 4 | menu\shopper_parts\shopper_parts_popup_yousure.JPG | popup YesNo, flag +0x38c | – | – | – |
| 5..19 | one image per shopper part (paths from Parts_GetIconPaths (0x45da50)(parts object); list stops at an empty string); part `+0x70` = its element index (5+i) | static, rid rewritten | 0 | – | 0 |
| +0 | menu\generic\voicetip_roll.jpg | rollover | 3 | 0xb4 | 0 |
| +1 | menu\shopper_parts\shopper_parts_autodeals_roll.jpg | rollover | 0 | 0xff | 0 |
| +2 | menu\shopper_parts\shopper_parts_events_roll.jpg | rollover | 2 | 0xf8 | 0 |
| +3 | menu\shopper_parts\shopper_parts_back_roll.jpg | rollover | 0x23 | 0xb8 | 0 |

| rid | REF rect | HIT | on screen |
|---|---|---|---|
| 0 / 1 / 2 | tabs (as cars) | 0xff / 0xfc (no element) / 0xf8 | Auto Deals / Parts Galore / Upcoming Events |
| 3 | (100,85,154,139) | 0xb4 | voice tip button |
| 4+2i | icon box, 54x54 | – | part i picture (and selection frame) |
| 5+2i | text box beside it | HIT covers icon+text | part i name/price |
| 34 | (600,557,773,584) | – | Your Money |
| 35 | (8,563,89,597) | 0xb8 | Back |

Grid (i = 0..14, row-major, 3 columns Body / Chassis / Engine, 5 rows): column x0 of icon 16 / 285 / 553, text
76 / 345 / 613 (text x1 223 / 492 / 760); row y0 217, 277, 337, 397, 457 (height 55). HIT keys per slot:
0xf4,0xf0,0xec,0xe8,0xe4,0xe0,0xdc,0xd8,0xd4,0xd0,0xcc,0xc8,0xc4,0xc0,0xbc for i = 0..14 (each HIT rect spans
icon+text, e.g. slot 0 (16,217,223,271)).

### drawStatics (0044e820)

idx 0 (tab), idx 1 (voicetip); for i = 0..14 the part's element (part+0x70) at rid 4+2i; if selected >= 0 idx 2
(selection frame, alpha) at rid `4 + 2*selected`; default statics.

### frame (0044eae0)

For i = 0..14, font +0xb8 (Ui_DrawTextfSmall (0x4565e0), small): part name (C string at part+0x1c) at `REF[5+2i] + (4,0)`;
price line at `REF[5+2i] + (4,12)`: `Sold` if sold[i], else `$%d` of Part_GetUsedPrice (0x45e080)(part)
= `trunc(max(part.+0x44 (u32 list price) * 0.55, 5.0))`. Money `$%d` at `REF[34] + (4,4)` font +0xb4.
Then popups (cpMenu::drawPopup (0x430f00)).

### Click (0044ed90)

Ignored while a popup is up. Slot keys (above) first: slot == selected → sold ? selected = -1 :
(price > money ? "no money" popup : "you sure" popup); other slot → selected = slot. Otherwise by rid:

| rid | action |
|---|---|
| 0 Auto Deals | stop voice tip 0x1c, switch 0x12 |
| 2 Upcoming Events | `week % 52 == 20` → 0x15 else 0x14 (voice tip keeps playing) |
| 3 voice tip | play sound 0x1c (Shopper.ogg, restart) |
| 0x23 Back | 0044f7f0: stop 0x1c, switch 0x0c |

### Update (0044f740)

Popups: "no money" visible → selected = -1 (every frame; selection frame disappears). "you sure" visible → nothing;
closed YES → copy part, Career_BuyPart (0x460f40)(player, part, price) (money >= price: money -= price, part added to the
shelf), sold[selected] = 1; YES or NO → selected = -1. No popup: Esc (1) pressed → 0044f7f0.

### Sound

Voice tip 0x1c auto-plays once per profile (flag in profile +0x15c, save.md) on enter (`g_VoiceTipPlayed_Shopper` (0x4a0dd8) once-flag; not during preload).

---

## 0x14 Auto shopper: events ("Event News")

Vtable vt_ShopperEventsMenu `0x479d94`: dtor 0044f8b0, hover 00450210, drawStatics 0044f8e0, click 00450250, update 004509f0,
enter 00450630, frame 0044fc40. Ctor 0044f810. Shared back helper Shopper_EventsBack (0x451660).
Fields: +0x384 chosen bracket class (-1), +0x388 event index (-1 none), +0x38c "came from" (-1, 9 map, 0xf calendar),
+0x390 "no money" popup, +0x394 "are you sure" popup.

Entry: tabs from 0x12/0x13/0x15; Calendar Shopper button (Calendar_OnClick (0x434620) rid 0x32, `+0x38c = 0xf`) and calendar event
(Calendar_RegisterEvent (0x435330): `+0x388 = event`, `+0x38c = 0xf`); Map event (Map_OnClick (0x4416a0) / calendar Calendar_Update (0x434e50): `+0x388 = event`,
`+0x38c = 9`). Callers write these fields on the new current screen (`g_CurrentScreen` (0x4a0b40)) **after** the switch, overriding
what enter computed.

Art: backdrop `menu\shopper_events\shopper_events_background.jpg`; REF 18, HIT 10.

### Elements (enter 00450630)

| idx | image (menu\shopper_events\…) | kind | rid | pick | blend |
|---|---|---|---|---|---|
| 0 | shopper_events_events_roll.jpg | static (active tab) | 2 | – | 0 |
| 1 | shopper_events_check.jpg (26x26) | static, rid rewritten | 0 | – | 0 |
| 2 | shopper_events_stamp.tga (281x94) | static | 7 | – | 1 |
| 3 | shopper_events_noevent.JPG (786x324) | static | 4 | – | 0 |
| 4–16 | shopper_events_event_01 … _13.jpg (410x36) | static | 4 | – | 0 |
| 17 | shopper_events_this_weekend.JPG (258x34) | static | 3 | – | 0 |
| 18 | shopper_events_two_weeks.JPG | static | 3 | – | 0 |
| 19 | shopper_events_three_weeks.JPG | static | 3 | – | 0 |
| 20 | shopper_events_nomoney_popup.JPG | popup OK, flag +0x390 | – | – | – |
| 21 | shopper_events_areyousure_popup.JPG | popup YesNo, flag +0x394 | – | – | – |
| 22 | shopper_events_autodeals_roll.jpg | rollover | 0 | 0xff | 0 |
| 23 | shopper_events_autoparts_roll.jpg | rollover | 1 | 0xfc | 0 |
| 24 | shopper_events_register_roll.jpg (148x28) | rollover | 0x0f | 0xdc | 0 |
| 25 | shopper_events_back_roll.jpg | rollover | 0x11 | 0xe4 | 0 |

| rid | REF rect | HIT | on screen |
|---|---|---|---|
| 0 / 1 / 2 | tabs | 0xff / 0xfc / 0xf8 (no element) | |
| 3 | (453,277,710,310) | – | "this weekend / two weeks / three weeks" banner or `Week: %d` |
| 4 | (14,278,423,313) | – | event title banner; also no-event panel origin |
| 5 | (231,317,327,342) | – | Advance Registration fee |
| 6 | (540,317,636,342) | – | Race Day Registration fee |
| 7 / 9 / 11 / 13 | (206,384,302,409) / (206,415,…,440) / (206,446,…,471) / (206,477,…,502) | – | grand prize for 20-22 / 15-20 / 12-15 / sub-12 (rid 7 is also the stamp origin) |
| 8 / 10 / 12 / 14 | (367,384,392,409) / (367,415,392,440) / (367,446,392,471) / (367,477,392,502) | 0xf4 / 0xf0 / 0xec / 0xe8 | check boxes, class 0..3 |
| 15 | (181,556,328,583) | 0xdc | REGISTER! |
| 16 | (600,557,773,584) | 0xe0 (no element) | Your Money |
| 17 | (8,563,89,597) | 0xe4 | Back |

### Enter (00450630)

+0x38c = -1, +0x384 = -1, popups off. Unless preload: current week `w`; +0x388 = first event with `week >= w` and
not registered; if none: the last event (-1 if its week < w), and if that one is registered +0x384 = its class.
If the chosen event's title == 0 (Hot Rod tour) → switch 0x15.

### drawStatics (0044f8e0)

1. idx 0. If no event: idx 3 (noevent panel) at rid 4, default statics, done.
2. Registered → +0x384 = event class. If +0x384 >= 0: check (idx 1) at rid `{8,10,12,14}[class]`.
3. Title element `title + 3` at rid 4 (`event_01..13`).
4. Registered → stamp (idx 2, alpha) at rid 7.
5. `d = event.week - w`: if `event.week < w` → `Week: %d` (w) at `REF[3]` exactly (font +0xb4); else d = 0/1/2 →
   idx 17/18/19 at rid 3; d >= 3 → nothing.
6. Default statics.

### frame (0044fc40)

Only when an event exists; font +0xb4, all at `REF[rid] + (4,4)`, format `$%d`:
money at rid 16; if class 0..3 chosen: fee Career_GetBracketFeePrize (0x463d00)(class,0) at rid 5 and `2*fee` at rid 6;
always 1st prizes Career_GetBracketFeePrize (0x463d00)(0..3, 1) at rids 7, 9, 11, 13 (300, 600, 1500, 2550). Then popups.

### Hover (00450210)

Nothing while a popup is up; with no event the REGISTER rollover (0xdc) is suppressed; else default.

### Click (00450250)

Ignored while a popup is up. Check-box keys 0xf4/0xf0/0xec/0xe8 → class 0..3: if the event is not registered
+0x384 = class (if registered the click falls through to the generic path and does nothing). With no event (+0x388 == -1)
the original reads event[-1] here — guard it in a port. Otherwise by rid:

| rid | action |
|---|---|
| 0 | switch 0x12 |
| 1 | switch 0x13 |
| 0x0f REGISTER | if not registered and class chosen: fee = Career_GetBracketFeePrize (0x463d00)(class,0), doubled if `event.week == w` and day > 5 (Saturday); money < fee → "no money" popup, else "are you sure" popup |
| 0x11 Back | Shopper_EventsBack (0x451660) |

### Update (004509f0)

"are you sure" closed YES: play-if-idle sound 0x0c (RubberStamp.WAV), money -= Career_GetBracketFeePrize (0x463d00)(class,0) (the
undoubled fee even on race day), event.registered = 1, event.class = +0x384. No popup visible: Esc (1) → Shopper_EventsBack (0x451660).

### Back Shopper_EventsBack (0x451660) (events and HR)

`+0x38c == 0xf` → 0x0f calendar; `+0x38c == 9` (map): event[+0x388] registered → cpGameStats::startDrag (0x4184e0)(setup, class of the
player's current-week event) and switch 0x0e dragstrip, else 0x09 map; otherwise → 0x0c garage.
(HR never sets +0x388, so from the map it tests event[-1] — UNKNOWN effect.)

---

## 0x15 Auto shopper: Hot Rod American Drag Race Tour

Vtable vt_ShopperHrMenu `0x479dbc`: dtor 00450b50, hover 00451160, drawStatics 00450b80, click 00451190, update 004515a0,
enter 00451360, frame 00450e70. Ctor 00450ab0 (+0x384 = 4). Fields as events; +0x398 "paint job" popup.

Entry: events tab from 0x12/0x13 when the tour week test holds; Events enter when its chosen event is the tour;
Calendar/Map tour event (`+0x38c = 0xf / 9`).

Art: backdrop `menu\shopper_hr\shopper_hr_background.jpg`; REF 12, HIT 6.

### Elements (enter 00451360)

| idx | image | kind | rid | pick | blend |
|---|---|---|---|---|---|
| 0 | menu\shopper_hr\shopper_hr_events_roll.jpg | static (active tab) | 2 | – | 0 |
| 1 | menu\shopper_hr\shopper_hr_check.jpg | static | 7 | – | 0 |
| 2 | menu\shopper_hr\shopper_hr_stamp.tga | static | 4 | – | 1 |
| 3 / 4 / 5 | shopper_hr_this_weekend / two_weeks / three_weeks.JPG | static | 3 | – | 0 |
| 6 | menu\shopper_events\shopper_events_nomoney_popup.JPG | popup OK, flag +0x390 | – | – | – |
| 7 | menu\shopper_events\shopper_events_areyousure_popup.JPG | popup YesNo, flag +0x394 | – | – | – |
| 8 | menu\shopper_hr\shopper_hr_paintjob_popup.JPG | popup OK, flag +0x398 | – | – | – |
| 9 | shopper_hr_autodeals_roll.jpg | rollover | 0 | 0xff | 0 |
| 10 | shopper_hr_autoparts_roll.jpg | rollover | 1 | 0xfc | 0 |
| 11 | shopper_hr_register_roll.jpg | rollover | 0x0b | 0xec | 0 |
| 12 | shopper_hr_back_roll.jpg | rollover | 0x0a | 0xf0 | 0 |

| rid | REF rect | HIT | on screen |
|---|---|---|---|
| 0 / 1 / 2 | tabs | 0xff / 0xfc / 0xf8 (no element) | |
| 3 | (453,277,710,310) | – | weeks banner / `Week: %d` |
| 4 | (193,456,291,483) | – | Advance Registration fee (stamp origin) |
| 5 | (502,456,600,483) | – | Race Day Registration fee |
| 6 | (345,496,443,523) | – | prize money |
| 7 | (506,496,533,523) | 0xf4 (no element, no action) | check box (always checked) |
| 8 | (600,500,773,527) | – | Your Best Time |
| 9 | (600,557,773,584) | – | Your Money |
| 10 | (8,563,89,597) | 0xf0 | Back |
| 11 | (294,566,441,593) | 0xec | REGISTER! |

### Enter

+0x38c = -1, +0x384 = 4, popups off; unless preload: +0x388 = first event with `week >= w` and title == 0;
asserts `Could not find Hot Rod American Drag event!` if none.

### drawStatics (00450b80)

idx 0; check idx 1 at rid 7 (always); registered → stamp idx 2 at rid 4. Weeks: `w <= event.week < w+3` →
element `3 + (event.week - w)` at rid 3; `event.week < w` → `Week: %d` (w) at `REF[3]` exactly; else nothing.
Default statics.

### frame (00450e70)

If an event: font +0xb4 at `REF[rid] + (4,4)`: rid 9 `$%d` money; rid 4 `$%d` 500 (Career_GetBracketFeePrize (0x463d00)(4,0));
rid 5 `$%d` 1000; rid 8 `%4.2f` current car (Career_GetCurrentCar (0x463ad0)) +0x50 double (best time; 100.00 for a freshly bought car);
rid 6 `$%d` 5000 (Career_GetBracketFeePrize (0x463d00)(4,1)). Popups are drawn by hover 00451160 (before rollovers).

### Click (00451190)

Ignored while "no money"/"are you sure" is up. By rid: 0 → 0x12; 1 → 0x13; 10 Back → Shopper_EventsBack (0x451660);
11 REGISTER: if not registered: fee 500, doubled when `event.week == w` and day > 5; current car `+0x6c` (u16) < 2
→ paint-job popup (+0x398); else fee <= money → "are you sure"; else "no money". The "sub-10 second best time"
requirement printed on the page is **not** checked here.

### Update (004515a0)

"are you sure" closed YES: play-if-idle 0x0c (RubberStamp), money -= 500, registered = 1, class = 4.
No popup visible: Esc (1) → Shopper_EventsBack (0x451660).

---

## Unused shopper art

`menu\shopper\shopper_car_popup.JPG`, `shopper_nomoney_popup.JPG`, `shopper_part_popup.JPG`,
`shopper_register_popup.JPG` (384x168) are never referenced.

## UNKNOWN

- Whether `pressed(dik)` consumes the key so that a held letter is typed once (name entry ignores its result).
- Hover sound on HIT keys with no element (car/part slots, money boxes): depends on cpMenu::hover (0x42ffa0) ordering (see ui.md).
- Car price Car_GetLotPrice (0x406c40) and model index Car_GetModelIndex (0x4080f0) internals; weekly generation of cars/parts/events.
- Meaning of car `+0x6c` beyond "< 2 = no custom paint job".
