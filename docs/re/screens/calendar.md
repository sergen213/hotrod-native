# Calendar (id 0x0f)

| item | value |
|---|---|
| class vtable | vt_CalendarMenu 0x4799c8 |
| ctor | 00433290 (zeroes `+0x390`) |
| dtor (slot 0) | 00433330 |
| hover (slot 1) | 004341c0 (popup draw, day-cell rollovers, today mark) |
| drawStatics (slot 2) | 00433360 (voice tips, month picture, event icons) |
| click (slot 3) | 00434620 |
| update (slot 5) | 00434e50 (popup answers, Esc) |
| enter (slot 6) | 00434b20 |
| frame (slot 7) | 00433880 (text) |
| helpers | 00435000 to garage, 00435030 skip to race day, 00435330 register, 00435450 monthStartWeek, 00435480 REF[i] accessor |

Entry points: Garage rid 0x2e (0043d360, stops tip 0x14); Map drag strip rid 7 when not race day (004416a0);
Shopper events/HR back (Shopper_EventsBack (0x451660)) when the shopper's return target `+0x38c == 0x0f`.
Backdrop `menu\calendar\calendar_background.jpg`; `CALENDAR_REF.REF` 52 records, `CALENDAR_HIT.HIT` 15 records.

## Time model (Calendar_SplitHours (0x462000), profile clock `g_ProfileClockHours` (0x4a0d48) = profile +0x118)

- `week = clock / 36`; `r = clock % 36`; day-of-week `dow` and hour `h`:
  `r 0..7 -> dow 0, h=r`; `8..11 -> 1, h=r-8`; `12..15 -> 2`; `16..19 -> 3`; `20..23 -> 4`; `24..27 -> 5`;
  `28..35 -> 6, h=r-28` (each later day: `h = r - 4*dow - 4`).
- Year = 48 weeks = 12 months x 4 weeks. Month of year `m = (week >> 2) % 12`.
- Race day: `dow 6`; Career_IsRaceDay (0x463df0) "is race day" = event exists for `week` and `r ∈ {28,29}`.
- Event deadline / race start time of week W: `W*36 + 28`.
- Advance clock Career_AdvanceClock (0x4628c0)(delta): `clock += delta & 0xffff`; if the week changed: Career_WeeklyRefresh (0x462930) once, then
  Career_GenerateEvent (0x4623a0) once per week crossed (week roll-over game logic; not UI).

### Event record (schedule vector `g_Profile_EventSchedule (0x4a0e80)..e84` = profile +0x250, 0x1c bytes, sorted by week)

| off | type | meaning |
|---|---|---|
| +0x00 | u32 | week number |
| +0x04 | u16 | event id: name = Career_GetEventTitle (0x463b90)(id); career banner `career_event_%02d`; 0 = Hot Rod (HR) event |
| +0x0c | u32 | registered flag (0 = not registered) |
| +0x14 | u32 | class 0..4 (prize table and type text) |
| +0x18 | u16 | finishing place (0 = not raced) |

Lookup by week: Career_FindEventForWeek (0x4620f0)(profile, week) (week < 0 -> current week).

## Screen state

| off | meaning |
|---|---|
| +0x384 | current week (`clock/36`) |
| +0x388 | current dow |
| +0x38c | current hour-in-day |
| +0x390 | selected row 0..3 (week of the viewed month) |
| +0x394 | viewed month: 0 = current, 1 = next |
| +0x398 | "you sure" popup visible |
| +0x39c | "bad car" popup visible |

`monthStartWeek()` Calendar_MonthStartWeek (0x435450) = `(((+0x384 >> 2) % 12) + +0x394) * 4` (not wrapped: viewing next month
from month 12 gives 48, i.e. the first month of the next year). Absolute week of row `i`:
`W(i) = (+0x384 / 48) * 48 + monthStartWeek() + i`.

## Elements (enter 00434b20, element index in registration order)

