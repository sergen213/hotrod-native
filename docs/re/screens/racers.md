# Racers — "Who's on the Street?" (id 0x0b)

| item | value |
|---|---|
| class vtable | vt_RacersMenu 0x479e84 |
| ctor | 00453b70 (zeroes `+0x384..+0x390`) |
| dtor (slot 0) | 00453c70 |
| hover (slot 1) | 00453fd0 |
| drawStatics (slot 2) | 00453cf0 (pictures, checkmarks, messages) + 00454030 (text) |
| click (slot 3) | 00454570 |
| update (slot 5) | 004550c0 |
| enter (slot 6) | 004548b0 |
| frame (slot 7) | 00454020 (no-op) |
| helpers | 00456000 challenge, 00455fe0 back, Profile_GetRacerWins (0x460110) timesBeaten(id) = profile+0x40[id] |

Entry points: Map location buttons (004416a0, rids 0/5/8/1/3, after setting track `g_RaceLocation` (0x4a04f0));
Stats screen exit Stats_OnExit (0x4530e0) (after a street race unless `g_RaceType (0x4a04e8) == 5` -> main, or stats
`+0x3a8 == 4` / `+0x3ac != 0` -> garage).
Backdrop `menu\racers\racers_background.jpg`; `RACERS_REF.REF` 21 records, `RACERS_HIT.HIT` 9 records.

## Data

Racer database `g_RacerDb` (0x4a1768) (loaded once by Racers_LoadDatabase (0x465940) from `cfg\racers\Racers.ini`, which lists
Racer01..50.ini; 10 per class E,D,C,B,A). Records 0x80 bytes at `g_RacerRecords` (0x4a1770), index = racer id:

| off | field (Racer*.ini key, [INFERENCE] by order/use) | use here |
|---|---|---|
| +0x04 | NAME (string data ptr) | name text |
| +0x10 | TIME (float) | "rumored time" |
| +0x18 | BET | wager |
| +0x1c | LOWBET | wager once beaten more than 9 times |
| +0x20 | RESPECT | reputation required / shown |
| +0x28 | PHOTO (string data ptr, e.g. `menu\racers\Racers_pic_a_01.jpg`) | 68x68 picture; `_roll.jpg` variant derived |

Racer id = `slotValue + track*10` (track 0..4 from the map; `slotValue` 0..9).

Screen state: `+0x384` selected slot 0..5; `+0x388` pink-slips popup visible; `+0x38c` "no" message shown;
`+0x390` "yes" message shown; `+0x394` (u16) message picture index 0..9 (not reset by ctor/enter;
UNKNOWN initial value); `+0x396` (u16) track; `+0x398[6]` (u16) slot values; `+0x3a4` slot offering a part
(-1 none); `+0x3b0..+0x497` copy of the offered part record (strings at +0x3b0, +0x3c0 (name), +0x3d0,
+0x438 (image), …).

Player values: cash `g_ProfileMoney` (0x4a0c64) (profile +0x34); reputation Profile_GetTotalRespect (0x463b60) = profile+0x38 + current car's
cpCarStats::getPartRespect (0x4062d0); best time Profile_GetBestET (0x460120)(profile).

## Enter (004548b0)

1. Base reload; clears the element and pick-key maps; `+0x384 = 0`; `+0x396 = track`; `+0x3a4 = -1`; `+0x388 = 0`.
2. Elements (indices in registration order):

| idx | rid | image | kind | pick key | blend |
|---|---|---|---|---|---|
| 0..4 | 0 | racers\racer_location_country / business / mainstreet / river / lakefront .jpg (250x32) | static manual (index = track) | – | 0 |
| 5..14 | 7 | racers\racers_yes_01..10.jpg (400x110) | static manual | – | 0 |
| 15..24 | 7 | racers\racers_no_01..10.jpg (400x110) | static manual | – | 0 |
| 25 | – | racers\racers_slips_popup.jpg (400x110) | popup kind 1 (Yes/No) at (212,194), flag +0x388 | | |
| 26 | 7 | racers\racers_part_popup.jpg (400x110) | static manual | – | 1 |
| 27 | 0 (rewritten) | racers\Checkmark.tga (68x68) | static manual | – | 1 |
| 28 | 6 | generic\voicetip.jpg | static manual | – | 0 |
| 29..34 | 8..13 | PHOTO of slot 0..5 | static manual | – | 0 |
| 35..40 | 8..13 | PHOTO with `.jpg` replaced by `_roll.jpg` (asserts len > 4) | static manual | – | 0 |
| 41 | 16 | offered part image (string at +0x438) | static manual | – | 0 |
| 42 | 6 | generic\voicetip_roll.jpg | rollover | 0xe0000000 | 0 |
| 43 | 20 | racers\racers_back_roll.jpg | rollover | 0xe8000000 | 0 |
| 44 | 19 | racers\racers_race_roll.jpg | rollover | 0xe4000000 | 0 |

   Elements 29..41 and the racer pick are only created when `g_MenuPreloading (0x4a0a9c) == 0` (not during menu start-up).
