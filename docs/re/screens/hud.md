# In-race HUD (not a cpMenu screen)

The race HUD is 3D: textured quads (CMX models and a 256-quad letter pool) rendered with their own camera after
the world. Race logic that drives it (countdown, result states, ET, speed smoothing) is in `race.md` §4–§8 and
`physics.md`; this file covers layout, rendering, formats, timings and sounds. Loading screen: `loading.md`.

## 1. Objects and functions

Race object `g_RaceGame` (0x4bd0ac) (`cpRace`): `+0x38` HUD logic (methods below take `race+0x38`), `+0x64` HUD renderer
(`hudR`), `+0x310` player car, `+0x318` opponent car (0 = none), `+0x298` started (green), `+0x29c` finished,
`+0x278` race clock, `+0x268` green time, `+0x288` post-race timer, `+0x32c` result state, `+0x100` HUD enabled.

| address | role |
|---|---|
| 00414650 | hudR init: camera, 3 scenes, 256 LETTER.CMX nodes, glyph/digit/LED textures |
| 004135f0 | load the HUD CMX models (§3) |
| 00427f10 | race start: initial visibility (§3), reset needle/speed state |
| 00428030 | replay start (from Race_RestartForReplay (0x4230d0)): hide needle, fade, results, icons, cluster, countdown |
| 0041cca0 | race frame: after the world, if `race+0x100`: Hud_Update (0x426dc0) (update) then Hud_Render (0x413970) (render); then cpFont3D::hideAll (0x413a60) (hide all letters, pool count = 0) |
| 00426dc0 | per-frame HUD update (§4) |
| 00427820 | countdown lights (§5) |
| 00427c00 | WIN / LOSE / QUALIFIED / DQ banners (§6) |
| 00427e50 / 00427df0 | loading fade-out (§7) |
| 00427740 / 004277e0 / 00427800 | exit dialog (§8) |
| 00427b60 / 00414280 | boost LEDs |
| 00414470 | gear digit |
| 00413a90 / 00413da0 / 00414010 | cpFont3D printf variants (§2) |
| 00414960 / 00414b30 | sun lens flare (§9) |
| 00420ae0 | developer stats overlay (§2) |

## 2. Projection and text

### HUD camera (00414650, 00413970)

- Camera: plain `cpCamera`, location (0, 0, −0.7), identity rotation (re-set every render), default
  `srCamera` projection: perspective, **vertical FOV 60°**, aspect 4/3, near 0.1, far 1000 (dx.dll
  `srCamera::srCamera` 1000f220 → `setFOV(π/180·60, 4/3)`). Left-handed, +Y up, looking along +Z (cmx.md).
- Three scenes rendered in order, each followed by `flushRenderers`: `hudR+0xc` (models), `hudR+8` (letters +
  HUD_Disqualified), `hudR+0x10` (HUD_ESCAPE, HUD_BlackFade). Later scenes draw over earlier ones. Every HUD
  node has z-buffer disabled (Hud_LoadNoZBufferModel (0x415410) / `disableZBuffer`).
- Every HUD model is loaded with world location (0, 0, 7.6) (`0x40f33333`, disassembly Hud_LoadCmxModels+0x22 0x413612), so model
  geometry lies at depth `D = 8.3 + z_model`.
- Screen mapping (800x600 virtual; scales with the back buffer):
  `s = 300 / (D · tan 30°)`, `px = 400 + X·s`, `py = 300 − Y·s`. At D = 8.3: s = 62.60 px/unit. Check: the
  full-screen fade quad (±6.423, ±4.783) maps to (−2,1)–(802,599).

### cpFont3D (letter pool, `hudR+0x14` 256 × LETTER.CMX, `hudR+0x414` used count)

LETTER.CMX is a square quad ±0.197 (0.394 units). Each printed character takes the next pool node, sets its
texture and world location, unhides it. Grid coordinates `(col,row)`; advance +1.0 col per character (space
advances without a node; CR/LF skipped). Character textures `menu\Font\HotRod01\0%u.tga` for u = 44..59 and
63..90 (`,` – `;` and `?` – `Z` → `044.tga` … `090.tga`; lower case, `!"#$%&'()*+<=>[\]` etc. have none), stored by
code at `hudR+0x418+4·c`; characters without a texture are skipped without advancing. Glyphs (7–32 px wide,
32 tall) are stretched onto the square quad [INFERENCE from the quad geometry].

