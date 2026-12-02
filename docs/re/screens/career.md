# Career / Awards screen (id 0x1d)

| item | value |
|---|---|
| class vtable | vt_CareerMenu 0x479eb8 |
| ctor | 00459530 (paths; zeroes +0x384..+0x390, +0x394) |
| dtor (slot 0) | 004595f0 |
| hover (slot 1) | 00459650 |
| drawStatics (slot 2) | 00459680 (event list + covers thumbnail) |
| click (slot 3) | 00459e20 |
| update (slot 5) | 0045a020 |
| enter (slot 6) | 00459f40 |
| frame (slot 7) | 00459b20 (profile statistics text) |
| slots 4, 8, 9 | defaults (0042e190, 004282f0, 004282f0) |

Entry points: Calendar `AWARDS` button rid 0x33 (00434620 case 0x33, stops voice tips 0x1d/0x1b first);
Magazine `Back` rid 2 and Esc (00438440, 00438690).
Backdrop `menu\career\career_background.jpg`; `CAREER_REF.REF` 28 records, `CAREER_HIT.HIT` 4 records.

State: `+0x384` std::vector<EventRecord*> (begin `+0x388`, end `+0x38c`) of past events, filled on enter;
`+0x394` scroll offset (first visible row index).

Profile globals (profile object `g_Profile` (0x4a0c30); absolute address = g_Profile 0x4a0c30 + offset):

| global | profile off | meaning (as displayed) |
|---|---|---|
| g_ProfileName (0x4a0c38) | +0x008 | profile name (C string) |
| g_ProfileBestQuarterMile (0x4a0c6c) | +0x03c | best 1/4 mile time (float s) |
| g_ProfileCareerWins (0x4a0d38) / d3c | +0x108 / +0x10c | career wins / losses |
| g_ProfileClockHours (0x4a0d48) | +0x118 | career clock (36 units per week, see calendar.md §Time) |
| g_Profile_FirstPlaceFinishes (0x4a0d4c) / d50 / d54 | +0x11c / +0x120 / +0x124 | 1st / 2nd / 3rd place finishes |
| g_Profile_TotalWinnings (0x4a0d58) | +0x128 | total career winnings ($) |
| g_Profile_MagazineCoverCount (0x4a0d84) | +0x154 | number of magazine covers earned (0..10) |
| g_Profile_EventSchedule (0x4a0e80) / e84 | +0x250 / +0x254 | event schedule vector, 0x1c-byte records (calendar.md §Event record) |

## Elements (registration order, 00459f40)

| idx | rid | REF rect | image | kind | pick key | blend | on screen |
|---|---|---|---|---|---|---|---|
| 0 | 20 | (582,263,785,474) | career\career_covers.jpg (204x212) | static, optVar 0 (manual) | – | 0 | magazine covers thumbnail |
| 1..14 | 0 (rewritten per row) | – | career\career_event_00..13.jpg (248x25) | static, optVar 0 (manual) | – | 0 | event-name banner, index = event id |
| 15 | 1 | (681,96,710,163) | career\career_scroll_up_roll.JPG | rollover | 0xff000000 | 0 | list scroll up arrow |
| 16 | 14 | (681,167,710,229) | career\career_scroll_down_roll.JPG | rollover | 0xfc000000 | 0 | list scroll down arrow |
| 17 | 27 | (20,517,102,561) | career\career_back_roll.jpg | rollover | 0xf4000000 | 0 | Back |
| 18 | 20 | (582,263,785,474) | career\career_covers_roll.jpg (204x212) | rollover | 0xf8000000 | 0 | covers thumbnail highlight |

HIT: 0xff (681,96)-(710,163); 0xfc (681,167)-(710,229); 0xf8 (606,391)-(763,448) (only the lower part of
the covers image is clickable); 0xf4 (20,517)-(102,561).

## All REF rids

| rid | rect | use |
|---|---|---|
| 0 | (457,39,671,70) | profile name text at (x0+4, y0+4) |
| 1 | (681,96,710,163) | scroll up |
| 2,6,10,15 | x 20..267, rows y0 = 110/137/164/191, h 25 | row 0..3 "EVENT NAME": career_event image |
| 3,7,11,16 | x 271..448 | row 0..3 "EVENT TYPE" text |
| 4,8,12,17 | x 454..545 | row 0..3 "PLACE" text |
| 5,9,13,18 | x 552..671 | row 0..3 "WINNINGS" text |
| 14 | (681,167,710,229) | scroll down |
| 19 | (371,231,559,260) | TOTAL CAREER WINNINGS |
| 20 | (582,263,785,474) | covers thumbnail |
| 21 | (371,270,559,299) | FIRST PLACE FINISHES |
| 22 | (371,309,559,338) | SECOND PLACE FINISHES |
| 23 | (371,348,559,377) | THIRD PLACE FINISHES |
| 24 | (371,387,559,416) | TOTAL CAREER TIME |
| 25 | (371,425,559,454) | CAREER WINS/LOSSES |
| 26 | (371,464,559,493) | BEST 1/4 MILE TIME |
| 27 | (20,517,102,561) | Back |

