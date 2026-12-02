# Screen 0x0e — Dragstrip (event ladder)

Class vtable vt_DragstripMenu `0x479a94` (slots: 0 dtor 00439790, 1 hover 0043a1c0, 2 drawStatics 004397c0, 3 click 0043a200,
4 no-op 0042e190, 5 update 0043a950, 6 enter 0043a550, 7 frame 00454020 (empty)). Ctor 004396f0.
Helper: leave to garage 0043a980.

## Event state (globals in race setup `g_GameStats` (0x4a04e0))

| global | meaning |
|---|---|
| `g_DragCurStage` (0x4a080c) (+0x32c) stage | 0 qualifying, 1..3 elimination stage 1..3, 4 done |
| `g_DragStageWon` (0x4a0814) (+0x334) | qualified (qualifying won) |
| `g_DragStage1Won (0x4a0818)/081c/0820` | stage 1/2/3 won |
| `g_DragStageET (0x4a0828)[4]` (doubles) | recorded time per stage (0.0 = none) |
| `g_DragTargetTime (0x4a0848)[]` (doubles) | value passed to race setup cpGameStats::buildDragOpponent (0x418670) (stage 0 uses `[1]` = `g_DragTargetTime1` (0x4a0850), stage n uses `[n]`) — meaning UNKNOWN |

Post-race Race_ProcessResults (0x423160) for type 6 (qualifying): `time[stage] = g_PlayerET (0x4a07d0)`; lost (`g_LastRaceWon (0x4a07d4) == 0`) → stage = 4,
else `won[stage] = 1`, stage++. Type 7: `time[stage] = g_PlayerET (0x4a07d0)`, `won[stage] = g_LastRaceWon (0x4a07d4) != 0`, stage++.
Both: stage = 4 if the car fails cpCarStats::isRaceable (0x406130) (part broken). Then switch 0x0e, except type 7 when stage == 4, all four
won and `week % 48 == 20` → magazine 0x1e (week = date / 36, Calendar_SplitHours (0x462000)).

Placing Career_GetDragPlacement (0x4193f0) (r1..r3 = stage wins): stage 0 → 1 (checked first: an unrun qualifying shows "1st", dragstrip reference); not qualified → -1 (DQ); stage 1 → 1; stage 2 → r1 ? 1 : 3;
stage 3 → r1&&r2: 1, exactly one: 3, none: 5; stage 4 → r1&&r2: 2-r3, exactly one: 4-r3, none: 6-r3; other → 0.

## Entry

| from | condition |
|---|---|
| post-race Race_ProcessResults (0x423160) | race type 6/7 (see above) |
| Last Minute 0x0d "back/race done" | Last Minute's return screen `+0x3b0 = 0x0e` set by rid 13 here |
| Calendar Calendar_Update (0x434e50) / Map Map_OnClick (0x4416a0) | registered event this week: cpGameStats::startDrag (0x4184e0)(setup, event.class) then switch 0x0e |
| Events/HR back Shopper_EventsBack (0x451660) | came from map (`+0x38c == 9`) and the event is registered |

## Art

Backdrop `menu\dragstrip\dragstrip_background.jpg`; REF `DRAGSTRIP_REF.REF` 18 records, HIT 3 records.

## Elements (enter 0043a550, index = registration order; no popups)