| function | X | Y | Z (world) | glyph source | callers |
|---|---|---|---|---|---|
| 00413a90 | (col−20)·0.31 | (row−10)·(−0.45) | 8.5 | font glyphs, string upper-cased (`_strupr`) | dev overlay only |
| 00413da0 | (col−20)·0.31 | (row−10)·(−0.43) | 13.5 | font glyphs, as given | car labels |
| 00414010 | (col−20)·0.31 + 4.0 | (row−10)·(−0.43) − 4.25 | 9.0 | `images\N.tga` digits (`hudR+0x84c`), `'.'` → `images\period.tga`; every char indexes `c−'0'` (no space handling) | ET, speed |
| 00414280 | same as 00414010 | same | 11.5 | `HUD_Boost_LED_ON/OFF.tga` | boost LEDs |
| 00414470 | same as 00414010 | same | 9.0 | `images\N.tga`, N = arg (arg > 5 → 0) (`hudR+0x878`) | gear |

The location is the quad centre. Constants: 20 `[0x477290]`, 0.31 `k_HudConst0_31 [0x477e78]`, 10 `[0x476d90]`,
−0.45 `k_HudConstNeg0_45 [0x477e80]`, −0.43 `k_HudConstNeg0_43 [0x477e88]`, 4.25 f `k_HudConst4_25f [0x477e90]`, −4.0 f `k_HudConstNeg4f [0x477e94]`, 9.0 f `k_HudFloat9 [0x488a60]`, advance
1.0 f `[0x476da0]`.

Pixel sizes: Z 9.0 (D 9.7): quad 21.1 px, advance 16.6 px; Z 11.5 (D 12.2): 16.8 / 13.2; Z 13.5 (D 14.2):
14.4 / 11.3; Z 8.5 (D 9.2): 22.3 / 17.5.

Digit art: `images\0.tga`…`9.tga`, `Period.tga`, 26x26 RGBA. `images\HUD_Countdown_01..08.tga` and
`images\escape_1..4.jpg` are loaded (00415890, 004154b0) but not present in the data and never drawn.

## 3. HUD models (004135f0)

Pixel rects at 800x600 computed with §2 from the CMX geometry (`cmxdump --obj`).