3. Racer pick: list `0..9`; 6 times: `j = rand() % remaining`, `slot[k] = list[j]`, erase. Then
   `+0x3a4 = rand() % 6`; `bet = BET(id) (LOWBET if timesBeaten(id) > 9)`; offered part =
   Parts_PickJunkPart (0x45cfb0)(parts DB `g_PartsDb` (0x4a0c18), bet*2) (random part, selection rules inside; game logic) copied to
   `+0x3b0..`.
4. Voice tip: once-flag `g_VoiceTipPlayed_Racers` (0x4a0db8): play 0x17 (Opponent_Screen.ogg) when `g_MenuPreloading (0x4a0a9c) == 0`.

## All REF rids

| rid | rect | use |
|---|---|---|
| 0 | (333,31,582,62) | LOCATION banner (element = track) |
| 1 | (491,75,780,94) | DATE text |
| 2 | (491,97,780,116) | SELECTED CAR — nothing is drawn here (no text call references REF[2]) |
| 3 | (491,119,780,138) | CURRENT CASH |
| 4 | (491,142,780,161) | BEST TIME |
| 5 | (491,165,780,184) | REPUTATION |
| 6 | (40,206,94,260) | voice tip |
| 7 | (197,236,224,257) | top-left of the 400x110 yes/no/part message |
| 8..13 | 68x68 at (299,276) (544,278) (71,283) (679,299) (417,301) (192,305) | racer slot 0..5 |
| 14 | (301,434,590,453) | NAME |
| 15 | (301,456,539,475) | RUMORED TIME |
| 16 | (543,472,597,526) | offered part picture (55x55) |
| 17 | (301,478,539,497) | REPUTATION (racer) |
| 18 | (301,500,539,519) | BET |
| 19 | (663,515,765,559) | Race! |
| 20 | (20,517,102,561) | Back |

HIT: 0xe0 rid 6; slot pictures 0xf8 (slot0/rid8), 0xf0 (slot1/rid9), 0xff (slot2/rid10), 0xec (slot3/rid11),
0xf4 (slot4/rid12), 0xfc (slot5/rid13) — not elements, handled by a local map in click; 0xe4 Race, 0xe8 Back.

## drawStatics (00453cf0) — order

1. Voice tip (28) at REF[6]; location banner (element `track`) at REF[0].
2. For slot `i = 0..5`: if `i == +0x384`: roll picture (35+i), and if also `i == +0x3a4` the part image (41) at
   REF[16]; else normal picture (29+i). Then if `timesBeaten(id_i) > 0`: Checkmark (27) alpha-blended at
   REF[8+i] (rid looked up from table k_RacersRidTable 0x48ed58 = {8..13}).
3. Text (00454030, below).
4. Message at REF[7] (197,236): if `+0x38c`: `racers_no_{+0x394+1}` (15 + idx); else if `+0x390`:
   selected == part racer -> part popup (26, blended) else `racers_yes_{+0x394+1}` (5 + idx).
5. Default statics.

## Text (00454030), left-aligned

