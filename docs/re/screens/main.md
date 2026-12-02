# Main menu (screen 0x00)

Framework: `docs/re/ui.md`. All coordinates are 800x600 virtual-canvas pixels.

## 1. Header

| item | value |
|---|---|
| screen id | 0x00 |
| vtable | vt_MainMenu 0x479b60 |
| ctor | 00440390 (backdrop `menu\main\main_background.jpg`, `main_hit.tga`, `main_ref.tga`; clears +0x384/+0x388) |
| slot 0 dtor | 00440430 |
| slot 1 hover | 004406b0 — draws active popup (cpMenu::drawPopup (0x430f00)); default hover cpMenu::hover (0x42ffa0) only if no popup is active (Menu_IsPopupBlocking (0x431050)==0) **and** +0x388 (multiplayer pending) == 0 |
| slot 2 drawStatics | 00440460 |
| slot 3 click | 004406f0 |
| slot 4 | 0042e190 (no-op) |
| slot 5 update | 00440880 |
| slot 6 enter | 00440940 |
| slot 7 frame | 00440560 |
| helpers | 00440910 (Play Game), 00440a60 (Quick Race) |

Entry points (who switches to 0x00):

| from | function | trigger |
|---|---|---|
| start-up | 00457da0 (menu system ctor) | initial current screen; first visible after the title video (startup.md) |
| splash 0x20 | 004524d0 / 00452370 | key/click or 10 s |
| options 0x01 | 00446050 rid 4, 0043f6a0 Esc | Back |
| hiscores 0x1f | 0043f640 rid 0x14, 0043f6a0 Esc | Back |
| profile 0x0a | 0044c220 | Back when game mode != 3 |
| others (not my screens) | 004103d0, 00412dc0, 00443f50, 004451a0, 004530e0 | see their docs |

Member state: +0x384 (`900`) = "no profile" popup visible flag; +0x388 = multiplayer-start pending flag;
+0x390 (double) = multiplayer-start countdown.

## 2. Art

Backdrop `menu\main\main_background.jpg` (800x600). `MAIN_REF.REF` 7 records, `MAIN_HIT.HIT` 7 records
(HIT rects identical to REF rects).

## 3. Elements (registration order = element index, enter 00440940)

| idx | rid | REF rect | image | kind | pick key | opt | blend | on screen |
|---|---|---|---|---|---|---|---|---|
| 0 | 0 | — | menu\main\main_multi_popup.jpg (400x110) | static, optVar 0 (manual) | — | — | 0 | "Multiplayer initializing. Please wait." drawn at (212,194) while +0x388 |
| 1 | 6 | (97,489,151,543) | menu\generic\voicetip.jpg (55x55) | static, optVar 0 (manual) | — | — | 0 | voice-tip button, idle state, always drawn |
| 2 | — | — | menu\main\main_noprofile_popup.jpg | popup kind 0 (OK) at (0xd4,0xc2)=(212,194), flag +0x384 | — | — | — | "HEY! YOU DON'T HAVE ANY WHEELS!!…" |
| 3 | 0 | (108,231,287,271) | menu\main\main_playgame_roll.jpg | rollover | 0xff000000 | 0 | 0 | PLAY GAME |
| 4 | 1 | (108,273,293,311) | menu\main\main_quickrace_roll.jpg | rollover | 0xfc000000 | 0 | 0 | QUICK RACE |
| 5 | 2 | (108,313,244,351) | menu\main\main_options_roll.jpg | rollover | 0xf8000000 | 0 | 0 | OPTIONS |
| 6 | 3 | (108,353,321,391) | menu\main\main_highscores_roll.jpg | rollover | 0xf4000000 | 0 | 0 | HIGH SCORES |
| 7 | 4 | (108,393,294,431) | menu\main\main_multiplayer_roll.jpg | rollover | 0xf0000000 | 0 | 0 | MULTIPLAYER |
| 8 | 5 | (108,433,178,471) | menu\main\main_exit_roll.jpg | rollover | 0xec000000 | 0 | 0 | EXIT |
| 9 | 6 | (97,489,151,543) | menu\generic\voicetip_roll.jpg | rollover | 0xe8000000 | 0 | 0 | voice-tip button, hover state |

`menu\main\main_voicetip_roll.JPG` (32x32) exists in the archive but is not referenced.

## 4. Buttons / actions (click 004406f0)

Click is ignored while +0x388 (multiplayer pending) or +0x384 (no-profile popup) is set. No element has an
optVar, so cpMenu::click (0x4305a0) never consumes a click here.

| rid | behaviour | target |
|---|---|---|
| 0 | `g_RaceType (0x4a04e8) = 0` (game mode = career), then MainMenu_PlayGame (0x440910): stop voice tip 0x13, option 0x11 value (`g_OptionValue11` (0x4a0260)) = 0, switch | 0x0a profile |
| 1 | MainMenu_QuickRace (0x440a60) Quick Race (below) | race (no menu switch) |
| 2 | stop 0x13 | 0x01 options |
| 3 | stop 0x13 | 0x1f hiscores |
| 4 | if profile count `g_ProfileCount (0x4a1748) == 0` **or** current profile has no current car (Career_GetCurrentCar (0x463ad0)(g_Profile 0x4a0c30) == 0): show no-profile popup (+0x384 = 1). Else countdown +0x390 = 0.3 (double 0x3fd3333333333333) and +0x388 = 1 | after countdown: 0x16 (see §8) |
| 5 | PostMessageA(hwnd, WM_CLOSE) — quits immediately, no confirmation | exit |
| 6 | play voice tip 0x13 (Welcome_Screen.ogg, restarts if playing) | — |

