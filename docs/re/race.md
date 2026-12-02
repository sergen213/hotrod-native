# Race rules (HotRod.exe)

Scope: race types, start sequence, disqualification, ET/speed, win/lose, drag-event progression, opponent AI,
last-minute tweaks, nitro, shifting, part blow-ups, RNG. Out of scope: vehicle physics internals (`cpPhyJeep`,
CinePhysics), payouts (docs/re/economy.md), save format.

All addresses are HotRod.exe virtual addresses. `FUN_x` refers to `analysis/decomp/HotRod/decomp.c`. Some code is
not a function in that dump; it was decompiled with `tools/ghidra/scripts/DecompAt.py`: `0x401b80` (AI finish
check), `0x42b2c0` (player finish check), `0x43a1c0`/`0x43a200`/`0x43a550` (drag-strip menu), `0x43f800`/`0x43faa0`
(last-minute sliders), `0x4525f0`/`0x453750` (stats screens). Constants were read from the PE file
(`.rdata`/`.data` file offset = VA − 0x400000). Doubles are written as `[addr] = value`.
Machine-readable copy: `tests/data/re/race_rules.json`.

Tags: **[VERIFIED]** means read from code or data. **[INFERENCE]** means a name or meaning chosen by me.
**UNKNOWN** means not determined.

## 1. Objects and globals

| Object | Address / field | Meaning |
|---|---|---|
| gGameStats | `0x4a04e0` (`cpGameStats`, cpGameStats.cpp) | reset by `FUN_00417a10` |
| raceType | `0x4a04e8` (+0x08) | enum below |
| replayPlayback | `0x4a04ec` (+0x0c) | ≠0 while the post-race replay plays recorded inputs (`FUN_00424f60` prints "StartPlayBack()") |
| location (u16) | `0x4a04f0` (+0x10) | track index 0..5 (§2) |
| opponent record | +0x108 (`0x4a05e8` = rumored/target time, float) | written by `FUN_00417d90`, read by `FUN_004181a0` |
| player car record | +0x1f8 (`0x4a06d8` = car quarter time, float) | written by `FUN_00417b80` from `FUN_00408b20(curCar)`, read by `FUN_00417fa0` |
| topSpeed (double) | +0x300 (`0x4a07e0`) | max displayed speed, `FUN_00417a90` keeps the max |
| isHost (MP) | +0x308 | `FUN_00417ac0` returns it only if raceType==3 |
| lastWon | `0x4a07d4` | 1 = player won the last race |
| playerET / oppET (float) | `0x4a07d0` / `0x4a07cc` | last race elapsed times |
| MP wins / losses / no-result | `0x4a07fc` / `0x4a0800` / `0x4a0804` | `FUN_00423160` case 3 |
| drag curStage | `0x4a080c` (+0x32c) | 0 = qualify, 1..3 = stage, 4 = `DRAG_DONE` (assert string @0x48b418) |
| drag bracket | `0x4a0810` (+0x330) | event bracket 0..4 |
| drag stageWon[4] | `0x4a0814..0x4a0820` | [0] qualified, [1..3] won stage 1..3 |
| drag stageET[4] (double) | `0x4a0828` | player ET per stage |
| drag target[4] (double) | `0x4a0848` | [1..3] opponent target time (§9) |
| race object | `DAT_004bd0ac` (`cpHarleyGame`) | fields below |

Race object fields: `+0x250` game clock, `+0x258` dt (double), `+0x268` green-light time, `+0x278` race clock,
`+0x288` post-race timer, `+0x290` countdown, `+0x298` started (green), `+0x29c` race over, `+0x2a0` number of
finish events, `+0x2b8` breakdown timer, `+0x2c8`/`+0x2d0` MP local/remote ET, `+0x310` player vehicle,
`+0x318` AI vehicle (0 if none), `+0x314` camera, `+0x32c` result state (§6), `+0x148`/`+0x1b0` player/AI input
recorders.

Vehicle fields (`cpVehicle`, cpVehicle.cpp; AI subclass `cpAiVehicle` 0x3b0 bytes, player subclass 0x450 bytes):
`+0x18` player-controlled flag, `+0x98` rpm % (double), `+0xa0` shift timer (double), `+0x14c` gear (−1 = neutral,
0..4), `+0x150` accel[6], `+0x168` gearSpeed[6], `+0x184` nitro active, `+0x188` nitro burn time, `+0x190` has nitro,
`+0x198` nitro rpm rate, `+0x1b0` launched, `+0x1c0` car record (+0x1c0 time, +0x290 u16 nitro level, +0x294..+0x2ac
seven part modifiers), `+0x2d8` hit-opponent flag, `+0x2dc` finished, `+0x2e4` broken down, `+0x34c` spawn position,
`+0x358` spawn rotation (3×3 floats), `+0x384..+0x39c` modifiers: horse_power, wheel_traction, suspension_traction,
clutch_speed, gear_ratio_low, gear_ratio_high, max_speed (names from the NaN asserts in `FUN_004683a0`).

## 2. Race types and locations [VERIFIED]