| hudR+ | file | texture (size) | screen rect | load / race-start state | shown when |
|---|---|---|---|---|---|
| 0x8f0 | HUD_Cluster.cmx | HUD_CLUSTER.TGA (638x317) | (359.5,383.0)–(802.2,603.3) | visible | always (hidden in replay) |
| 0x8c4 | HUD_Tach_Needle.CMX | TACH_NEEDLE.JPG | pivot (714.2,514.6); bbox at v=0 (660,497)–(737,553) | visible | always (§4) |
| 0x8e8 | HUD_player.cmx | HUD_CAR_1.TGA (180x116) | (657.9,7.3)–(770.6,79.9) | visible | always |
| 0x8ec | HUD_opponent.cmx | HUD_CAR_1.TGA | (29.4,7.3)–(142.1,79.9) | visible | always (also with no opponent) |
| 0x8f4 | HUD_Countdown.cmx | HUD_COUNTDOWN_LIGHTS.TGA (246x475) | rest (338.4,0.2)–(461.6,238.1) | visible | §5 |
| 0x8f8..0x908 | HUD_Lights_01..05.cmx | HUD_YELLOWGLOW / GREENGLOW / REDGLOW.TGA (105x105) | 01 (338,0)–(462,66); 02 y 43–109; 03 y 86–152; 04 (338,132)–(462,198); 05 (338,175)–(462,241) | hidden | §5 |
| 0x90c..0x920 | HUD_Countdown_R, HUD_Lights_01_R..05_R | same | x 5.7–128.9, same y | hidden | replay countdown |
| 0x8cc | HUD_WIN.CMX | HUD_WIN.JPG (256x128) | (240.8,120.9)–(561.3,281.2) | hidden | §6 |
| 0x8d4 | HUD_You_Qualified.CMX | HUD_YOUQUALIFY.JPG | (240.8,120.9)–(561.3,281.2) | hidden | §6 |
| 0x8d0 | HUD_LOSE.CMX | HUD_LOSE.JPG | (320.9,161.0)–(481.2,241.1) | hidden | §6 |
| 0x8e0 | HUD_Disqualified.CMX (scene +8) | HUD_DISQUALIFIED.TGA (400x100) | (272.1,165.8)–(530.1,230.3) | hidden | §6, DQ at start (race.md §5) |
| 0x8c0 | HUD_ESCAPE.CMX (scene +0x10) | HUD_ESCAPE.JPG "EXIT TO MENU? Press Y or N" | (320.9,161.0)–(481.2,241.1) | hidden | §8 |
| 0x8c8 | HUD_BlackFade_01.cmx (scene +0x10) | HUD_LOADINGFADE_01.TGA (800x600, the loading picture) | full screen | visible, anim t 0.1 | §7 |
| 0x8bc | HUD_Replay_01.CMX | HUD_REPLAY.TGA (128x128) | (361.0,6.4)–(441.1,86.6) | hidden | in replay (`g_ReplayPlayback (0x4a04ec) != 0`) |
| 0x8e4 | HUD_cover_shot.CMX | COVER_GRAPHIC.JPG | (275.9,138.4)–(526.3,263.6) | hidden | shown when `race+0xc > 1` (Race_UpdateFrame (0x41d3a0)), hidden when `race+0xc == 1` (Camera_UpdateFlyover (0x41c330); also clears `race+0x100`, HUD off). Meaning of `race+0xc` UNKNOWN |
| 0x8b8 | HUD_RACE.CMX (POSITION / TIME / LAP labels) | HUD_LABEL_*.TGA (missing) | — | hidden | never shown (unused) |

Hud_RestartRace (0x427f10) (race start): show needle, fade, player/opponent boxes, cluster, countdown; hide WIN, LOSE,
QUALIFIED, lights 01–05, ESCAPE, cover shot, DQ; unpause (`race+0x34 = 0`).

Opaque textures (JPG) have no alpha: WIN/LOSE/QUALIFIED/ESCAPE are solid rectangles. All meshes use alpha blending
(SRC_ALPHA/INV_SRC_ALPHA, cmx shader word).

## 4. Per-frame HUD (00426dc0)

All text below is drawn only when not in replay (`g_ReplayPlayback (0x4a04ec) == 0`).

### Car labels (00413da0, Z 13.5)

| race type | text | grid | screen centre of first glyph |
|---|---|---|---|
| MP (3), client | "YOUR CAR" / "OPPONENT" | (−11.15,−7.45) / (44.05,−7.45) | (46.6,25.4) / (672.8,25.4) |
| MP (3), host | "YOUR CAR" / "OPPONENT" | (44.05,−7.45) / (−11.15,−7.45) | right / left |
| other | "YOUR CAR" | (44.05,−7.45) | (672.8,25.4) |
| other, opponent exists | "OPPONENT" | (−11.15,−7.45) | (46.6,25.4) |

The labels sit in the top band of the HUD_CAR_1 boxes (§3). The host car is always the right-hand box.

### Elapsed times (00414010, Z 9.0, `"%4.2f"` s_FmtElapsedTime @0x489c0c, `"0.00"` s_ZeroTime @0x489c04)

Positions: right box (24.0,−10.5) → first glyph centre (680.7,55.5); left box (−13.8,−10.5) → (53.0,55.5).
Advance 16.6 px; e.g. `"9.87"` spans centres 680.7–730.5.