| idx | rid | image | kind | pick key | blend |
|---|---|---|---|---|---|
| 0 | 0 (rewritten) | calendar\calendar_x.TGA (40x40) | static manual | – | 1 |
| 1 | 0 (rewritten) | calendar\calendar_e_active_event.JPG (40x40) | static manual | – | 0 |
| 2 | 0 (rewritten) | calendar\calendar_e_inactive_event.JPG | static manual | – | 0 |
| 3 | 0 (rewritten) | calendar\calendar_e_roll.JPG | static manual | – | 0 |
| 4 | 0 (rewritten) | calendar\calendar_hr_active.jpg | static manual | – | 0 |
| 5 | 0 (rewritten) | calendar\calendar_hr_inactive.jpg | static manual | – | 0 |
| 6 | 0 (rewritten) | calendar\calendar_hr_roll.jpg | static manual | – | 0 |
| 7..18 | 3 | calendar\calendar_car_01..12.jpg (299x174) | static manual | – | 0 |
| 19 | 0 | generic\voicetip.jpg | static manual | – | 0 |
| 20 | 38 | generic\voicetip.jpg | static manual | – | 0 |
| popup 0 | – | calendar\calendar_badcar_popup.jpg (400x110) | popup kind 0 (OK) at (212,194), flag +0x39c | | |
| popup 1 | – | calendar\calendar_yousure_popup.jpg (400x110) | popup kind 1 (Yes/No) at (212,194), flag +0x398 | | |
| | 25 | calendar\calendar_leftarrow_roll.JPG | rollover | 0xec000000 | 0 |
| | 27 | calendar\calendar_rightarrow_roll.JPG | rollover | 0xe8000000 | 0 |
| | 0 | generic\voicetip_roll.JPG | rollover | 0xff000000 | 0 |
| | 38 | generic\voicetip_roll.JPG | rollover | 0xdc000000 | 0 |
| | 47 | calendar\calendar_currentmonth_roll.JPG | rollover | 0xd8000000 | 0 |
| | 48 | calendar\calendar_nextmonth_roll.JPG | rollover | 0xd4000000 | 0 |
| | 37 | calendar\calendar_register_roll.jpg | rollover | 0xe4000000 | 0 |
| | 36 | calendar\calendar_skip_roll.jpg | rollover | 0xe0000000 | 0 |
| | 49 | calendar\calendar_garage_roll.jpg | rollover | 0xd0000000 | 0 |
| | 50 | calendar\calendar_shopper_roll.jpg | rollover | 0xcc000000 | 0 |
| | 51 | calendar\calendar_awards_roll.jpg | rollover | 0xc8000000 | 0 |

Day-cell hotspots (not elements; screen-local maps in hover/click): HIT 0xfc/0xf8/0xf4/0xf0 =
7th column cells rid 13/23/34/45 -> row 0/1/2/3.

## All REF rids

| rid | rect | use |
|---|---|---|
| 0 | (167,31,222,86) | voice tip 1 (Racing_Events) |
| 1 | (533,80,592,111) | "WEEK:" value |
| 2 | (660,80,725,110) | "DAY:" value |
| 3 | (46,89,344,262) | month car picture |
| 4 | (530,187,752,215) | Event Name |
| 5 | (530,219,752,247) | Event Type |
| 6 | (530,251,752,279) | Prize Money |
| 7..13 | y 279..318, x0 = 49,91,133,175,217,259,301 (40x40) | week row 0, Sun..Sat |
| 14 | (530,283,752,311) | Registration Fee |
| 15 | (12,287,35,310) | week number, row 0 |
| 16 | (530,315,752,343) | Hours to Race Day |
| 17..23 | y 321..360 | week row 1 |
| 24 | (12,329,35,352) | week number, row 1 |
| 25 | (494,347,528,375) | previous car arrow |
| 26 | (530,347,752,375) | Current Car name |
| 27 | (754,347,788,375) | next car arrow |
| 28..34 | y 363..402 | week row 2 |
| 35 | (12,371,35,394) | week number, row 2 |
| 36 | (623,395,692,432) | SKIP |
| 37 | (406,397,511,434) | REGISTER |
| 38 | (697,398,752,453) | voice tip 2 (Skip_to_Race_Day) |
| 39..45 | y 405..444 | week row 3 |
| 46 | (12,413,35,436) | week number, row 3 |
| 47 | (46,450,177,496) | CURRENT MONTH |
| 48 | (212,450,343,496) | NEXT MONTH |
| 49 | (404,494,496,524) | GARAGE |
| 50 | (524,494,617,524) | SHOPPER |
| 51 | (648,494,740,524) | AWARDS |

Day-cell rid table (row-major, used for the today mark): `{7..13, 17..23, 28..34, 39..45}`.