| raceType | Name [INFERENCE] | Set at | AI opponent | Notes |
|---|---|---|---|---|
| 0 | NONE / career default | `0x440785` (main menu "Play Game") | no | |
| 1 | TEST_TRACK | `0x43dd65` (TRACK_TEST_00.LVL, location 0) | no | race ends at the player's finish; no breakdown |
| 2 | STREET | `0x452e4c`, `FUN_004550c0` (Racers menu) | yes | |
| 3 | RACE_MULTIPLAYER | `0x40e288`, `0x4111b0`, `0x4405e2`, `0x443da2` | no (remote car) | assert string @0x489418 |
| 4 | SHOWROOM | `0x43dc95` (SHOWROOM.LVL), `0x44ded9` (AUTOSALES.LVL) | no | no racing; update goes to `FUN_0041dce0` |
| 5 | QUICK_RACE | `0x440acb` (`FUN_00440a60`) | yes | no best-time or high-score record |
| 6 | DRAG_QUALIFY | `0x43a3cb` (`FUN_0043a200`, curStage==0) | yes, ignored | bracket check only |
| 7 | DRAG_STAGE | `0x43a375` (curStage 1..3) | yes | |

Race setup `FUN_0041fdf0` creates the AI for types 2, 5, 6, 7 (`FUN_0041e830`) and the remote car for type 3
(`FUN_00424060`). The player car is created in `FUN_0041e570`.

Location `0x4a04f0` → level (`FUN_004183a0`): 0 `TRACK_TEST_00.LVL`, 1..4 `TRACK_0N.LVL`, 5 `TRACK_DRAG_01.LVL`.
Drag events always use 5. Track lengths are about 400 m from spawn to the FINISH trigger (docs/re/levels.md §6).
The Racers-menu location pictures are registered in index order country, business, mainstreet, river, lakefront
(`0x454a18..0x454a5d`). [INFERENCE] picture index = location index.

Showroom (type 4, loader `FUN_0041f540`, update `FUN_0041dce0`): the car is placed at SPAWNPOINT01's location only
(`FUN_0042a400`; the spawn rotation is read but not applied, so the model keeps its own orientation). Camera FOV
π/180·65 (0x479708·0x4796a0·0x479698), clip 0.05..10000. Each frame the camera sits on a sphere of radius 1.65
(0x479740) around the spawn location: Cine offset (sin az·sin pol, cos pol, cos az·sin pol), looking at the spawn.
Azimuth `+0x300` (deg, starts 0) += spin·dt·5.5 (0x478808), wrapped to [0,360); spin `_DAT_004896d0` starts 1.0
and is reset to ±1 every frame, a joystick X deflection sets it to −clamp(lX,−40,40). Polar `_DAT_004896d8`
(starts 60°) += 2·lY·dt, clamped [40,80] (port: analog MenuDown − MenuUp × 1000). Verified against shopper_cars_view / garage_viewcar.

Best times: on the player's finish (ev 1) every type but 5 inserts (profile name, ET) into the best-times list
`DAT_004a0a70` (`FUN_004265d0` @0x42554f); the reference high-score table holds both test-track runs.

## 3. Frame order and timing (`FUN_0041d3a0`) [VERIFIED]

1. `dt = now − last` (`+0x258`), clamped to 0.1 s (`[0x477dc8] = 0.1`), and 0 while paused (`+0x2c`).
   Slow motion (`FUN_00424b20`) also scales dt. During replay, dt is multiplied by the playback rate `+0x128`.
2. `+0x250 += dt`. If not in replay, `race clock +0x278 += dt`.
3. On the first frame of every type except 1, play sound 5 `Revs.WAV`.
4. HUD countdown `FUN_00427820(hud, countdown × 30)` (§4).
5. Countdown `+0x290 −= dt`, but only after the camera flyover has finished (`camera+0x3c8 == 0`). In MP the
   countdown waits for the peer (`+0x118`).
6. Breakdown timer (§11). Physics `cpPhyEnvironment::simulate_until(+0x2c0)`. Then level triggers, player input
   `FUN_004214f0`, player update `FUN_00469930` (vtable+0x30), breakdown check, AI update `FUN_00401340`
   (= `FUN_00401dc0` AI brain + `FUN_00469930`).
7. After green, inputs are recorded each frame at time ET (`FUN_00467080`) for the replay.

The post-race timer starts at 6.0 s. When it expires, `+0x320`/`+0x324` = 1 and the race leaves.
Escape (action 0x23) jumps the flyover camera to its last key. After the race it sets the camera time to 1000.0.

## 4. Start sequence (christmas tree) [VERIFIED]

`FUN_004238e0` (race reset) sets `countdown +0x290 = 7.0` (`0x4238f6`, high dword 0x401c0000) and
`post timer +0x288 = 6.0`. The tree is driven by `e = 180 − 30·countdown` frames (`[0x477dd0] = 180`) in
`FUN_00427820`. There is no randomness.