| race type | right box | left box |
|---|---|---|
| MP host | local time `race+0x2c8` | remote time `race+0x2d0` |
| MP client | remote `+0x2d0` | local `+0x2c8` |
| other | player: `g_PlayerET` (0x4a07d0) (stored ET) if > 0, else live ET `clock−green` while started and not finished, else `"0.00"` | opponent (only if `race+0x318`): `g_OpponentET` (0x4a07cc) if > 0; else live ET while started and not finished; after the player finished in race type 0, live while the opponent (`car+0x2dc == 0`) is still running; else `"0.00"` |

MP value rule (each time t): t ≤ 0 → live ET if started and not finished, else `"0.00"`; t > 30.0 → shown as
`30.00`; else `"%4.2f"` of t.

### Speedometer (Z 9.0)

`"%05.1f"` s_FmtHudSpeed @0x489bfc of the speedo display × 1.8 (race.md §8: held / smoothed / needle-creep rule) at grid (16.4,12.0) → first glyph centre (554.5,573.7),
5 glyphs to (620.9,573.7): inside the black window above "MPH" on the cluster. The same value feeds top speed
(cpGameStats::updateTopSpeed (0x417a90)).

### Gear (00414470, Z 9.0)

`images\<gear+1>.tga` (gear = car+0x14c; values outside 0..5 → `0.tga`) at grid (29.45,5.2) → centre (771.2,417.1),
21.1 px: the small window at the top-right of the cluster.

### Boost LEDs (00427b60 → 00414280, Z 11.5)

Only if the car has nitro (`car+0x190`). 10 quads at grid (6.15+i, 15.5), i = 0..9 → centres
(387.5 + 13.2·i, 581.7), 16.8 px, inside the BOOST bar. `lit = trunc((max((2.0 − burn)·49.95, 0.01) + 4.0)·0.1)`
with `burn = car+0x188` (seconds of nitro used, max 2.0 race.md §5) — 10 lit when unused, 0 when burnt out.
LEDs `i < lit` use `HUD_Boost_LED_ON.tga`, the rest `HUD_Boost_LED_OFF.tga` (21x21). `HUD_Boost_Dial_01`,
`_Indicator_01`, `_Needle_01` are unused.

### Tach needle (`hudR+0x8c4`)

Animation time = needle value v (0..100, race.md §8: Car_UpdateTach (0x4695e0), top-gear creep +3·dt up to 95), set every
frame. The CMX has 101 rotation keys (t = 0..100), pivot (5.0193,−3.4276) → screen (714.2,514.6). Key angles
(rotation about the view axis): 35.0° − 2.4756°·t, linear. In screen terms the needle points at
**215.0° − 2.4756°·v** (counter-clockwise from screen-right, y up): v = 0 → the "0" mark (bottom-left),
v = 100 → −32.6° (just past "70", bottom-right). Total sweep 247.6° clockwise. Needle length ≈ 1.05 units = 66 px
(tip (4.158,−4.031) → (661,552) at v = 0).

### Other per-frame calls

Results banners (Hud_ShowResultBanner (0x427c00)(result state)) only when `race+0x29c` (finished), race type ≠ 1 and ≠ 3, not replay.
Fade advance (00427e50). Hud_UpdateResultTimer (0x427ed0) only counts a timer `+0x48` to 0.5 s in result state 3 and resets it (no
visible effect).

## 5. Countdown tree (00427820, called from Race_UpdateFrame (0x41d3a0) with 180 − 30·countdownLeft)

Timeline and sounds: race.md §4 (frames e = 30/s; amber 1 at e 27 sound 10, amber 2 at 58 sound 9, amber 3 at 89
sound 8, green at 120 sound 11, all play-if-idle; red light 05 shown from e 27 if result state 4).

Tree motion (HUD_Countdown mesh vertex keys; quad 1.968 × 3.8 units, x ±0.984 → 123 px wide, 238 px tall):

| anim t | top edge Y (world) | screen top |
|---|---|---|
| 0 | 8.509 | −233 (off-screen) |
| 2, 4, 6, 8, 10, 12, 14 | 7.769, 7.056, 6.396, 5.815, 5.340, 4.997, 4.813 | |
| 16..30 | 4.789 | 0.2 (rest) |
| 32, 34, 36, 38, 40, 42, 44 | 4.860, 5.073, 5.429, 5.927, 6.567, 7.349, 8.273 | |
| 46..60 | 8.789 | off-screen |