## Enter (00434b20)

1. cpMenu::enter (0x42e2f0); `+0x394 = +0x398 = +0x39c = 0`; register elements.
2. Calendar_SplitHours (0x462000)(clock) -> `+0x384/+0x388/+0x38c`.
3. Scans only the first 4 schedule records (`i*0x1c <= 0x6f`): if one has `week == +0x384`, `+0x390 = i`
   (record index, used later as a row number). Otherwise `+0x390` keeps its previous value (ctor 0).
4. Voice tip: if `g_MenuPreloading (0x4a0a9c) == 0` and once-flag `g_VoiceTipPlayed_Calendar (0x4a0dc8) == 0`: set it, play 0x1b (Racing_Events.ogg).

## drawStatics (00433360) — order

1. Element 19 (voice tip) at REF[0]; element 20 at REF[38].
2. Month picture: element `((+0x384 >> 2) + +0x394) % 12 + 7` = `calendar_car_{month+1:02}` at REF[3].
3. For rows `i = 0..3`: `rec = Career_FindEventForWeek (0x4620f0)(profile, W(i))`; if found, icon at the row's Saturday cell
   `{13,23,34,45}[i]` (element rid rewritten, then drawn):
   - HR week (`W(i) % 48 == 20`): registered -> element 4 hr_active, else element 5 hr_inactive.
   - otherwise: registered -> element 1 e_active (yellow), else element 2 e_inactive (grey).