| e (frames) | countdown left (s) | Event | Node (HUD +offset, cmx) | Sound (`DAT_004a0358` index) |
|---|---|---|---|---|
| e < 0 | > 6.0 | nothing | | |
| 0 ≤ e < 27 | 6.0..5.1 | intro animation frame `e × 0.5556` (`[0x479800]`) | HUD_Countdown.cmx (+0x8f4) | |
| 27 ≤ e < 58 | 5.1..4.067 | amber 1 | HUD_Lights_01 (+0x8f8) | 10 `Start_3.WAV` |
| 58 ≤ e < 89 | 4.067..3.033 | amber 2 | HUD_Lights_02 (+0x8fc) | 9 `Start_2.WAV` |
| 89 ≤ e < 120 | 3.033..2.0 | amber 3 | HUD_Lights_03 (+0x900) | 8 `Start_1.WAV` |
| 120 ≤ e < 151 | 2.0..0.967 | **GREEN**: `FUN_00422980` | HUD_Lights_04 (+0x904) | 11 `Start_GO.WAV` |
| 151 ≤ e < 180 | 0.967..0 | lights hidden, outro frame `(e−151)·0.5556 + 30` | | |
| e ≥ 180 | 0 | tree hidden | | |

Thresholds: 27 `[0x479810]`, 58 `[0x479808]`, 89 `[0x4797f8]`, 120 `[0x4797f0]`, 151 `[0x4797e8]`. From e ≥ 27, if
the result state is 4 (jump start or out of lane), HUD_Lights_05 (+0x908, the red light) is shown too.
Each light step is 31 frames = 1.0333 s. Each light and sound fires once (latches `hud+0x68..0x74`).
Replay uses the `_R` cmx set (+0x90c..+0x920).

`FUN_00422980` (green) runs once: `started +0x298 = 1`, `greenTime +0x268 = race clock +0x278`.
The countdown runs 7 s, so the flyover-to-green delay is 5 s.

**Reaction time** is not measured or shown separately. There is no "react" string in HotRod.exe. ET counts from
green, so it includes the reaction time.

## 5. Player controls and start rules (`FUN_004214f0`) [VERIFIED]

Action ids passed to `FUN_00416690(&DAT_004a01d0, id)`. Names are from the manual and their use [INFERENCE]:
0x12 Accelerate, 0x13/0x14 Steer L/R, 0x16 Brake, 0x1b Shift Up, 0x1c Shift Down, 0x1f Boost (nitro),
0x1e Switch Cam, 0x23 Escape/skip. Manual keys: W, E, Q, A, D, B, Space.

- **Accelerate held**: `FUN_004693d0(car, throttle)`; throttle is `+0x220`, 1.0 for digital input. The first press
  in neutral plays the rev sound. **Launch**: on the first accelerate frame with `gear ≥ 0` and Brake not held,
  `FUN_0046a7d0` sets launched `+0x1b0 = 1`.
- **Brake held, or car in neutral before green**: handbrake on (`FUN_00468f80`), brake lights on.
- **Jump start (DQ)**: before green (`+0x298 == 0`), if the car is in gear (`gear ≥ 0`) and Brake is released, or
  Shift Up is pressed without Brake held, then `FUN_00423080(race, 4)` runs and HUD_Disqualified (+0x8e0) is shown.
  So the legal start is: hold Brake, shift into gear, release at green. The manual says: "push on the gas but don't
  put the car in gear until the light turns green".
- **Boost**: only after green, if the car has nitro (`+0x190`), nitro is not active, and burn time < 2.0
  (`[0x477288]`). It calls `FUN_0046a5a0` (activate) and shows the tail-pipe flames.
- **Shift Up**: `FUN_00469160`. **Shift Down**: `FUN_00469340`, after green only.

## 6. Result state machine (`FUN_004229d0`, `FUN_00423080`) [VERIFIED]

`FUN_00423080(race, ev)`: if the race is not over, call `FUN_004229d0(ev)` then `FUN_004229d0(1)`, and set
`finished = 1` on both cars. Events and result state (`race+0x32c`):

| ev | Source | Effect (single-player types) |
|---|---|---|
| 1 | player crossed FINISH (`0x42b2c0`), or forced | first finisher (`+0x2a0 == 0`): state 1 WIN, `lastWon = 1`. Otherwise: race over and sound 6 `Lose_Race.WAV`. Always: `playerET = clock − greenTime`; if type ≠ 5, profile best time (`FUN_00460130`, keeps min at profile+0x3c, asserts ET > 0 and > 6.0) and high score (`FUN_004265d0`); car time record `FUN_00408020` |
| 2 | AI crossed FINISH (`0x401b80`) | ignored in type 6. First finisher: state 2 LOSE, `lastWon = 0`. Otherwise: race over, sound 7 `Win_Race.WAV`. Always `oppET = elapsed` |
| 3 | player hit the AI after green (`FUN_0046bd70`) | if state is still 0: state 3, race over, sound 6 |
| 4 | jump start (§5) or out of lane (§7) | if state is still 0: state 4, race over, sound 6 |
| 5 | car broke down, then 6.0 s passed (§11) | state 5, race over, sound 6 |

- Type 1: race over at the player's finish. Type 6: see §9.
- **Timeout** `[0x477270] = 30.0` s after green, checked every frame in each car's finish check (vtable+0x34).
  Player not finished (`0x42b2c0`): `FUN_00423080(2)`, so the AI wins. AI not finished (`0x401b80`): ev 0 (a no-op)
  if nobody has finished, then ev 1, AI `finished = 1`, then `FUN_00423080(2)` if the race is still not over. So a
  player who is still racing wins with ET = elapsed. If the player already won, `playerET` is overwritten with the
  elapsed time (> 30 s). This quirk is faithful to the code.
  Before green, `greenTime` is still 0 (both clocks are zeroed at level load, `0x41ff78..0x41ffbe`), so "elapsed" is
  the time since load. If the flyover plus countdown ran past 30 s, the check would fire before green
  [INFERENCE: not observed].
