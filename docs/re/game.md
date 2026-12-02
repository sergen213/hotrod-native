# Career: calendar, events, respect, street racing, Hot Rod Tour, quick race

All addresses are VAs in HotRod.exe. "Profile" is the global player object at g_Profile 0x4a0c30. The
file part of the profile starts at object+8; the full on-disk layout is in `docs/re/save.md`.
Money and price rules are in `docs/re/economy.md`. Race physics, qualifying and stages are in
`docs/re/race.md`. Machine-checkable constants are in `tests/data/re/game.json`.

## Startup order (main `Game_Main` (0x46de10))

1. Read `cfg/gameoptions.ini` from DISK, before the archive is open (see data.md).
2. Open the zip `resource.rod`, then `addPath` cfg, sounds, ogg, images, pkg, cmx, levels.
3. `srand(time(NULL))`.
4. Load the parts DB (`cpParts::load` (0x45c0f0) → global g_PartsDb 0x4a0c18). Slots come from `Parts_LoadSlots` (0x45a3a0)
   (global g_SlotTable 0x4a0bf8).
5. Init game stats (`cpGameStats::init` (0x417a10), object g_GameStats 0x4a04e0).
6. Read the ProfileMaster (`Profile_LoadMaster` (0x45fd80)) and load the last profile (`Profile_Load` (0x45e970)).
7. Load the racers (`Racers_LoadDatabase` (0x465940) → g_RacerDb 0x4a1768). Load the car inis (`Data_LoadCarInis` (0x405990), disk
   `cfg\cars\*.ini`). Read `SETTINGS.CFG` (`cpGameOptions::load` (0x416570)).

## New career

Created by `ProfileMenu_CommitName` (0x44c400) (profile menu):

- Money $5,000. Respect 0. No cars.
- The calendar starts at hour 0 (week 0, day 0).
- Creation (`Profile_Create` (0x45e530), save.md) runs the weekly refresh `Career_WeeklyRefresh` (0x462930) once (6 lot
  cars + 15 used parts) and the event generator `Career_GenerateEvent` (0x4623a0) **once** (one event), then
  sets `penaltyTier (+0x110) = 1`. Further events are added one per elapsed week.

Cheat names are entered as the profile name: "MOISDNE", "SheBeast", "Reptomicus",
"Invader", "Brain". See economy.md and roster.md.

## Calendar and time

Time is one counter: hours at `profile+0x118` (`g_ProfileClockHours` (0x4a0d48)). `Calendar_SplitHours (0x462000)(h)` splits it:

- `week = h / 36`, `r = h % 36`.
- Day/hour by `r`:

| r | day | hour-of-day |
|---|---|---|
| 0–7 | 0 | r |
| 8–11 | 1 | r−8 |
| 12–15 | 2 | r−12 |
| 16–19 | 3 | r−16 |
| 20–23 | 4 | r−20 |
| 24–27 | 5 | r−24 |
| 28–35 | 6 | r−28 |

Day 0 and day 6 have 8 hours, the weekend in the manual ("16 hours on weekends"). Days 1–5
have 4 hours. Day 6 is the Saturday race day: drag events happen on day 6 (see below), so
day 0 is Sunday. The display format is "Week %d Day %d Hour %d" (s_FmtWeekDayHour 0x48bbe0). A month view
groups weeks; its exact month length is UNKNOWN (ui.md).

`Career_AdvanceClock (0x4628c0)(dh)` advances time:

1. `dh &= 0xFFFF`. `old = h`. `h += dh`.
2. If `old/36 != h/36`: call the weekly refresh `Career_WeeklyRefresh` (0x462930) **once**.
3. Then call `Career_GenerateEvent` (0x4623a0) (event scheduler) once per week crossed.

The weekly refresh regenerates Rocco's lot and Parts Galore; the algorithm is in economy.md.

Everything that spends time is listed in economy.md (Time costs). In short:

| Action | Hours |
|---|---|
| Street race | 2 |
| Drag event | 8 |
| Part install | PART_INSTALL |
| Paint | 8 / 48 / 96 (+24 decal) |

Calendar "skip" (`Career_SkipToRaceDay` (0x435030)):

1. Run `Career_PruneEvents` (0x462680) to drop events whose week does not increase.
2. Compute `w = week(h + 4) + 1`.
3. Find the first scheduled event with `event.week >= w`.
4. If `h <= event.week*36 + 28`, advance time to exactly that Saturday hour 28.

The exact compare is UNVERIFIED. The function is long, and the jump to Career_SkipToRaceDay+0x270 0x4352a0 was checked
for the target `week*36+28` only.

## Event schedule

Event records are 0x1c bytes in the vector at `profile+0x250..0x254` (cap +0x258), sorted by
week:

| Off | Type | Meaning |
|---|---|---|
| +0x00 | u32 | week |
| +0x04 | u16 | title index (`Career_GetEventTitle` (0x463b90); 0 = Hot Rod tour) |
| +0x08 | u32 | 100 at creation (UNKNOWN meaning) |
| +0x0c | u32 | registered flag (1 after paying the fee) |
| +0x10 | u32 | 0 (save.md; not written by the generator's visible code) |
| +0x14 | u32 | bracket 0..4 chosen at registration |
| +0x18 | u16 | finishing place (1..3 …), 0 = not raced |

### Generator `Career_GenerateEvent` (0x4623a0) (once per week crossed)

1. Run `Career_PruneEvents` (0x462680) to sort-check: remove any event whose week is not greater than the
   previous one ("WARNING …): Improper Event order!").
2. `last` = the week of the last event in the list, or the current week if the list is empty.
3. If `last <= curWeek + 10`, append one event:
   - `u = last % 48`. If `12 < u < 20`: **Hot Rod tour** with `week = last - u + 20`,
     `title = 0`. This is week 20 of every 48-week "year".
   - Otherwise: `week = last + rand()%3 + 1` (1..3 weeks later),
     `title = rand()%13 + 1` (one of the 13 normal titles). Two rand calls, week first.
   - Other fields: `+0x08 = 100`, `+0x0c = 0`, `+0x14 = 0`.

So the list keeps events about every other week (1–3 weeks apart, mean 2), up to roughly 10
weeks ahead. The tour falls on week ≡ 20 (mod 48) each year. Note the asymmetric window:
only when `last % 48` is 13..19 is the next event the tour. If `last % 48` is 20 or more, the
year's tour slot is skipped, and the next tour comes the following year.

Event titles (`Career_GetEventTitle (0x463b90)(idx)`, idx > 13 → 0, strings 0x48f800..0x48f90c):

| idx | Title |
|---|---|
| 0 | Hot Rod American Drag Race Tour |
| 1 | Mighty Motor Mayhem |
| 2 | War of the Fuel Beasts |
| 3 | American Muscle Off |
| 4 | Top Dog Dash |
| 5 | Tournament of Torque |
| 6 | Clash of the Titans |
| 7 | Speed Scramble |
| 8 | Super Drag Saturday |
| 9 | Power Blast Raceday |
| 10 | Speedin' Showcase |
| 11 | HorsePower Heaven |
| 12 | Quarter Mile Showdown |
| 13 | Street Rod Spectacular |

### Shopper → events tab (`Shopper_OnClickCarLot` (0x44d9f0)/`Shopper_EventsTab_Dtor` (0x44f8d0))

If `curWeek % 48 == 20`, the shopper shows the Hot Rod Tour page (menu 0x15, `SHOPPER_HR`).
Otherwise it shows the events page (menu 0x14, `SHOPPER_EVENTS`). The events page lists the
four brackets 0..3 with their fee and prizes (economy.md table). The display uses "Week: %d".

### Registration

Registration rules (fee, double-fee check on race day, Hot Rod Tour needs paint gloss ≥ 2)
are in economy.md. `Shopper_RegisterEvent` (0x450250) handles events and `Shopper_OnHoverTourRegister` (0x451160)/0x4512b0 the tour.
Registering sets `+0x0c = 1` and `+0x14 = bracket`.

### Race day

`Career_IsRaceDay` (0x463df0) returns 1 when an event with `week == curWeek` exists (first match) and
`h % 36` is 28 or 29. That is the first two hours of Saturday. The map/garage use this to
offer the drag strip.

UNKNOWN: whether it also requires `+0x0c`. The decompiled body checks only week and hour;
the caller may check registration.

After the drag event, `DragMenu_UpdateEventAndPayout` (0x4397c0) (economy.md, Payout) sets `+0x18 = place`, pays the
prize and advances 8 h. That moves Saturday 28→36, the start of the next week, so the weekly
refresh runs.

- Missed events: no penalty code was found. The event just stays in the past part of the
  list.
- Awards view: `Career_CollectPastEvents` (0x462170) collects every past event (`week <= curWeek`) with
  `+0x0c != 0` and `+0x18 != 0`. That feeds the calendar "awards" view
  (`calendar_awards_roll.jpg`).

Qualifying (bracket time window, DQ, stages 1–3, "Qualify", "Stage %d") is in race.md.

## Respect

There are three numbers:

| Field | Meaning |
|---|---|
| `profile+0x38` | earned respect (int) |
| car respect | `cpCarStats::getPartRespect` (0x4062d0): `int(Σ part.respect)` over the current car's installed parts (PART_RSPCT) |
| total | `Profile_GetTotalRespect` (0x463b60): earned + current car respect |

**Respect level** `profile+0x30` (`Profile_UpdateRespectLevel` (0x4605c0)), recomputed on demand:

| total | level |
|---|---|
| < 20 | 0 |
| < 35 | 1 |
| < 55 | 2 |
| < 70 | 3 |
| otherwise | 4 |

**Map tier** `profile+0x158` (`Profile_AddRespect (0x463e90)(add)`):

1. `earned += add`.
2. Recompute `t = total`.
3. Raise the tier, never lower it: `t > 80` → 4, `t > 60` → 3, `t > 40` → 2, `t > 20` → 1.
4. Return 1 when the tier rose. The stats screen then shows the unlock popup (`+0x3a8 = 3`).

This runs after each street win:

- First win vs that racer: `add = 2`.
- Later wins: `add = 0`.

The tier is only re-evaluated there. Respect that comes from bolting on parts raises the tier
at the next street win.

Map (`Map_Enter` (0x441c10)): the number of selectable locations = `tier + 1` (`+0x384`). There are
5 locations, index 0..4. The selected location is `g_RaceLocation` (0x4a04f0) (low u16). Racers per
location: see below.

## Street racing (map → racers)

Racers are 50 records loaded from `cfg/racers/Racers.ini` (data.md; table in
`tests/data/re/racers.json`). Racer `i` belongs to location `i / 10`. Classes E, D, C, B, A
map to locations 0..4 in file order (10 each).

Racers screen build (`RacersScreen_BuildRacerList` (0x454030) → 0x454980..0x454d60):

1. The ctor (`RacersScreen_Ctor` (0x453b70)) sets `+0x394 = rand()%10`. Use UNKNOWN.
2. `+0x396 = location`.
3. Pick **6 of the location's 10** racers: list = [0..9]. Six times:
   `k = rand() % len; slot[i] = list[k]; erase list[k]`. Results go to `+0x398[0..5]`.
4. One part bet: `+0x3a4 = rand()%6` is the racer offering a part. The part is
   `Parts_PickJunkPart (0x45cfb0)(2*stake)` (economy.md).

Starting a race (`RacersScreen_StartRace` (0x4550c0)):

- Racer index `idx = location*10 + slot[sel]`. `stake = counter[idx] > 9 ? LOWBET : BET`.
- Pink-slip vs cash path: economy.md.
- `g_RaceType (0x4a04e8) = 2` (race type street). `g_RaceLocation (0x4a04f0).hi = idx`. The opponent car is built
  from the racer record (`Racers_BuildCarRecord` (0x4660f0)).
- The opponent's performance comes from the racer's TIME only: all seven perf modifiers =
  `getModVal(TIME)` (`getModValue` (0x419170)). Piecewise-linear over
  (21.95,0) (20.16,.1) (18.06,.2) (16.31,.3) (14.49,.4) (13.53,.5) (12.65,.6) (11.84,.7)
  (10.99,.8) (10.42,.9) (10.0,.95) (9.1,1.0). t ≥ 21.95 → 0; t ≤ 9.1 → 1.
- The racer ini PERFORMANCE DATA lines are ignored.

Result handling (`Career_ApplyStreetRaceResult` (0x453130)): economy.md. Wins and losses are counted at `+0x108` and
`+0x10c`.

## Hot Rod American Drag Race Tour

| Property | Value |
|---|---|
| Schedule | Once per 48-week year, week ≡ 20 (title 0) |
| Shopper page | `SHOPPER_HR`, only in that week |
| Entry | Bracket 4 ("sub 10 sec."), fee $500 (check doubled on Saturday) |
| Requirement | Current car paint gloss ≥ 2 (Custom or Deluxe Custom). The manual's "custom paint" requirement. |
| Prizes | $5000 / $2275 / $1250 for 1st/2nd/3rd |

The manual's "must qualify in the sub-12 bracket" is enforced by the qualifying run's time
window (race.md); this file found no other check. UNKNOWN beyond that.

Cover: `Race_UpdateScene` (0x41cca0) (race scene). When state `+0xc == 1` and `covers (profile+0x154) < 10`,
it saves a screenshot as `%s\COVER%i.JPG`, with the dir string at `profile+0x12c`. It is
framed with `menu\magazine\magazine_%02i.tga` (index = covers+1), and then covers += 1. The
career screen shows covers (`career_covers.jpg`, magazine menu `cpMenuCovers`). There are at
most 10 covers. UNKNOWN: the exact condition that sets the race scene state to 1 (race.md);
by the manual it is winning the tour.

## Completion

No "game over" or "career complete" state was found: no string, no flag, no menu. The career
is open-ended and the calendar keeps running. The goals implied by the data:

- Reach respect tier 4 (all 5 locations).
- Beat racer 50 "King" (TIME 8.8).
- Win Hot Rod Tour covers (max 10).

## Quick Race (`MainMenu_QuickRace` (0x440a60))

Called from the main menu. Race type `g_RaceType (0x4a04e8) = 5`. Order of rand calls:

1. `track = rand() % 6` (`g_RaceLocation` (0x4a04f0) low u16).
2. `et = rand() % 5 + 12.5`: target ET 12.5..16.5 s, used for both cars (`Race_SetCarRecordTimeAndMods` (0x418fb0)).
3. Player car `Race_BuildRandomCar` (0x418a40):
   1. `g = rand() % nCars`, re-rolled while CMX ∈ {SHEBEAST, REPTO, BRAIN, ALIEN}.
   2. `tires = rand() % 8`.
   3. `r, g, b = (rand()%101) * 0.01` each.
   4. `gloss = rand()%3 + 1`.
   5. `decal = rand() % 2`. If 1, one more `rand() % n` indexes the per-CMX decal list at g_PaintshopDecalMap 0x490670
      (n = that list's size). If 0, "NONE". hr_game orders the list by name ([INFERENCE]: the exe's order is
      the hash-map chain order of FindNextFile results).
4. The opponent car repeats step 3, then `CarRecord_CopyFrom` (0x440f10).

The manual's "not top/bottom cars" matches only the exclusion of the 4 special bodies.

## Two-player / network

The DirectPlay and GameSpy code (`FUN_0040e…`–`FUN_00412…`, strings "Lobbied Session",
"%s's Game") is out of scope for the career. It is listed in strings.md.