Intro: e ∈ [0,27) → t = e·0.5556 (0 → 15, slides down in 0.9 s). Outro: e ∈ [151,180) → t = (e−151)·0.5556 + 30
(30 → 46, slides up in 0.97 s). Between, t stays at 15 (rest). Lights are separate static quads (§3) shown/hidden
by the code; at e ≥ 151 all lights hide, at e ≥ 180 the tree hides.

## 6. Result banners (00427c00, state from `race+0x32c`)

| state | banner | when | duration |
|---|---|---|---|
| 1 (won / qualified) | HUD_WIN, or HUD_You_Qualified in race type 6; hides LOSE | immediately | 1.5 s (`+0x58`, decremented by frame dt) |
| 2 (lost) | HUD_LOSE; hides WIN/QUALIFIED | once post-race timer `race+0x288` ≤ 2.0 | 1.5 s |
| 3, 4 (DQ / red light) | HUD_Disqualified | post-race timer ≤ 2.0 | 1.5 s |

Latched once per race (`+0x50`). Win/lose sounds 7/6 are played by the race code (race.md §6). No banners in
MP; the lobby shows the winner instead (multiplayer.md).

## 7. Loading fade-out (HUD_BlackFade_01, 00427e50)

At race start the full-screen quad textured with the loading picture (`images\HUD_LOADINGFADE_01.TGA`, same art
as `menu\loading\loading.jpg`) is visible. Every frame `+0x40 += dt·30`; animation time = `+0x40`; when it reaches
the animation length (60) the quad hides (00427df0). Material opacity keys: 1.0 at t 0–20 (t 30 has no key),
0.667 at 40, 0.333 at 50, 0 at 60. The t 30 key has no material fields and is not a sample: opacity runs linearly
20 → 40 (1 → 0.667), then 0.667 → 0 over 40 → 60. Confirmed by the race-start video (runs/qr01/run.mkv, t 4.4–6.0 s:
slow fade then a faster one). In the original the first race frames carry the load hitch as a large dt, so the
opaque hold (t 0–20, 0.67 s) is usually not seen; with a fixed dt the port shows it.

## 8. Exit dialog (Race_HandleMiscKeys (0x420dc0) input, 00427740)

- Escape binding (option 0x21, default Esc) pressed, not MP (race type ≠ 3), `race+0x35 == 0`, `race+0x6c == 0`:
  toggle pause `race+0x34`; when paused show HUD_ESCAPE (004277e0, `race+0x2c = 1`), else hide it.
- While paused (Race_UpdateScene (0x41cca0) → 00427740): `Y` (DIK 0x15) → hide dialog, `+0x30 = 1`, unpause,
  `race+0x328 = 1` (race ends → Race_ProcessResults (0x423160) → menus). `N` (DIK 0x31) → hide dialog, unpause.
- No sound.

Other race keys (Race_HandleMiscKeys (0x420dc0)): Switch Cam (option 0x1a) cycles the camera `(+0x254+1) % 5` (not in replay);
Slo-Motion (option 0x19) in replay → bullet time (§10); ScreenShot (0x22) → cpScreenShot::takeScreenShot (0x467900); option 0x18 (default
P) toggles `race+0x2c` only with the developer flag `g_DevFlag` (0x4bd0c0).

## 9. Sun lens flare (00414960 at load, 00414b30 per frame from cpHarleyCam::update (0x41a510))

Only if the level has a node named `SUN` (`hudR+0x938`). Five flare models in the **world** scene
(`race+0x330`): Lens_Flare_04, _03, _02, _02, _01 (`hudR+0x93c..0x94c`). Each frame: `d` = unit vector camera→sun,
`f` = camera forward. Visible when a physics ray camera→sun is unobstructed for ≥ 10 units and `dot(d,f) ≥ 0.5`.
Placement: `0x94c` at `cam + 40·d`; `P = cam + 7.5·f`; `e` = unit(sun − P); `0x93c` at `P − 5.5·e`, `0x940` at
`P − 1·e`, `0x944` at `P + 0.5·e`, `0x948` at `P + 6·e`; all take the camera rotation; animation time of all five
= `dot(d,f)·20 − 10`. Hidden otherwise.