- The VOID trigger: if a car's contact list hits "VOID" @0x488200 before "FINISH" @0x4881f8 in list order, the scan
  stops for that frame.
- **HUD** (`FUN_00427c00`): state 1 shows HUD_WIN (+0x8cc), or HUD_You_Qualified (+0x8d4) in type 6, immediately.
  State 2 shows HUD_LOSE (+0x8d0) once the post-race timer ≤ 2.0. States 3/4 show HUD_Disqualified (+0x8e0) at the
  same time. Each shows for 1.5 s.
- Stats screen (`0x4525f0`): ET `"%4.2f"` @0x489c0c, `"DNF"` @0x48eaa4 if ET ≤ 0, top speed `"%4.2f mph"` @0x48ea98
  from `topSpeed`. State 3 shows `"$%d Damage (Cur: $%d)"` @0x48ea54 (collision damages paid). Bet result
  `"lost car"` @0x48ea7c (stats state 4). Amounts: docs/re/economy.md.

**Multiplayer** (type 3, `FUN_004229d0` first branch):
- ev 1: `localET = elapsed`; won if remote ET < 0 (not finished yet) or `localET < remoteET`.
  Win sets state 1 and sound 7; otherwise state 2 and sound 6.
- ev 4: `localET = 100.0`, state 4.
- Results text `FUN_00423160` case 3: each time < 0 is treated as 30.0. `c = trunc(t × 100)`, then
  `": %2i.%02i %s"` @0x489b60 with suffix `"(Winner)"` (strictly faster), `"(Tie)"` (equal) or `" "`.
- Local line is `": DNF"` @0x489b58 if state 4. Remote line is `": DNF"` if remote ET > 90.0 `[0x477e28]`.
- Tally: if either time ≤ 90: remote ≤ local counts a loss (ties count as a loss), else a win. Otherwise it counts as
  no result.

## 7. Lane rule (out-of-lane DQ) — `FUN_00469930` @0x4699a8..0x469bcc [VERIFIED]

Only for the player car (`+0x18 ≠ 0`), while not finished and the race is not over. It is active before green too.
- Build a plane through spawn `P = +0x34c`, `P + col1(R)` and `P + col2(R)`. R is the spawn rotation at `+0x358`;
  col1 = (+0x35c, +0x368, +0x374), col2 = (+0x360, +0x36c, +0x378).
- `d` = signed distance of the car body position from the plane (its lateral offset from the spawn line).
- In MP on the non-host, `d = −d`.
- DQ if `d > 0 and |d| > Tpos[loc]` or `d < 0 and |d| > Tneg[loc]` (strict). Then the handbrake goes on,
  HUD_Disqualified shows, and `FUN_00423080(race, 4)` runs.

| location | 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| Tpos (units) | 1.0 | 1.0 | 1.0 | 1.0 | 1.0 | 1.5 |
| Tneg (units) | 1.5 | 1.2 | 1.85 | 1.7 | 1.7 | 1.2 |

