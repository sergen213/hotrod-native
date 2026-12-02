# Street Racing Map (id 0x09)

| item | value |
|---|---|
| class vtable | vt_MapMenu 0x479b90 |
| ctor | 004410f0 |
| dtor (slot 0) | 00441180 |
| hover (slot 1) | 00441400 |
| drawStatics (slot 2) | 004411b0 |
| click (slot 3) | 004416a0 |
| update (slot 5) | 00441b90 |
| enter (slot 6) | 00441c10 |
| frame (slot 7) | 00454020 (no-op) |
| helpers | 00441bd0 back, 00441bf0 Enter key, 00463df0 isRaceDay |

Entry points:
- Garage "race" button rid 0x3e (0043d360): when not multiplayer (`g_RaceType (0x4a04e8) != 3`), a current car exists
  (Career_GetCurrentCar (0x463ad0)) and it is complete (cpCarStats::isRaceable (0x406130)) -> 0x09 (else garage shows its own popup flag `+0x40c`).
- Racers Back rid 0x14 / Esc (RacersScreen_BackToMap (0x455fe0), stops voice tip 0x17).
- Shopper events/HR back (Shopper_EventsBack (0x451660)) when the shopper's return target `+0x38c == 9` and the event is
  still unregistered.

Backdrop `menu\map\map_background.jpg`; `MAP_REF.REF` 10 records, `MAP_HIT.HIT` 8 records.

State: `+0x384` number of unlocked street locations `= g_Profile_UnlockedLocations (0x4a0d88) + 1` (profile +0x158);
`+0x388` race-day flag = Career_IsRaceDay (0x463df0)(profile): 1 iff an event exists for the current week and
`clock % 36` is 28 or 29 (start of day 7), else 0. Both set on enter.

## Elements (enter 00441c10)

Location index (used for unlocking) = order of the first 5 statics.

| idx | rid | REF rect | image | kind | pick key | loc# | on screen |
|---|---|---|---|---|---|---|---|
| 0 | 0 | (601,153,710,250) | map\map_countryroad.jpg | static (manual) | – | 0 | Country Road |
| 1 | 5 | (445,296,552,389) | map\map_officepark.jpg | static (manual) | – | 1 | Office Park (business) |
| 2 | 8 | (320,387,428,488) | map\map_mainstreet.jpg | static (manual) | – | 2 | Main Street |
| 3 | 1 | (297,177,411,269) | map\map_river.jpg | static (manual) | – | 3 | River |
| 4 | 3 | (109,237,213,331) | map\map_lake.jpg | static (manual) | – | 4 | Lake front |
| 5 | 7 | (617,369,731,460) | map\map_dragstrip.jpg | static (manual) | – | – | Drag strip |
| 6 | 4 | (593,267,763,365) | map\map_raceday.jpg (171x99) | static (manual) | – | – | "race day" banner |
| 7 | 2 | (42,192,96,246) | generic\voicetip.jpg | static (manual) | – | – | voice tip button |
| 8 | 2 | | generic\voicetip_roll.jpg | rollover | 0xe4000000 | | |
| 9 | 0 | | map\map_countryroad_roll.jpg | rollover | 0xf8000000 | 0 | |
| 10 | 5 | | map\map_officepark_roll.jpg | rollover | 0xf0000000 | 1 | |
| 11 | 8 | | map\map_mainstreet_roll.jpg | rollover | 0xf4000000 | 2 | |
| 12 | 1 | | map\map_river_roll.jpg | rollover | 0xfc000000 | 3 | |
| 13 | 3 | | map\map_lake_roll.jpg | rollover | 0xff000000 | 4 | |
| 14 | 7 | | map\map_dragstrip_roll.jpg | rollover | 0xec000000 | | |
| 15 | 9 | (27,513,117,557) | map\map_back_roll.jpg | rollover | 0xe8000000 | | Back |

All blend 0 (opaque). REF rid 6 (34,347,263,499) 230x153 is unused by code (matches the unused
`map_newarea.JPG`, 230x153). HIT rects equal the REF rects of rids 0,1,2,3,5,7,8,9 (no HIT for rids 4, 6).

## drawStatics (004411b0)

1. Voice tip (element 7) at REF[2].
2. Elements `0 .. unlocked-1` (locations 0..4 in the order above) at their REF. Locked locations are not
   drawn (backdrop shows through).
3. Drag strip (element 5) always.
4. Race-day banner (element 6) at REF[4] when `+0x388 != 0`.
5. Default statics.

## Hover (00441400)

Local map pick key -> location#: 0xf8->0, 0xf0->1, 0xf4->2, 0xfc->3, 0xff->4. If the key is a location
with `location# >= unlocked`: nothing drawn, no sound. Otherwise default hover (cpMenu::hover (0x42ffa0)).

## Click (004416a0)

After cpMenu::click (0x4305a0). Locked location keys (as in hover) are ignored. Switch on rid:

| rid | action |
|---|---|
| 0 / 5 / 8 / 1 / 3 | cpGameStats::init (0x417a10)(race setup `g_GameStats` (0x4a04e0), reset); track `g_RaceLocation (0x4a04f0) (u16)` = 0 / 1 / 2 / 3 / 4; Racers_LoadDatabase (0x465940)(`g_RacerDb` (0x4a1768)) (loads `cfg\racers\Racers.ini` once); stop voice tip 0x1e; -> Racers 0x0b |
| 2 | play voice tip 0x1e (Starting_a_Race.ogg) |
| 7 | race day (`+0x388 != 0`): stop 0x1e; cpGameStats::init (0x417a10); track = 5; find the schedule record with `week == clock/36`: if `registered == 0`: event id 0 (HR) -> Shopper HR 0x15, else -> Shopper events 0x14 with shopper `+0x388 = record index`; in both cases shopper return target `+0x38c = 9`. If registered: if `eventId != 0` or current car `+0x6c (u16) > 1`: cpGameStats::startDrag (0x4184e0)(race setup, record.class) -> Dragstrip 0x0e; else nothing. Not race day -> Calendar 0x0f. |
| 9 | Map_BackToGarage (0x441bd0): stop 0x1e -> Garage 0x0c |

Track ids written to `g_RaceLocation` (0x4a04f0): 0 country road, 1 office park, 2 main street, 3 river, 4 lake, 5 drag strip
(the Racers screen uses 0..4 to pick `racer_location_*` and racer ids `track*10 + n`).

## Keyboard (update 00441b90)

- Esc (1): Map_BackToGarage (0x441bd0) (stop 0x1e, -> Garage).
- Enter (0x1c): Map_DebugStartRace (0x441bf0): stop 0x1e and set `g_RaceStartRequested (0x4a0354) = 1` (the leave-menus/start-race request flag
  also set by the garage test-drive path, 0043d360) without configuring a track [INFERENCE: leftover debug shortcut].

## Sound

Enter: if `g_MenuPreloading (0x4a0a9c) == 0` (not during menu-system start-up) and once-flag `g_VoiceTipPlayed_RaceMap (0x4a0db0) == 0`:
set it and play 0x1e (Starting_a_Race.ogg). Voice tip button replays it.

## UNKNOWN

- Who increments `g_Profile_UnlockedLocations` (0x4a0d88) (unlocked locations) — outside the UI.
- Meaning of car `+0x6c` (u16, must be >= 2 to race an HR event) — car record owned by car/garage RE.