Never active in the shipped game: no LVL has a node named exactly `SUN` (only `*.CMX_SUN_LIGHT` lights) and
Lens_Flare_01..04.cmx are absent from resource.rod, so `hudR+0x938` stays 0. The port draws no lens flare.

## 10. Sounds

| id | when | where |
|---|---|---|
| 10, 9, 8 (Start_3, Start_2, Start_1) | amber lights 1, 2, 3 | 00427820 |
| 11 Start_GO | green | 00427820 |
| 5 Revs | first race frame | race.md |
| 6 / 7 | lose / win | race.md |
| 0x10 bullet_time_enter | Slo-Motion pressed in replay while bullet time is off: timer `+0x120 = 6.0`, scale 1.0 | Race_ToggleBulletTime (0x424aa0) |
| 0x12 bullet_time_exit | Slo-Motion pressed while timer > 1.0 (timer = 1.0); also each frame with timer ≤ 1.0 if its slot is idle | Race_ToggleBulletTime (0x424aa0), Race_UpdateBulletTime (0x424b20) |
| 0x11 bullet_time_inside | each frame with 1.0 < timer ≤ 5.0 if its slot is idle | Race_UpdateBulletTime (0x424b20) |

Bullet time (Race_UpdateBulletTime (0x424b20), replay): timer −= dt; crossing below 1.01 from above clamps it to 1.01. Time scale
divisor: timer > 5 → `max((1 − (timer−5)·0.5)·3, 1)` (1.5 → 3); 1 < timer ≤ 5 → dt × 1/3; timer ≤ 1 →
`max(timer·1.5, 1)`. Total 6 s real time.

## 11. Developer overlay (00420ae0)

When `race+0x14` (dev flag): `"FPS %.1f"`, `"TRI OUT %.1f"`, `"TRI SORT %.1f"` (strings s_FmtFps 0x4899e8/d8/c4) with
00413a90 at grid (0,5), (0,6), (0,7) → first glyph centres (49.8,172.9), (49.8,198.4), (49.8,223.8). Not shown
in retail play.

## 12. UNKNOWN

- (Resolved: HUD letter quads vs the D3D8 trace `frame_race.txt` HUD pass from line ~5540840: "YOUR CAR" 7 quads,
  ET "0.00" + speed "000.0" 9 quads (5 draws, one 20-vertex batch), gear 1 quad (own texture, cpFont3D::printGear (0x414470)) = 17
  letter quads, the same 17 as the port's RenderDoc frame. The 22 vs ~18 draw difference is batching and a
  different moment (test track: no OPPONENT text, no boost LEDs in both), not an extra element.)
- (Resolved: the countdown lights are cumulative. Hud_UpdateCountdownLights (0x427820) only un-hides amber 1..3 / green (latch flags
  `+0x68..+0x74`) at e = 27/58/89/120 and hides them all together at e ≥ 151 (`k_CountdownThresh151 [0x4797e8]`), the tree at 180;
  reference race_tree_quick shows all three ambers lit.)

- (Resolved by the D3D8 trace `analysis/reference/apitrace/frame_race.md` @5540916 and the race reference frames:
  the needle is drawn after the cluster quads, **unblended** (ALPHABLENDENABLE FALSE, alpha test ≥ 1, fog on) even
  though its srShader says SRC_ALPHA/ONE (0x80c533, the only alpha-tested SRC_ALPHA/ONE material in the data);
  the port maps that combination to AlphaTest (scene/model.cpp mapShader) and draws the cluster in its own pass first.)
- Exact UV/aspect handling of LETTER.CMX glyphs (stretch to square assumed).
- `race+0xc` modes that show the cover-shot graphic.
- Race reference screenshots now exist (race_tree_*, race_in_progress_*, docs/FIDELITY.md); the cluster, tree, timer
  boxes and gauges match the computed positions within a few pixels.