Stack-built at `0x469a5c..0x469ac6` (Ghidra's decompile mislabels them; use the asm). Spawns are SPAWNPOINT01
(player/host) and SPAWNPOINT02 (AI/client). UNKNOWN: which sign points toward the other lane. The AI is never lane
checked and never steers.

## 8. ET and speed display (`FUN_00426dc0`) [VERIFIED]

- **ET** = `race+0x278 − race+0x268`. Live display: `"%4.2f"` @0x489c0c while started and not over. After the
  finish it shows the stored `playerET`/`oppET`. Before green it shows `DAT_00489c04`.
- **Tach needle** (HUD_Tach_Needle +0x8c4) shows `FUN_004695e0` (tach 0..100) except in gear ≥ 4 (`car+0x14c`,
  not in replay), 0x427385..0x42740f: if the tach rose (`> hud+0xb0`, the previous tach), fell by ≥ 1.0
  (`[0x477db0]`) or is ≥ 95 (`[0x477278]`), the needle = tach; else, while the needle is < 95, it creeps
  `+3·dt` (`[0x4796f8]`) ("creeping" flag). `hud+0xb0` = tach.
- **Speedometer** (0x427427..0x427679), `v = |cpPhyJeep+0x4c|`:
  1. `t = v × 3.33` (`[0x4797e0]`). While Accelerate (action 0x12) is held and the car has not finished
     (`car+0x2dc`), `t = max(t, held)`.
  2. `held` (`hud+0x90`): `t > held` → `held = t`, rising flag `hud+0x98 = 1`. `t < held`: with the flag clear,
     `held = t`; with it set, only when `t < held − 5.0` (`[0x4796d0]`), which also clears the flag.
  3. `smooth` (`hud+0xa0`): `held ≤ smooth` → `smooth = held`; else `smooth += max((held − smooth)·dt·30, 0.1)`
     (`[0x477270]`, `[0x477dc8]`; no clamp to `held`).
  4. `s = smooth`, forced to 0 when `v < 10` (`[0x476d90]`) with the handbrake flag `car+0xdc`, before green
     (`race+0x298`), when `race+0x34` is set, or when `s < 1.0`.
  5. Display `hud+0xb8`: `= s`, except while the needle creeps (not in replay) and `|s − hud+0xa8| < 0.1`: then
     `needle − tach > 0` → `0.2·(needle − tach) + s` (`[0x4796c0]`), else the previous display is kept.
     `hud+0xa8 = s`.
  6. Shown value = display × 1.8 (`[0x4797d8]`) formatted `"%05.1f"` @0x489bfc. That value feeds `topSpeed`
     (`FUN_00417a90`), shown after the race as `"%4.2f mph"`.
  - Net factor ≈ 5.994 × units/s. With 1 unit = 2.54 m [INFERENCE, levels.md], real mph would be 5.68 × units/s, so
    the "mph" is a game unit.
- Gear indicator: `FUN_00414470(gear + 1)`.

## 8a. Race-world effects [VERIFIED]

- **Skid marks** (`FX_Skidmark.CMX`, 4-vertex quad, FX_SKIDMARK.TGA, SRC_ALPHA/INV_SRC_ALPHA, material opacity keyed
  over 60 key frames). Pool `DAT_004a2f88`: `FUN_00467d80` `addCMXResource(.., 0x800)`, 2048 entries of stride 0x34
  (position +0xc, 3×3 rotation +0x18, age +0x3c); `+8 = getMaxTime` = 60.
  - Skid flag `car+0x344`: set only by the handbrake `FUN_00468f80` when `|v| > 5` on a new application or
    `|v| > 2.0` (`[0x477288]`); cleared every frame (`FUN_00468a80`). In replay it comes from record bit 0x13.
  - Lay `FUN_0046a980(car, side, tyre)` for the rear tyres (`car+0xfc` TIRE_BACK_LEFT side 0, `+0x100` side 1),
    player then AI, from `FUN_0041d3a0` after peel smoke `FUN_0046acc0` and skid smoke `FUN_0046a830`; then
    `+0x348 = +0x344`. On a new skid the last point (`car+0x32c + side·0xc`) = tyre. While `|last − tyre| > 0.1`
    (`[0x477dc8]`): `last += unit(tyre − last)·0.1` and a mark is added at `(last.x, 0.025, last.z)` (0x46ab1c),
    rotated by yaw `atan2(f.x, f.z)` then pitch of the car forward `f` (`FUN_00405560`, `FUN_00405360`).
  - Add `FUN_00467c30`: first entry with age < 0, else the one with the largest age (start −1000 `[0x479f04]`); age 0.
  - Update `FUN_00467cf0` (each frame after the camera): `age += dt` (seconds, `race+0x258`); `age < 60` →
    `requestHierController(.., race+0x330, pos, rot, age)` (the key time is the age in seconds, so a mark fades over
    60 s); else free. Reset on race (re)start/replay (`FUN_004230d0` → `FUN_00467cd0`, race load `FUN_00467dc0`).
- **Start-line flares** RACE_3/2/1/GO (cpCMXEntity, TRACK_02 and TRACK_DRAG_01, all at the start line): SpawnState
  (0x5002) = 0 in the LVL, so `cpEntity::update` (Cineplay 0x15140) turns them on at spawn and
  `cpCMXEntity::vUpdate` draws them every frame at the entity time. HotRod.exe never names them; the only entities it
  switches are the cpCameraEntities (class 0x50012, turned off at load). They burn for the whole race.
- **Effect packages** `FUN_0045b9f0` loads FX_PEELOUTSMOKE_01_PKG (0), FX_TAILPIPEFLAMESMOKE_PKG_01 (1),
  FX_CAR_SMOKE (2), E_CAR_SMOKE_BLACK (3). The five `FUN_0045bd60` emit calls (0x4692c2, 0x46a7b8, 0x46a96a,
  0x46adf1, 0x46bef0) use packages 0, 1, 0, 0, 3: **FX_CAR_SMOKE is never emitted**.
- **Sun lens flare** (`FUN_00414960`/`FUN_00414b30`, screens/hud.md §9) never runs with the shipped data: no level
  has a node named exactly `SUN`, and Lens_Flare_01..04.cmx are not in resource.rod.
- **Replay camera** `FUN_0041b230` (each frame in camera mode 3): `FUN_0041f2d0` picks the cpCameraEntity (all of
  class 0x50012 gathered at load, `race+0x6d8`) nearest to the player car body within 1000 units; the camera moves to
  that entity's camera node (param 0x5c01), pitches/yaws at the car and rolls upright. None within 1000 → unchanged.

## 9. Drag events [VERIFIED]

Start (`FUN_004184e0(bracket)` from `FUN_004416a0`/`FUN_00451660`, bracket = event+0x14): `curStage = 0`, flags and
ETs cleared, `target[1..3]` = row `bracket` of this table (stack @0x418533..0x418613):

| bracket | label (@0x48a2b0..) | qualify window (s) | target[1] (qualify + stage 1) | target[2] | target[3] |
|---|---|---|---|---|---|
| 0 | "20-22 sec." | 20 ≤ ET ≤ 22 | 21.0 | 20.0 | 19.5 |
| 1 | "15-20 sec." | 15 ≤ ET ≤ 20 | 17.5 | 16.0 | 14.5 |
| 2 | "12-15 sec." | 12 ≤ ET ≤ 15 | 13.0 | 12.0 | 11.5 |
| 3 | "sub 12 sec." | 0 ≤ ET ≤ 12 | 11.0 | 9.8 | 9.0 |
| 4 | "sub 10 sec." | 0 ≤ ET ≤ 10 | 9.1 | 8.8 | 8.5 |

- Qualify window: `FUN_004229d0` case 1, type 6, table at `esp+0x30` built @0x422d4d..0x422ddd. ev 1 in type 6
  ends the race at once. DQ (state 2, `lastWon = 0`) if `ET > max` or `ET < min`. The AI's finish (ev 2) is
  ignored in type 6, so qualifying is against the clock. A lane DQ or jump start is still state 4.
- Race start (`0x43a200`): curStage 0 → `FUN_00418670(target = 0x4a0850)`, type 6. Otherwise
  `FUN_00418670(target[curStage])`, type 7. Location = 5. curStage 4 asserts "Cannot do this option when the race is
  done."
- After the race (`FUN_00423160`):
  - type 6: `stageET[cur] = playerET`. If won: `stageWon[cur] = 1`, `cur++`. Else `cur = 4` (DONE).
  - type 7: `stageET[cur] = playerET`, `stageWon[cur] = lastWon`, `cur++`.
  - Both types: if the car can no longer race (`FUN_00406130(car) == 0`), `cur = 4`.
- Placement `FUN_004193f0` (q, s1, s2, s3 = stageWon[0..3]):
  - not qualified → −1 (`dragstrip_number_dq`).
  - cur = 0 or 1 → 1.
  - cur = 2 → s1 ? 1 : 3.
  - cur = 3 → s1&&s2 ? 1 : (s1||s2 ? 3 : 5).
  - cur = 4 → s1&&s2 ? (s3 ? 1 : 2) : (s1||s2 ? 4 − s3 : 6 − s3).
  - Placements 1..6 map to "first".."sixth". When done (`0x43a550`): `event+0x18 = place`; if place < 4,
    `DAT_004a0d48[place]++`; prize `FUN_00463d00(bracket, place)` is paid via `FUN_00463e70` (economy.md).
- HR Tour hook: type 7 at curStage 3 with q, s1, s2 won and calendar week `w % 48 == 20` (`FUN_00462000`), or the
  cheat flag `DAT_004bcf94`, sets `race+0xc = 10` (cover sequence). In `FUN_00423160` type 7, if cur = 4 with all
  four flags set in that week, the next menu is 0x1e instead of 0xe.

## 10. Opponent generation [VERIFIED]

- **Street (type 2)**: Racers.ini row (Class, Name, Time = rumored ET, …) → gGameStats+0x108 (`FUN_00417d90` in
  `FUN_004550c0`). The car record comes from `FUN_004660f0`, which sets nitro level (`+0xd0`) = 1 for every racer.
- **Drag (types 6/7)** `FUN_00418670(target)`:
  - `T = target + 0.1 − (rand() % 50) × 0.01` (`[0x478cf0]` f 0.1, `[0x477dc0]` f 0.01).
  - nitro level = `rand() & 1`, forced to 1 if `T < 16.0` (`[0x478ce8]`).
  - car/paint `FUN_00418a40`: car = `rand() % carCount`, re-rolled while SHEBEAST/REPTO/BRAIN/ALIEN; tires
    `rand() & 7`; rgb `rand() % 101 × 0.01` ×3; gloss `rand() % 3 + 1`; decal `rand() & 1`, and if 1 one more
    `rand() % nDecals` indexes the car's decal list (game.md §quick race).
  - all seven part modifiers = `getModVal(T)` (`FUN_00419170`, below).
- **Quick race** `FUN_00440a60`:
  - `loc = rand() % 6`, `T = 12.5 + rand() % 5` (`[0x479b88]`, so 12.5..16.5).
  - Player and AI each get a random `FUN_00418a40` car with time T, nitro level 1 and modifiers `getModVal(T)`.
- **AI spawn** `FUN_0041e830`:
  - `m_time (+0x1c0) = T_opp − (rand() % 6) × 0.1`.
  - Accel table from the **unjittered** `T_opp` (`FUN_004698b0(ai, *(float*)0x4a05e8)`).
  - Spawn SPAWNPOINT02. The player's table uses the player car time `0x4a06d8`.

`getModVal(t)` (`FUN_00419170`): 0 if `t ≥ 21.95` (`[0x478d00]`), 1 if `t ≤ 9.1` (`[0x478cf8]`). Otherwise linear
interpolation over (time, mod): (21.95,0) (20.16,0.1) (18.06,0.2) (16.31,0.3) (14.49,0.4) (13.53,0.5) (12.65,0.6)
(11.84,0.7) (10.99,0.8) (10.42,0.9) (10.0,0.95) (9.1,1.0). Take the first entry i with `time[i] < t`:
`mod[i] − (mod[i] − mod[i−1]) · (t − time[i]) / (time[i−1] − time[i])`.

Car modifiers are summed into the vehicle's `+0x384..+0x39c` and clamped to [0,1] (`FUN_004688d0`).
Order: car record +0x298→horse_power, +0x2a4→wheel_traction, +0x2a8→suspension, +0x2ac→clutch, +0x29c→gear_low,
+0x2a0→gear_high, +0x294→max_speed (`FUN_004683a0`). Cheat `DAT_004bcf94` adds 1 to each first.

## 11. Gearing model used by AI and player (summary; physics owns the details) [VERIFIED]

- `FUN_004698b0(car, quarterTime)` calls `grabCarStats` `FUN_0046c630` on gVehicleStats `0x4bcf98`.
  cfg/carstats.ini is loaded by `FUN_0046c460`: 5 data rows, row r gets class ET `{17,15,13,10,7}` (`0x46c5d1..0x46c5ed`).
  - Columns: 1,3,5,7,9,11 = Gear0..Gear5 accel; columns 2,4,6,8,10 = spd1..spd5.
  - t is clamped to [7,17] (`[0x47a020]`, `[0x47a028]`).
  - i = first row with `ET[i] ≤ t`. i = 0 copies row 0. Otherwise lerp from row i−1 to row i with
    `f = (ET[i−1] − t)/(ET[i−1] − ET[i])`.
  - Result: accel[0..5] → `+0x150`. The speed columns are copied, then **overwritten** with the constants
    `{10000, 3, 7, 10, 14, 20}` (`0x4698f2..0x469920`). The carstats spd columns have no effect.
- rpm `+0x98` in percent:
  - Throttle `FUN_004693d0`: if the shift timer `+0xa0 > 0` the car coasts instead. Otherwise
    `rpm += accel[gear+1] · dt · throttle`, plus `dt · nitroRate` while nitro is active, clamped to [0,100].
    Reaching 100 sets rpm to 98 (rev limiter).
  - Coast `FUN_004694d0`: `rpm −= 60·dt` (`[0x477e20]`). In neutral rpm < 8 snaps to 10.5. In gear,
    rpm ≥ `|v|·100/gearSpeed[gear]`.
- Gear top speed `FUN_00469810`: `hp·3 + (maxSpeed·0.65 + 0.75)·gearSpeed[gear]` (`[0x479fa8]` 3.0, `[0x479fb0]` 0.65,
  `[0x479788]` 0.75). Gear −1 gives 10000.
- Tach `FUN_004695e0`:
  - `|(|v| − vprev)/(vgear − vprev)|`, clamped to [0,1]. vprev is the previous gear's top speed (gear 1 uses gear 0,
    gear ≥ 2 uses gear−2).
  - Smoothed with up 0.25/s, down 0.5/s.
  - Minimum 0.1 in gear, ×100. In neutral or before green it returns the raw rpm.