Career_GetCurrentCar (0x463ad0): profile `+0x228..+0x22c` car vector (0x160-byte cars), index `+0x114`; returns 0 when the list is
empty or the index is negative (index clamped to 0 when out of range).

### Quick Race MainMenu_QuickRace (0x440a60)

1. `a = rand()`, `b = rand()`; difficulty `d = (b % 5) + 12.5` (double k_QuickRaceBaseDifficulty 0x479b88 = 12.5).
2. cpGameStats::init (0x417a10)(g_GameStats 0x4a04e0) (reset race setup); track/location index `g_RaceLocation (0x4a04f0) (u16) = a % 6`;
   game mode `g_RaceType (0x4a04e8) = 5` (quick race).
3. Level name `g_RaceGame (0x4bd0ac)+0x138` = cpGameStats::getTrackLevelName (0x4183a0)(&g_GameStats (0x4a04e0)).
4. Two racer entries built with name `""` (s_Empty (0x490698)), value 22.0f (0x41b00000), three 0.5f fields, tag
   `"NONE"` (s_None (0x488530)), Race_SetCarRecordTimeAndMods (0x418fb0)(entry, (float)d); added via cpGameStats::setPlayerCar (0x417b80) and cpGameStats::setOpponentRecord (0x417d90).
   (Racer struct semantics: race/AI docs.)
5. Stop voice tip 0x13; `g_RaceStartRequested (0x4a0354) = 1` (request race start; the main loop leaves the menu — see loading.md).

The quick-race result screen is 0x06 (quickstats, other doc).

## 5. Text fields

None. All labels are in the backdrop / rollover art.

## 6. Dynamic / manual images (drawStatics 00440460)

Order each frame:
1. Element 1 (voicetip.jpg) at REF[6] = (97,489) via cpMenu::drawElement (0x430050).
2. If +0x388: element 0's image (main_multi_popup.jpg) opaque-blitted (surface vfunc 0x7c) at (212,194).
3. Default statics cpMenu::drawStatics (0x4304a0) (none have optVar, so nothing).

Hover (slot 1) then draws the active popup and, unless blocked, the hovered rollover.

## 7. Popups

| popup | image | kind | x,y | trigger | answer |
|---|---|---|---|---|---|
| index 1 | main_noprofile_popup.jpg | 0 (OK) | 212,194 | rid 4 without profile/car | any key / click / Esc dismisses; no action |

The "multiplayer initializing" image is not a framework popup; it is drawn manually (§6) and blocks clicks/hover.

## 8. Keyboard (update 00440880), timers

Skipped entirely while +0x388. First Menu_PollPopupAnswer (0x431190) (popup input); if it reported popup index 1 answered this
frame nothing else happens. Otherwise:

| key (DIK) | action |
|---|---|
| Esc (0x01) | PostMessageA WM_CLOSE (quit) |
| Enter (0x1c) (only checked when Esc not pressed) | MainMenu_PlayGame (0x440910) (Play Game path **without** setting `g_RaceType (0x4a04e8) = 0`) → profile 0x0a |
| Q (0x10) and dev flag `g_DevFlag (0x4bd0c0) != 0` | Quick Race MainMenu_QuickRace (0x440a60) |

Frame (slot 7, 00440560):
- Auto voice tip: if `g_MenuPreloading (0x4a0a9c) == 0` (not inside menu-system initialisation) and the title-video counter
  g_MenuTitleCounter `0x4a0bd4` (= menuSys+0xc4, startup.md) > 3 and once-flag `g_Profile_VoiceTipPlayed (0x4a0d8c) == 0`: set flag, play 0x13.
  Plays once per process.
- Multiplayer countdown: while +0x388, `+0x390 -= frameDt` (`g_MenuFrameDt` (0x4a0bf0)); when `<= 0.0`: `g_RaceType (0x4a04e8) = 3`,
  `g_NetConnectionType (0x4a07f0) = 1`, cpGameStats::clearRacerReady (0x417b10)(&g_GameStats (0x4a04e0),0) and (…,1), create network object `g_NetFramework` (0x49a950)
  (cpDPFrame::cpDPFrame (0x40dc40), 0x280 bytes) and init cpDPFrame::init (0x40f680). If init failed (`obj[0x9a] != 0`) the object is deleted and
  the function returns **without clearing +0x388**, so the attempt repeats next frame (code-derived; the
  "initializing" image stays up). On success: stop 0x13, switch to 0x16 (multiplayer host setup).

## 9. Sounds

| id | when |
|---|---|
| 0x13 Welcome_Screen.ogg | rid 6 click (restart); auto once (§8) |
| stop 0x13 | rid 0/1/2/3, Enter, quick race, multiplayer start |
| 1 / 3 | framework click / hover |

## 10. UNKNOWN

- Meaning of option 0x11 (reset to 0 by Play Game; read by the race loader Race_LoadRace (0x46d380) before
  0x426d50/0x426d70).
- Exact semantics of the two quick-race racer entries (player vs opponent) and the 22.0 / difficulty values.
- Whether `g_DevFlag` (0x4bd0c0) (dev/command-window flag) can be set in the retail build.