## Enter (00459f40)

1. cpMenu::enter (0x42e2f0) (base reload). `+0x394 = 0`.
2. Career_CollectPastEvents (0x462170)(profile, &list): clears the list, then walks the schedule in order; stops at the first record
   with `record.week > currentWeek` (`currentWeek = clock / 36`, Calendar_SplitHours (0x462000)); appends every record with
   `registered (+0x0c) != 0 && place (+0x18, u16) != 0`. Result = all raced events so far, schedule order.
3. Registers the elements above. No voice tip.

## Event list (drawStatics 00459680)

1. If `covers (g_Profile_MagazineCoverCount (0x4a0d84)) != 0`: draw element 0 (covers) at REF[20] (opaque).
2. Visible rows: `i = +0x394 .. min(+0x394+4, count)-1`; row slot `r = i - +0x394`; base rid
   `B = {2,6,10,15}[r]`. For record `e = list[i]`:
   - Event banner: element `e.eventId (+0x04, u16) + 1` (= `career_event_%02d` with that id) gets
     `rid = B` and is drawn opaque at REF[B].
   - Type (font +0xb4, Ui_DrawTextf (0x456520)) at `(REF[B+1].x0, REF[B+1].y0)`, by `e.class (+0x14)`:
     0 `"20 - 22 sec"`, 1 `"15 - 20 sec"`, 2 `"12 - 15 sec"`, 3 `"sub 12 sec"`; class 4: nothing drawn.
   - Place at `(REF[B+2].x0, REF[B+2].y0)`, font +0xb4: place 1..6 -> `"1st" "2nd" "3rd" "4th" "5th" "6th"`
     (strings 0x48f1d8..0x48f1c4). Place > 6 indexes past the table (not guarded).
   - Winnings at `(REF[B+3].x0, REF[B+3].y0)`, font +0xb4: `"$%d"` of Career_GetBracketFeePrize (0x463d00)(class, place).
3. Default statics (cpMenu::drawStatics (0x4304a0); none bound here).

Career_GetBracketFeePrize (0x463d00) prize table (`[class][place]`, place index 0 = registration fee, places >= 4 -> 0; class clamped 0..4):

| class | fee (0) | 1st | 2nd | 3rd |
|---|---|---|---|---|
| 0 | 50 | 300 | 150 | 100 |
| 1 | 100 | 600 | 300 | 200 |
| 2 | 200 | 1500 | 750 | 500 |
| 3 | 300 | 2550 | 1275 | 850 |
| 4 | 500 | 5000 | 2275 | 1250 |

## Profile text (frame 00459b20, all font +0xb4 / Ui_DrawTextf (0x456520), left-aligned)

| at | format | source |
|---|---|---|
| REF[0] + (4,4) | `%s` (raw string passed as format) | g_ProfileName (0x4a0c38) profile name |
| REF[19] (x0,y0) | `$%d` | g_Profile_TotalWinnings (0x4a0d58) |
| REF[21] | `%d` | g_Profile_FirstPlaceFinishes (0x4a0d4c) |
| REF[22] | `%d` | g_Profile_SecondPlaceFinishes (0x4a0d50) |
| REF[23] | `%d` | g_Profile_ThirdPlaceFinishes (0x4a0d54) |
| REF[24] | `%d hours` | g_ProfileClockHours (0x4a0d48) (raw clock units) |
| REF[25] | `%d/%d` | g_ProfileCareerWins (0x4a0d38), g_ProfileCareerLosses (0x4a0d3c) |
| REF[26] | `%04.2f` if `best <= 99.0` (double at k_BestTimeMaxDisplay 0x4799c0) else `--.--` | g_ProfileBestQuarterMile (0x4a0c6c) (fcomp at 0x459d97) |

## Hover (00459650)

Default hover (cpMenu::hover (0x42ffa0)), except key 0xf8 (covers) is ignored while `g_Profile_MagazineCoverCount (0x4a0d84) == 0`.

## Click (00459e20) — after generic cpMenu::click (0x4305a0)

| rid | action |
|---|---|
| 1 (up) | if `+0x394 != 0`: `+0x394 -= 1` |
| 14 (down) | if `+0x394 + 4 < count`: `+0x394 += 1` |
| 20 (covers) | if `g_Profile_MagazineCoverCount (0x4a0d84) != 0`: switch to Magazine 0x1e |
| 27 (Back) | Menu_SwitchToGarage (0x4321a0) -> Garage 0x0c |

Sound: framework click sound 1 only.

## Keyboard (update 0045a020)

Esc (DIK 1, pressed edge) -> Garage 0x0c (Menu_SwitchToGarage (0x4321a0)). No other keys; no timers, no 3D.

## UNKNOWN

- Meaning of profile fields is inferred from the backdrop labels; their writers are outside this screen.
- Covers counter writer: Race_UpdateScene (0x41cca0) (race end; see magazine.md).