- Shift up `FUN_00469160`: allowed while gear ≤ 3, so the top gear is 4 (5 forward gears).
  - From gear ≥ 0 the shift timer += `(2 − clutch) · k`, where k = 0.125 from gear 3 and 0.25 otherwise
    (`[0x479f94]`, `[0x479f90]`).
  - Player shifting at tach < 75 (`cmp 0x4b` @0x4691b9) adds 0.25 s more (`[0x479798]`). The AI never gets this
    penalty.
  - Neutral→1st halves rpm.
- **Nitro**: one shot per race of 2.0 s (`FUN_0046a610`; burn time stays at 2.0 after use; reset by race reset
  `FUN_004230d0` / init `FUN_0046a560`).
  - Player rate = nitro level × 10 (`FUN_004293d0`). In MP the rate is fixed at 10.0.
  - AI rate = 10.0 if location < 2, else `(location − 1)·10` (`FUN_00401370`).
- **Breakdown** (`FUN_0041d3a0` + car heartbeat `FUN_00408850`):
  - Checked only when the countdown is fully 0 (2 s after green), the car is not finished or broken, and the type is
    not 1, 3, 4 or 5. Runs once per second while car damage `+0x50 ≤ 90`.
  - For each installed part (stride 0x50, category u16 +0x20), N = 100 by default:
    - category 1: never blows.
    - category 0 (engine) slots ENGINE_00/01/02: `N = 100 − trunc(mix·60)`; severity `1 − trunc(mix·−5)`.
    - category 2 (chassis): CHASSIS_03 has `N = 100 − trunc(tire·30)`; every chassis slot adds `trunc(shock·−30)`.
  - It blows if `rand() % N == 1`. Damage level `FUN_0045e170(part, (rand() & 1) + severity)`.
  - On a blow: `+0x2e4 = 1`, sound 14 `Engine_Damage.wav`, input bit 7, log "Car just broke down!". After 6.0 s
    (`[0x477e08]`) `FUN_00423080(5)` runs. The stats screen shows `stats_blow_part`.
  - Here tire, mix and shock are the tweak values (§12).