| at | font | format | value |
|---|---|---|---|
| REF[1] (x0,y0) | +0xb4 | `Week %d Day %d Hour %d` | week+1, dow+1, hour+1 (Calendar_SplitHours (0x462000)(clock)) |
| REF[4] + (4,0) | +0xbc | `%4.2f` if `best <= 99.0` else `--.--` | Profile_GetBestET (0x460120)(profile) |
| REF[5] + (4,0) | +0xbc | `%d` | Profile_GetTotalRespect (0x463b60)(profile) |
| REF[3] + (4,0) | +0xbc | `$%d` | g_ProfileMoney (0x4a0c64) |
| REF[14] + (4,0) | +0xb8 | `%s` | racer NAME (selected slot) |
| REF[15] + (4,0) | +0xb8 | `%4.2f` | racer TIME |
| REF[17] + (4,0) | +0xb8 | `%d` | racer RESPECT |
| REF[18] + (4,0) | +0xb8 | `$%d`, then if selected == part racer `"%s - Part(%s)"` (previous text, part name +0x3c4) | bet (BET / LOWBET) |

(Args from the disassembly 0x45405a..0x454330; the decompiler drops several.)

## Hover (00453fd0)

Draws the active popup (cpMenu::drawPopup (0x430f00)); default hover only when no popup and neither message (`+0x38c`,
`+0x390`) is shown.

## Click (00454570)

Prints `value: 0x%x` to the log. Ignored while `+0x38c`, `+0x388` or `+0x390` is set.
Slot picture keys (map above): if `slot == +0x384` -> challenge (RacersScreen_Challenge (0x456000)), else `+0x384 = slot`
(i.e. click selects, a second click on the selected racer challenges). Else after cpMenu::click (0x4305a0):

| rid | action |
|---|---|
| 6 | play 0x17 (Opponent_Screen.ogg) |
| 19 Race! | challenge (RacersScreen_Challenge (0x456000)) |
| 20 Back | RacersScreen_BackToMap (0x455fe0): stop 0x17 -> Map 0x09 |

### Challenge (RacersScreen_Challenge (0x456000))

stop 0x17; `+0x394 = (+0x394 + 1) % 10`; `bet` as above;
- `cash < bet` -> `+0x388 = 1` (pink-slips popup);
- else if `reputation + 8 < RESPECT` -> `+0x38c = 1` ("no" message);
- else `+0x390 = 1` ("yes" message, or part popup for the part racer).

## Update (004550c0)

- Pink-slips popup answered YES: start race with `g_PinkSlipRace (0x4a07d8) = 1` (pink-slip race, no cash taken). NO: closes.
- "Yes" message shown: Esc (1) -> `+0x390 = 0` (cancel). Otherwise if any DIK 0..255 is down (vfunc +4) or a
  left click happened (`g_MenuLeftClicked` (0x4a0b60), menu-system +0x50): clear both, start race with `g_PinkSlipRace (0x4a07d8) = 0` and
  `cash -= bet`.
- "No" message shown: Esc -> clear. Else any key down -> consume it (pressed) and clear; a left click also clears.
- Idle: Esc -> back (RacersScreen_BackToMap (0x455fe0), -> Map). Up (0xc8) -> `+0x384 -= 1` if > 0; Down (0xd0) -> `+0x384 += 1`
  if < 5; Enter (0x1c) -> challenge.

Start race (both paths): if selected == part racer: RacersScreen_SetupPartBet (0x455c10)(race setup `g_GameStats` (0x4a04e0), part copy)
(part is also at stake) else `g_PartBetActive (0x4a04f4) = 0`; `g_RaceType (0x4a04e8) = 2` (street race); high u16 of
`g_RaceLocation` (0x4a04f0) = racer id; opponent built from the racer record (Racers_BuildCarRecord (0x4660f0), cpGameStats::setOpponentRecord (0x417d90)); player car
(Car_BuildRaceCarRecord (0x408b20) + cpGameStats::setPlayerCar (0x417b80)); race title cpGameStats::getTrackLevelName (0x4183a0) -> `g_RaceGame (0x4bd0ac) + 0x138`; stop 0x1d, 0x1b;
-> Last-minute tweaks 0x0d.

## Sounds

0x17 Opponent_Screen.ogg: auto once (flag `g_VoiceTipPlayed_Racers` (0x4a0db8)), voice tip button; stopped by challenge and Back.

## UNKNOWN

- `racers_slips.tga` (425x100) is never referenced.
- Initial value of `+0x394` (first message shown is `_02` if it starts at 0).
- Racer record field names are inferred from Racer*.ini order; the parser Racers_LoadDatabase (0x465940) was not traced field by field.
- Part selection rules (Parts_PickJunkPart (0x45cfb0)) and how the part bet is settled (RacersScreen_SetupPartBet (0x455c10)) belong to game RE.