4. If `+0x394 == 0`: element 0 (X) rid := `cellTable[+0x388 + (+0x384 % 48 - monthStartWeek()) * 7]`
   (today's cell). It is drawn in hover (below), not here.
5. Default statics.

## Hover (004341c0)

1. Draw active popup (cpMenu::drawPopup (0x430f00)); if a popup is active (Menu_IsPopupBlocking (0x431050)) return.
2. If the key is a day-cell key (row `i`): `_DAT_004a0ae8 = key` (write-only). If an event exists for `W(i)`:
   `_DAT_004a0aec = 1`; draw element 6 hr_roll (HR week, `W(i) % 48 == 20`) else element 3 e_roll at
   `{13,23,34,45}[i]`; then the X (if `+0x394 == 0`). If no event: X only, `_DAT_004a0aec = 0`.
   No MouseOver sound for day cells.
3. Else: `_DAT_004a0aec = 0`; draw X (if `+0x394 == 0`), then default hover (rollover drawn above the X).

## Text (frame 00433880)

Font +0xb4 (Ui_DrawTextf (0x456520)) unless noted; left-aligned at the given point.

| at | format | value | condition |
|---|---|---|---|
| REF[2] + (4,6) | `%d` | `+0x388 + 1` (day 1..7) | always |
| REF[1] + (4,6) | `%d` | `+0x384 + 1` (week, absolute, 1-based) | always |
| REF[15/24/35/46] + (4,4) | `%d` | `monthStartWeek() + 1/2/3/4` | always |
| (return here if `+0x398` you-sure popup visible) | | | |
| REF[26] + (4,4), font +0xbc (Ui_DrawTextfAlt (0x456580)) | `%s` | current car name Car_GetName (0x408270)(Career_GetCurrentCar (0x463ad0)(profile)) | car exists |
| REF[4] + (4,4) | `%s` | event name Career_GetEventTitle (0x463b90)(rec.eventId) | rec for `W(+0x390)` exists |
| REF[16] + (4,4) | `%d` | `max(0, rec.week*36 + 28 - clock)` (hours to race day) | rec exists |
| REF[6] + (4,4) | `%d` | Career_GetBracketFeePrize (0x463d00)(rec.class, 1) (1st-place prize) | rec registered |
| REF[14] + (4,4) | `%d` | Career_GetBracketFeePrize (0x463d00)(rec.class, 0) (registration fee) | rec registered |
| REF[5] + (4,4) | class 0..4: `20-22 sec.`, `15-20 sec.`, `12-15 sec.`, `sub 12 sec.`, `sub 10 sec.` | | rec registered |

(The `registered` test at 0x433da8 really skips prize/fee/type for unregistered events.)
Prize table: see career.md. While the bad-car popup is shown, the event texts are still drawn on top of it
(only the you-sure popup suppresses them).

## Click (00434620)

Ignored entirely while `+0x398 != 0`. Day-cell keys first: `+0x390 = row` (whether or not an event exists).
Otherwise cpMenu::click (0x4305a0), then by rid:

| rid | action |
|---|---|
| 0 | stop 0x1d, play 0x1b (Racing_Events.ogg) |
| 25 (`<`) | Career_PrevCar (0x463a60): previous car (`profile+0x114 -= 1`; below 0 wraps to last; cars vector `+0x228`, 0x160 bytes) |
| 27 (`>`) | Career_NextCar (0x4639f0): next car (wraps to 0) |
| 36 SKIP | stop 0x1d, 0x1b; if a current car exists and cpCarStats::isRaceable (0x406130)(car) (all required parts installed): `+0x398 = 1` (you-sure popup) else `+0x39c = 1` (bad-car popup) |
| 37 REGISTER | stop 0x1d, 0x1b; Calendar_RegisterEvent (0x435330) (below) |
| 38 | stop 0x1b, play 0x1d (Skip_to_Race_Day.ogg) |
| 47 CURRENT MONTH | `+0x394 = 0` |
| 48 NEXT MONTH | `+0x394 = 1` |
| 49 GARAGE | Calendar_GoGarage (0x435000): stop 0x1d, 0x1b -> Garage 0x0c |
| 50 SHOPPER | stop 0x1d, 0x1b; if `+0x384 % 52 == 20` -> Shopper HR 0x15 else -> Shopper events 0x14; shopper `+0x38c = 0x0f` (note: 52, not 48, at 0x434a28) |
| 51 AWARDS | stop 0x1d, 0x1b -> Career 0x1d |

### Register (Calendar_RegisterEvent (0x435330))

Find the record with `week == W(+0x390)`. If found, `registered == 0` and `clock <= week*36 + 28`:
event id 0 -> Shopper HR 0x15; else -> Shopper events 0x14 with shopper `+0x388 = record index`; shopper
`+0x38c = 0x0f` (return to calendar). Otherwise nothing. (Registration itself happens in the shopper.)

## Popups / update (00434e50)

Menu_PollPopupAnswer (0x431190) returns `(popupIndex+1, yes)`:
- bad-car popup (OK): dismissed, no effect.
- you-sure popup, answer YES (after `+0x398` cleared):
  1. Career_SkipToRaceDay (0x435030) skip:
     - Career_PruneEvents (0x462680): drops schedule records out of week order (prints "WARNING ... Improper Event order").
     - `W0 = (clock + 4) / 36`; target = first record week `>= W0`, else `W0 + 1`; `T = target*36 + 28`.
     - if `T < clock`: stop. If `T == clock`: retry with the first week `>= W0 + 1` (else previous target);
       stop if that `T < clock`.
     - Career_AdvanceClock (0x4628c0)(profile, `T - clock`); refresh `+0x384/+0x388/+0x38c`.
  2. `+0x394 = 0`. Find the record with `week == clock/36`:
     - not registered: event id 0 -> Shopper HR 0x15 (return `+0x38c = 9`); else Shopper events 0x14
       (`+0x388 = index`, `+0x38c = 9`). Then cpGameStats::init (0x417a10) (race setup reset) and track `g_RaceLocation (0x4a04f0) = 5`.
     - registered: if HR event and current car `+0x6c (u16) < 2`: stay. Else cpGameStats::init (0x417a10), track 5,
       cpGameStats::startDrag (0x4184e0)(race setup, record.class) -> Dragstrip 0x0e.
     - no record: stay.
- you-sure NO: popup closes.
- No popup answered: Esc (1) -> Calendar_GoGarage (0x435000) (Garage).

## Sounds / voice tips

0x1b Racing_Events.ogg (auto once per profile (flag in profile +0x15c, save.md) on enter, flag `g_VoiceTipPlayed_Calendar` (0x4a0dc8); rid 0 button),
0x1d Skip_to_Race_Day.ogg (rid 38 button). Navigation buttons and Skip/Register stop both.

## UNKNOWN

- `+0x390` initialisation on enter stores a schedule index (0..3) as a row number (as coded).
- Meaning of car `+0x6c` (HR eligibility threshold 2).
- Career_WeeklyRefresh (0x462930) / Career_GenerateEvent (0x4623a0) (weekly roll-over) are game logic, not documented here.