| idx | image (menu\dragstrip\…) | kind | initial rid | pick |
|---|---|---|---|---|
| 0 | dragstrip_lastminute.JPG (93x53) | static (manual) | 13 | – |
| 1 | dragstrip_raceback.JPG (113x52) | static (manual) | 14 | – |
| 2 | dragstrip_garageback.JPG (145x64) | static (manual) | 16 | – |
| 3 | dragstrip_finalstanding.JPG (169x59) | static, **never drawn** | 5 | – |
| 4 | dragstrip_msg_nextup.JPG (193x34) | static, rid rewritten per frame | 0 | – |
| 5 | dragstrip_msg_upcoming.JPG (193x34) | static, rid rewritten | 0 | – |
| 6 | dragstrip_msg_win.JPG (75x34) | static, rid rewritten | 0 | – |
| 7 | dragstrip_msg_loss.JPG (85x34) | static, rid rewritten | 0 | – |
| 8 | dragstrip_msg_qualified.JPG (96x34) | static | 3 | – |
| 9 | dragstrip_msg_disqualified.JPG (193x34) | static | 3 | – |
| 10–15 | dragstrip_msg_firstplace / secondplace / thirdplace / fourthplace / fifthplace / lastplace (518x32) | static | 17 | – |
| 16–22 | dragstrip_number_dq / first / second / third / fourth / fifth / sixth (87x46) | static | 10 | – |
| 23–36 | dragstrip_event_00 … dragstrip_event_13 (421x32) | static | 0 | – |
| 37 | dragstrip_lastminute_roll.jpg | rollover | 13 | 0xff |
| 38 | dragstrip_raceback_roll.jpg | rollover | 14 | 0xfc |
| 39 | dragstrip_garageback_roll.jpg | rollover | 16 | 0xf8 |

| rid | REF rect | HIT | on screen |
|---|---|---|---|
| 0 | (3,31,423,62) | – | event name banner ("WELCOME!! to the …") |
| 1 | (390,81,582,114) | – | EVENT: bracket text |
| 2 | (390,125,582,158) | – | CURRENT STAGE: text |
| 3 / 4 | (390,241,485,274) / (489,241,582,274) | – | QUALIFYING: status / time |
| 5 | (613,270,781,328) | – | CURRENT STANDING header (backdrop art; finalstanding image unused) |
| 6 / 7 | (390,285,485,318) / (489,285,582,318) | – | STAGE 1: status / time |
| 8 / 9 | (390,329,485,362) / (489,329,582,362) | – | STAGE 2: status / time |
| 10 | (654,331,740,376) | – | standing number |
| 11 / 12 | (390,374,485,407) / (489,374,582,407) | – | STAGE 3: status / time |
| 13 | (673,409,765,461) | 0xff | Last Minute (tweaks) button |
| 14 | (663,466,775,517) | 0xfc | Race button |
| 15 | (416,467,608,500) | – | TOTAL WINNINGS value |
| 16 | (647,520,791,583) | 0xf8 | Back to Garage button |
| 17 | (109,538,626,569) | – | final placing message |

## Enter (0043a550)

Resets +0x384 (event ptr), +0x388, +0x38c (winnings) = 0 and registers elements. Unless preload (`g_MenuPreloading` (0x4a0a9c)):
- `+0x384 = Career_FindEventForWeek (0x4620f0)(player, -1)`: the player's event record (0x1c bytes: +0 week, +4 u16 title, +0xc registered,
  +0x14 bracket class 0..4, +0x18 u16 placing) for the current week; asserts if none.
- if stage == 4 and placing `p = Career_GetDragPlacement (0x4193f0)() > 0`: `event.placing = p`; if `p < 4` trophy counter
  `g_ProfileClockHours (0x4a0d48)[p]++` (player+0x118+4p); prize = Career_GetBracketFeePrize (0x463d00)(class, p) added to money (and lifetime earnings) via
  Profile_AddMoney (0x463e70); `+0x38c = prize`. Runs on every enter while stage == 4.

Prize/fee table Career_GetBracketFeePrize (0x463d00)(class 0..4 clamped, place; place > 3 → 0); place 0 is the entry fee:

| class | fee (0) | 1st | 2nd | 3rd |
|---|---|---|---|---|
| 0 "20-22 sec." | 50 | 300 | 150 | 100 |
| 1 "15-20 sec." | 100 | 600 | 300 | 200 |
| 2 "12-15 sec." | 200 | 1500 | 750 | 500 |
| 3 "sub 12 sec." | 300 | 2550 | 1275 | 850 |
| 4 Hot Rod tour | 500 | 5000 | 2275 | 1250 |

## drawStatics (004397c0) — draw order

If no event (+0x384 null): default statics only.