## 12. Last-minute tweaks [VERIFIED]

Menu `FUN_0043ffb0` / sliders `0x43f800`, `0x43faa0`. Three sliders in [0,1] are stored on the car stats object:
`+0x78` (slider 1, Tire Pressure), `+0x80` (slider 2, Fuel Mixture), `+0x88` (slider 3, Shocks). Slider 3 is enabled
only if the CHASSIS_06 part is `C_Shocks_02`. The sliders show only if car `+0x70 ≠ 0`.
[INFERENCE] The slider order maps to the names in manual order.
- Performance:
  - horse_power = clamp01(Σpart.hp(+0x78) · (1 + 0.1·mix)) — `FUN_00406450`.
  - wheel_traction = clamp01(Σpart(+0x84) · (1 + 0.1·tire)) — `FUN_00406700`.
  - suspension = clamp01(Σpart(+0x88) · (1 + 0.1·shock)) — `FUN_00406810`.
  - `[0x477dc8]` = 0.1. Each tweak adds at most +10 %.
- Wear: the higher part-blow odds in §11 (mix → engine, tire → CHASSIS_03, shock → all chassis).

## 13. Opponent AI brain (`FUN_00401dc0`, called every frame via `FUN_00401340`) [VERIFIED]

Replay (`0x4a04ec ≠ 0`) replays recorded input bits instead. Live:
1. If finished or race over: throttle off, handbrake, `gear = −1`, record bit 1.
2. Throttle 1.0 every frame (`FUN_004693d0(ai, 1.0)`); it revs during the countdown too.
3. Before green: handbrake on, brake lights, return.
4. At green: brake lights off. The first frame with `gear ≥ 0` launches if rpm > 20.0 (`[0x477290]`);
   `launched = 1` either way.