1. Banner: element `23 + event.title` (title 0..13 → `dragstrip_event_NN`) at rid 0. Asserts title <= 14.
2. Font +0xb4 (Ui_DrawTextf (0x456520)) at `REF[1] + (4,4)`: class 0 `20-22 sec.`, 1 `15-20 sec.`, 2 `12-15 sec.`, 3 `sub 12 sec.`;
   class 4 (tour) draws nothing.
3. `REF[2] + (4,4)`: stage 0 `Qualify`; stage 4 `Done`; else `Stage %d` (stage).
4. If stage != 0: rid 3 shows msg_qualified (idx 8) if qualified else msg_disqualified (idx 9).
5. Ladder status (element rid rewritten, then drawn; an element drawn twice in one frame appears at both rids):

| stage | next up (idx 4) | upcoming (idx 5) |
|---|---|---|
| 0 | rid 3 | rid 6, rid 8, rid 11 |
| 1 | rid 6 | rid 8, rid 11 |
| 2 | rid 8 | rid 11 |
| 3 | rid 11 | – |
| 4 | – | – |

6. Only if qualified: win (idx 6) / loss (idx 7) results — stage 4: rid 11 by stage-3 win, then falls through;
   stage >= 3: rid 8 by stage-2 win; stage >= 2: rid 6 by stage-1 win.
7. Times: for i in 0..stage-1, stop at the first `time[i] == 0.0`; **only when not qualified** (the code tests
   `g_DragStageWon` (0x4a0814), not a per-stage flag) draws `%4.2f` of `time[i]` at `REF[{4,7,9,12}[i]] + (4,4)`, font +0xb4.
   (So times appear only after a failed qualifying.)
8. `$%d` of +0x38c at `REF[15]` (no offset), font +0xb4.
9. Buttons: stage 4 → idx 2 (garage back, rid 16); else idx 0 (last minute, rid 13) and idx 1 (race, rid 14).
10. Stage 4: placing message at rid 17: `p < 1` → lastplace (idx 15); else idx `p+9` (1 first … 5 fifth, 6 lastplace).
11. Standing number at rid 10 (every stage): `p < 0` → number_dq (idx 16); else idx `p+16`
    (0 → number_dq, 1 first … 6 sixth). During qualifying/stage 1 this shows "first".
12. Default statics.

## Hover (0043a1c0) / Click (0043a200)

Stage 4: keys 0xff and 0xfc ignored. Stage < 4: key 0xf8 ignored. Otherwise default hover; click by rid:

| rid | action |
|---|---|
| 13 Last Minute / 14 Race | (stage < 4 asserted) Car_BuildRaceCarRecord (0x408b20)(current car) + cpGameStats::setPlayerCar (0x417b80)(setup) load the car into the race setup; stage 0: cpGameStats::buildDragOpponent (0x418670)(setup, …, (float)`g_DragTargetTime1` (0x4a0850)), type = 6; else cpGameStats::buildDragOpponent (0x418670)(setup, …, (float)`g_DragTargetTime (0x4a0848)[stage]`), type = 7; cpGameStats::init (0x417a10)(setup); `g_RaceLocation (0x4a04f0) lo16 = 5`; level name cpGameStats::getTrackLevelName (0x4183a0) → `g_RaceGame (0x4bd0ac)+0x138`. rid 13: switch 0x0d and `lastMinute.+0x3b0 = 0x0e` (return here). rid 14: `g_RaceStartRequested (0x4a0354) = 1` (start the race) |
| 16 Back to Garage | only stage 4: 0043a980 = Career_AdvanceClock (0x4628c0)(player, 8) (advance the clock 8 hours, week rollover regenerates weekly content), switch 0x0c |

## Update / keyboard (0043a950)

Stage 4 only: Esc (1) pressed → 0043a980 (same as Back to Garage). No other keys.

## Sounds

Framework click/hover only.

## UNKNOWN

- `g_DragTargetTime` (0x4a0848) table semantics (passed as float to cpGameStats::buildDragOpponent (0x418670); likely opponent/bracket target time).
- Whether `time[i]` slots are cleared between events (affects the DQ-only time display).