5. **m_time ≥ 10.0** (`[0x476d90]`):
   - Nitro when `gear > 1` (3rd+), has nitro, not active, burn < 2.0, and (type 5 or location > 1).
   - Shift up when tach > 78.0 (`[0x477280]` float).
6. **m_time < 10.0** (`m_time < 10` assert @0x4021ab, "Invalid race time for a sooper car.", line 0x15f):
   - Shift up if `gear < 1`. From neutral this reaches 1st; the threshold check below can shift again in the same frame.
   - Nitro when `gear > 3` (5th), same conditions as above.
   - Shift when tach > `clamp(trunc(95 − (10 − m_time)·30), 65, 95)` (`[0x477278]`, `[0x477270]`, clamps @0x4021d6).
     Example: 9.5 s → 80, 9.0 s → 65. m_time is float32, so 9.9 → 91, not 92.
7. No steering, no lane check, no reaction-time model and no randomness beyond the spawn jitter. The ET comes from
   the accel table for `T_opp`, the shift points and nitro. It does not follow a target speed curve.

## 14. RNG [VERIFIED]

MSVCRT `rand` (IAT 0x476884) / `srand` (0x4768c4) / `time` (0x4768c8). The CRT algorithm is
`x = x·214013 + 2531011; return (x >> 16) & 0x7fff` (standard MSVCRT; the code was not read).
- Seeded once: `srand(time(NULL))` @0x46e018 in game init `FUN_0046de10`. Initial seed before that: 1 (CRT).
- Race-relevant call sites (call instruction):
  - `0x41e8ab` AI time jitter.
  - `0x418525` two discarded rands in drag event start.
  - `0x4187a5` drag opponent T; then nitro rand.
  - `0x418a88..0x418f63` random opponent car.
  - `0x440a7e` quick race location and time.
  - `0x4089e5` / `0x408a9b` part blow roll / severity.
  - `0x429f2a` player car init `rand()%3` (sound variant [INFERENCE]).
- Others (non-race): `0x406078` car stats init; `0x407d97`; `0x453c39`/`0x454bba`/`0x454d60` Racers menu;
  `0x45aba9..0x45ac70`, `0x45cf4f..0x45d50d`, `0x45e153`, `0x462484`, `0x46298f..0x462b46` shopper/calendar/profile.
  These are owned by GameRE.

## 15. Replay / demo (brief)

Inputs are bit-recorded per car (`FUN_00467250` bit ids 0..12: 0 throttle, 1 handbrake, 2/3 steer, 4 shift up,
5 shift down, 6 cam, 7 breakdown, 8 nitro, 9 launch sound, 10..12 handbrake skid sounds) and stamped with ET.
The replay (`0x4a04ec = 1`) re-simulates from those bits. `cpDemoMaker` (`0x40d0xx`, cpDemoMaker.cpp) also
records node transforms (`FUN_0040d8f0`, rate 10.0). The "m_maxTime <= time" assert is there.

## UNKNOWN

- Which code writes "FINISH" into a car's contact list (see levels.md).
- The lane-plane sign convention relative to the opponent lane.
- MP remote skid marks: the remote car's skid flag travels in the net record; the port's net state has no skid bit.
- Player car quarter time `0x4a06d8` derivation (`FUN_00408b20`; GameRE/physics).
- `cpPhyJeep` internals: launch wheelspin `FUN_0046a7d0` sets `(3 − 2·traction − suspension)·100`, the launch nudge
  in `FUN_00469930`, and `+0xa0` decay.
- Exact enum names for raceType 0/1/4..7. Only `RACE_MULTIPLAYER` (3) appears as a string.
