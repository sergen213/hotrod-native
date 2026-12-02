# Wine reference harness (original HotRod.exe as ground truth)

Runs the **original** game, installed by its **own InstallShield setup**, under Wine 11 + DXVK in a private,
invisible kwin_wayland/Xwayland compositor, drives it with a Win32 input helper, and records screenshots,
videos, timings and Direct3D 8 call traces. Nothing is shown on the user's desktop.

Scripts: `tools/wine-reference/` (committed). Outputs: `analysis/reference/` (gitignored: prefix, screenshots,
videos, traces, saves). Committed numbers: `tests/data/re/reference_runs.json`.

## 1. Quick start

```sh
T=tools/wine-reference
$T/kwin.sh start            # private compositor, writes analysis/reference/kwin/display
$T/setup-prefix.sh          # once: prefix + original Setup.exe driven unattended + DXVK + config
$T/run.sh                   # HotRod.exe (title video ~60 s, then main menu)
$T/nav.sh click 200 290     # Quick Race (800x600 virtual menu coordinates)
$T/cap.sh out.png           # screenshot of the game window (1024x768)
python3 $T/drive.py analysis/reference/runs/x --click '200 290'   # scripted quarter mile
$T/run.sh stop; $T/kwin.sh stop
```

| script | purpose |
|---|---|
| `env.sh` | shared env: `WINEPREFIX=analysis/reference/wine`, `DISPLAY` of the private Xwayland, `HR_GAMEDIR`, DXVK path (`~/.config/heroic/tools/dxvk/$(cat latest_dxvk)` = dxvk-3.2), `winemenubuilder.exe=d`; loads a PulseAudio null sink `hr_ref_null` (if missing) and exports `PULSE_SINK=hr_ref_null`, so game audio never reaches the user's speakers (record with `parec -d hr_ref_null.monitor`). PipeWire makes a newly loaded sink the default, so env.sh restores the exact `pactl get-default-sink` value read before loading. Unload when done: `pactl unload-module $(pactl list short modules \| awk '/sink_name=hr_ref_null/{print $1}')` |
| `kwin.sh start\|stop` | `kwin_wayland --virtual --xwayland` 1280x1024, socket `hr-ref-private`, under `dbus-run-session` |
| `setup-prefix.sh` | `wineboot`, runs `_orig/iso/Setup.exe` and clicks through it with `wkey btn`, copies DXVK x32 `d3d8.dll`/`d3d9.dll` to `syswow64`, sets `FULL_SCREEN 0`, `CONTROLLER 0`, WineBus off, `MouseSpeed 0` |
| `run.sh [stop]` | starts the game inside a **Wine virtual desktop** `HotRodRef` (1024x768) with `taskset -c 0-3`. Env: `HR_D3D=dxvk\|wined3d`, `HR_APITRACE=<file.trace>`, `HR_RENDERDOC=<prefix>`, `DXVK_CONFIG` (e.g. `dxvk.maxFrameRate = 30`; DXVK 3.2 has no `DXVK_FRAME_RATE`), `DXVK_HUD`. `stop` = `wineserver -k` for this WINEPREFIX only (never pkill by name: other harness copies may run). Never run two drivers at once in one prefix: each restart kills the other's game |
| `wkey.c` → `analysis/reference/bin/wkey.exe` (`build.sh`, i686-w64-mingw32) | input helper, see §4 |
| `w.sh` | `wine wkey.exe …` |
| `cap.sh <png> [title-regex]` | window screenshot via `ffmpeg -f x11grab -window_id` |
| `nav.sh click\|dclick\|key\|type\|wait\|shot\|mark` | logged navigation; appends every action to `analysis/reference/screens/manifest.tsv` |
| `drive.py` | deterministic race driver (§6) |
| `stockrun.sh <deal> <PROFILE> <dir>` | new profile → buy Rocco deal n → Test Track → `drive.py` |
| `fpsrun.sh <fps> <row> <dir>` | restart with `dxvk.maxFrameRate`, Test Track with the current profile's car |
| `rdc_trigger.py` | qrenderdoc `--python` script that triggers a capture in hooked Vulkan processes (§7) |
| `d3d8_frame_summary.py` | per-draw D3D8 state table from `apitrace dump` output (§7.2) |
| `memlog.c` → `analysis/reference/bin/memlog.exe`, `memlog_csv.py` | live vehicle field log via ReadProcessMemory + CSV/summary (§6.4) |
| `timedrun.sh <fps> <row\|quick> <dir> <runs> <shifts\|tach:x> [brake <ms>]` | low-lag timed Test Track / Quick Race runs with `wkey timed` (§6.5) |
| `airun.sh <fps> <saves> <row> "<pin>" <racer x\|template> <out> <shifts>` | street race vs one racer from a restored profile snapshot (§6.6) |
| `wkey peek <hex> [f\|d\|i]`, `poke <hex> <u32>`, `racerslots` | read / write a HotRod.exe global, racers-screen slot dump (§6.6; every poke is documented) |

## 2. Real install layout and registry (from running the original Setup.exe)

InstallShield 6 (`_orig/iso/Setup.exe`, `setup.inx`, `data1.cab`). Dialog sequence (window title → button):
Welcome `Next` → Licence `Yes` → "System Info" (`Next`) → Select Components (Desktop Shortcut, Start Menu
Shortcuts; destination; disk space shows a negative "Space Available" on a 3 TB disk but continues) `Next` →
Select Program Folder `Next` → copy → "GameSpy Arcade" offer (`No, install GameSpy Arcade later.`, `Next`) →
"Question": install Acrobat Reader 5.05? `No` → "Question": install DirectX 8.1? `No` → Finish
(`No, I will restart my computer later.`, `Finish`). ~390 MB, 693 files.

Install directory: `C:\Program Files (x86)\ValuSoft\Canopy Games\Hot Rod American Street Drag\`

| path (install dir) | files | `_orig/game` symlink name (component name) |
|---|---|---|
| `HotRod.exe`, `Cine*.dll`, `CAL3D.dll`, `cpD3D8.dll`, `cpmemory.dll`, `dx.dll`, `devil.dll`, `ilu.dll`, `Cine_zlibdll.dll`, `MSVC*.DLL`, `resource.rod`, `gamespy.ico`, `Hot Rod manual.pdf` | 20 | (root), `Manual/` |
| `cfg/gameoptions.ini`, `cfg/cars/Car01..20.ini, CarB/I/R/S.ini` | 1 + 24 | **`configs/`** |
| `Images/` (CANDYCOAT_*.tga/.TGA/.JPG) | 187 | **`Candycoats/`** |
| `paintshop/<CMX>/` (ALIEN, BRAIN, CARA_01..CART_01, REPTO, SHEBEAST) | 25 dirs | **`Paint_Shop/`** |
| `menu/magazine/magazine_01..10.tga` | 10 | **`covers/menu/magazine`** |
| `covers/` (empty), `screenshots/` (empty, created) | 0 | — |
| `ogg/` (15 music/voice OGGs), `videos/title.avi`, `web/` (hotrod.html + 3 gif), `modding/` (Car_Guide.pdf, Decal_Modding.pdf, Car_Texture_Templates/) | | same |
| `C:\windows\syswow64\MPG4C32.DLL` (MS MPEG-4 v1/2/3 VfW codec for title.avi) | | `MPEG4_Codec/` |

**The install dir is an overlay of `resource.rod` with the same virtual paths**: HotRod.exe opens
`cfg/gameoptions.ini`, `cfg\cars\*.ini`, `images\CandyCoat_…`, `menu\magazine\magazine_%02i.tga`,
`videos\title.avi`, `ScreenShots\shot%04d.bmp` (strings in `analysis/decomp/HotRod/strings.tsv`). The
`_orig/game` component names (`configs`, `Candycoats`, `Paint_Shop`, `covers`) do **not** match these paths.
Files the game writes into the install dir: `SETTINGS.CFG` (384 B, created at first start), `PlayerProfileNN.cfg`,
`ProfileMaster.cfg` (8 B, written when a 2nd profile exists / Save Profile), `HiScores.cfg`.

Registry written by setup (32-bit view, `HKLM\Software\Wow6432Node\…` under Wine):
- `HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\HotRod.exe`: `@` = `<dir>\HotRod.exe`, `Path` = `<dir>`
- `HKLM\Software\Canopy Games\Hot Rod American Street Drag\1.00.000` (empty key)
- `HKLM\Software\Microsoft\DirectPlay\Applications\HotRod`: `GUID={4de1b25b-baf0-42f6-aac5-71405827e671}`, `FILE=HotRod.exe`, `PATH`/`CURRENTDIRECTORY=<dir>`, `COMMANDLINE=""`, `DWFLAGS=0`
- `HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\{003E4AFB-085E-4599-B53E-A15736948F2A}`: `DisplayName=Hot Rod American Street Drag`, `LogFile=…\InstallShield Installation Information\{003E4AFB-…}\setup.ilg`
- `HKLM\Software\Microsoft\Windows NT\CurrentVersion\Drivers32`: `VIDC.MP42`, `VIDC.MP43`, `VIDC.MPG4` = `mpg4c32.dll`
- Start menu `ValuSoft\Canopy Games\`: Hot Rod American Street Drag, Hot Rod Manual, Hot Rod on the Web, Play Hot Rod Online with GameSpy Arcade (.url), Uninstall; desktop shortcut.
- The game itself writes **no registry keys** (diff of user.reg/system.reg after play: none). All settings are in the files above.

## 3. Running it: problems found and their config fixes (no exe patch)

| symptom | cause | fix |
|---|---|---|
| window is 1024x768, 3D drawn in the top-left 800x600, rest of the window unchanged (brown) | `CreateWindowExA` uses a fixed 0x400x0x300 client rect (HotRod 0x46f6xx, cpGameApp ctor 0046ec70); menus are stretched to the full client area, the 3D viewport uses `RES_WIDTH/HEIGHT` 800x600 | none needed: `cap.sh` crops nothing; analysis crops `800x600+0+0` for 3D frames |
| game freezes whenever another Wine process exits | the message loop App_MessageLoop (0x46e790) calls `WaitMessage` while `app+0x30` (active) is 0; `WM_ACTIVATEAPP(0)` clears it when `app+0x32` (fullscreen flag, set via vtable slot 0x24) is set. Under plain Xwayland the game kept being deactivated | run inside a **Wine virtual desktop** (`explorer /desktop=HotRodRef,1024x768`); `wkey.exe` attaches to that desktop (`OpenDesktopA`+`SetThreadDesktop`) |
| W (accelerate) ignored, F3/Esc work | Wine exposed a USB keyboard (VID_3434 PID_0522) as a DirectInput joystick and `CONTROLLER -1` auto-selects it | `CONTROLLER 0` in `cfg/gameoptions.ini`; WineBus `DisableHidraw=1`, `DisableInput=1`, `Enable SDL=0` |
| game cursor lands in the wrong place | the game reads relative DirectInput mouse deltas ×2, Wine applies pointer acceleration and stops deltas at the screen edge | `HKCU\Control Panel\Mouse\MouseSpeed=0`, relative steps ≤ 5 mickeys, homing into the cursor clamp (§4) |
| `FULL_SCREEN 1` | — | `FULL_SCREEN 0` (windowed; DXVK reports `Windowed: true`, back buffer X8R8G8B8 + D16 although `RES_DEPTH 16`) |
| many cores | not observed to crash; `taskset -c 0-3` kept anyway | — |
| GameSpy / network | no effect on single player; Multiplayer → host → Next returned to the main menu | — |
| winemenubuilder wrote `.desktop` files into the real `~/.local/share/applications` during setup | — | `winemenubuilder.exe=d` (env + DllOverrides); entries were removed |

No crash was seen in ~2 h of play (DXVK 3.2, Wine 11.23, RADV/radeonsi RX 7900 XTX).
Title video `videos\title.avi` (ValuSoft logo → Hot Rod montage → logo, ~60 s, MPEG-4 v3 via MPG4C32.DLL) plays at
every start; with the file renamed away the game shows the splash `menu\splash\splash.jpg` instead and goes to the
main menu (used to make traced sessions shorter).

**Frame rate**: uncapped, DXVK reports **~1200 fps** in a race (DXVK_HUD=fps). All runs below are uncapped unless
stated. `DXVK_FRAME_RATE=30/60` limits it (§6.3).

## 4. Input helper `wkey.exe`

Built with `i686-w64-mingw32-gcc`; runs with `wine` in the same prefix/DISPLAY. XTEST/xdotool input does not reach
Wine windows. Keys are `SendInput` with VK + scancode (`KEYEVENTF_SCANCODE`) — **arguments are Windows VK codes**
(57=W, 45=E, 51=Q, 42=B, 20=Space, 1B=Esc, 72=F3, 0D=Enter, 59=Y, 4E=N), not DIK codes. `type` sends VK
presses (the game reads DirectInput; unicode `SendInput` produced garbage in the name field).

Mouse (`vclick x y`, `vdclick x y`, 800x600 virtual coords): the menu cursor is the game's own sprite driven by
relative DirectInput deltas ×2, clamped to [0,767]x[0,583] (docs/re/ui.md). The helper centres the OS cursor,
pushes the game cursor into its bottom-right clamp with +450/+350 mickeys, then moves by ((x−767)/2, (y−583)/2) in
5-mickey steps (≤ Wine's `MouseThreshold1`, so no acceleration). Measured error ≈ +5 px (cursor tip). Clicks hold
the button 70 ms (`WKEY_HOLD` to change). `serve` mode reads commands from stdin (used by `drive.py`, ~1 frame
latency). `list`/`children`/`btn`/`settext` drive the installer dialogs.

## 5. Reference screenshots

`analysis/reference/screens/*.png` (1024x768 window captures; 3D screens occupy the top-left 800x600) and
`manifest.tsv`: every click/key with time, then `SHOT <name>` lines, so the input sequence that reached a screen is
the list of actions above its SHOT line since the previous `mark`. Coordinates are virtual 800x600.

| screen | file(s) | reached by (from previous) |
|---|---|---|
| title video / logo | intro_valusoft_video, intro_video2, intro_title_video, intro_title_logo | start (videos\title.avi) |
| splash (no video) | splash_when_no_title_video | start with title.avi absent |
| main menu | main_menu | after the video; Play Game (200,250), Quick Race (200,290), Options (170,330), High Scores (200,370), Multiplayer (200,410) |
| profile (0x0a) | profile, profile_new_popup, profile_typing_name, profile_created, profile_saved, profile_save_popup, profile_from_garage | Play Game; New Profile (197,494), type name, Enter; Next (731,539); Save Profile (575,539); Back (59,539) |
| auto shopper (0x12/13/14) | shopper_cars, shopper_parts, shopper_events, shopper_cars_selected, shopper_cars_view, shopper_cars_buy, shopper_cars_namecar(_typed), shopper_cars_sold | Next on a profile without a car; tabs (320,16)/(500,16)/(672,16); VIEW CAR (375,547); double-click a deal; YES (320,280); name + OK (568,282); Back (47,578) |
| garage (0x0c) | garage, garage_body, garage_chassis, garage_part_selected, garage_sellcar_popup, garage_viewcar, garage_after_tt02, garage_after_blown, garage_race_blocked_blown, garage_blown_part_selected, garage_reloaded | shopper Back; tabs BODY (34,259) CHASSIS (120,259) ENGINE (214,259); SELL CAR (723,261); VIEW CAR (503,581) |
| parts store (0x11) | partstore, partstore_buy_popup | PARTS STORE (375,278); double-click part; NO (490,280); Back (75,547) |
| paint shop (0x10) | paintshop, paintshop_decal, paintshop_standard | PAINT SHOP (375,311); decal (672,102); gloss Standard (455,549); Back (86,539) |
| calendar (0x0f) | calendar, calendar_event | RACE CALENDAR (375,378); event cell week 2 Sat (320,341) |
| career/awards (0x1d) | awards | calendar AWARDS (692,509); Back returns to the garage |
| options/sound/display/controls/credits | options, sound, display, controls, credits | main Options; Sound (156,253) Video (152,303) Controller (187,352) Credits (164,402); Esc back |
| high scores (0x1f) | hiscores | main High Scores |
| multiplayer setup | multiplayer, multiplayer_next_returns_main | main Multiplayer |
| last minute tweaks (0x0d) | lastminute | garage TEST TRACK (617,581) or racers Race! |
| street map (0x09) | map | garage RACE!! (734,578) |
| racers (0x0b) | racers, racers_selected | map Country Road pin (664,185); racer portraits y=312, x=105/227/331/453/575/698; Race! (734,539) |
| race | race_loading, race_flyover_*, race_tree_*, race_in_progress_* (quick / testtrack / country), apitrace_race | frames from `runs/*/run.mkv` |
| results | quickstats_lost, quickstats_dnf (0x06), stats_career_blew_part (0x05) | race end + F3 (skip replay); RACE AGAIN (281,469), GO TO MENU (534,474), Go to Garage (723,480) |

Not reached: dragstrip event ladder (0x0e, needs a registered event on race day), magazine cover viewer (0x1e),
multiplayer lobby (0x19).

Observations (verified on screen):
- New profile: `$5000`, `Week 1 Day 1 Hour 1`, reputation 0. Rocco's six "Auto Deals" are **random per profile**
  (prices $2948–$4092 seen); every bought deal so far was 180 hp, traction "Poor".
- Bought car is named in a popup (`CONGRATULATIONS ON YOUR NEW CAR!!`), money drops by the price.
- Test Track costs 2 career hours (Hour 1 → 3); travelling to the map/racers +2 h. Test track shows no result
  screen: F3 returns to the garage, whose CURRENT CAR STATS show best time (minimum) and top speed.
- Racing with a blown part (red X on the part) is refused: RACE!! only flashes the X.
- Street race result screen shows Your/Opponent time, money won/lost with current cash, reputation, top speed,
  and a "BLEW A PART!!" panel; quick race result has RACE AGAIN / GO TO MENU.
- Profile switching asks "Do you want to save your profile?" (YES saves the current one and continues; NO re-shows
  the popup on Next).

## 6. Race timing (`drive.py`, `tests/data/re/reference_runs.json`)

`drive.py` records the window at 30 fps (`run.mkv` + per-frame log), holds W in neutral during the countdown (the
tach sits at the limiter ~6800), detects green when the HUD **YOUR CAR** timer starts running (2 consecutive
changed frames), presses E once (1st gear, launch), and presses E whenever the needle crosses 6000 rpm upward. The
tach is read from pixels: needle axis from the second moments of red pixels within 6–26 px of the hub, tip side
chosen outside the static red/yellow redline arc; dial 0 at 215°, 70 at −37.5°.

### 6.1 Stock cars, Test Track, uncapped fps

| run | car (ini / name) | ET (s) | top MPH |
|---|---|---|---|
| tt02 | Car16 / CARONE | 28.24 | 85.27 |
| st02 | Car14 / CAR2 | 25.41 | 84.41 |
| st03 | Car14 / CAR3 | 27.42 | 85.34 |
| st05 | Car01 / CAR5 | 27.63 | 84.99 |
| fps_uncapped | Car01 / CAR5 (same car again) | 28.25 (HUD) | 85.56 |

Same car, same script: 27.63 vs 28.25 → run-to-run spread ≥ 0.6 s at ~1200 fps. Two Car14 cars differ by 2 s
(random used-car condition / modifiers — UNKNOWN which).
Other runs: Quick Race qr01 (random modded car) 19.17 s / 85.38 mph vs AI 16.82; street race cr01 vs "Speedy"
(rumoured 21.60): DNF (blew a part), opponent 23.55, top 61.45 mph, −$40.

Tach (pixel-read) rise rate, x100 rpm/s while 25..55: 1st gear ≈ 34.4 (all five stock runs), later gears 3–6.

### 6.2 Things not measurable here
- 60 ft / 330 ft: the game has none (physics.md §8); only ET + top MPH are displayed (but see §6.4: the logged
  position gives any split).

### 6.4 Live vehicle memory log (`memlog.exe`)
Linux tools cannot read the guest (`/proc/<pid>/mem` EACCES, Yama ptrace_scope=1), but a Wine process can:
`ReadProcessMemory` goes through wineserver, which holds ptrace rights. `memlog.c` (built by `build.sh`) finds the
first object whose first dword is a given vtable (player vehicle vt_PlayerVehicle 0x479824) in committed RW memory, then polls every
1 ms and prints a line whenever a field changes; with `MEMLOG_RAW=<file>` it also writes raw records
`float ms, vehicle[0x400], jeep[0x400]` (jeep = `*(vehicle+0xd4)`). `fpsrun.sh` starts it when
`HR_MEMLOG="180:f 14c:i 2e0:f d4>4c:f"` is set → `<run>/memlog.txt`, `memlog.bin`; `memlog_race.csv` is the race
part (t from the frame where gear 0x14c becomes 0 = drive.py's launch E at green).

Run `mem60` (CAR5, 60 fps cap, HUD ET 23.60, frame dt median 15.87 ms):
- Found fields: `vehicle+0x1c/0x20/0x24` = world position x/y/z (z = along the track, −90.55 at the line, +157.48
  reached 23.29 s after launch); `jeep+0x48` grows by 100·dt per frame (1.6667 at 60 fps) from launch.
- Before green: cap 0x180 = 10000, gear −1, tach 0x2e0 = −1. At launch: cap 2.3475, gear 0, tach 0.1.
- **The car does not move for ~1.2 s after 1st gear engages**: jeep+0x4c stays ~0 until t = 1.18 s, then
  −0.034, −0.071, … per frame; z moves +0.105 by 1.5 s, +0.86 by 2.0 s, +2.07 by 2.5 s, +3.29 by 3.0 s.
- tach 0x2e0 is written twice per frame (two writes ~1 ms apart, +0.0041667 each in 1st gear from 1.30 s).
- Gear changes (t, cap, speed): 1st→2nd 3.00 s (2.3632, −2.61), 3rd 8.65 s (4.8308, −5.08), 4th 13.10 s
  (6.9327, −7.17), 5th 18.60 s (10.076, −10.31); max |jeep+0x4c| 13.53.

Run `mem0` (same car, uncapped 1441 fps, HUD ET 27.43); `memlog_csv.py <run>` prints both summaries:

| | mem60 (60 fps) | mem0 (~1440 fps) |
|---|---|---|
| first motion after 1st gear | 1.200 s | 1.183 s |
| dz at 1.5 / 2.0 / 2.5 / 3.0 s | 0.105 / 0.860 / 2.070 / 3.291 | 0.112 / 0.880 / 2.086 / 3.305 |
| upshifts (s) | 3.00, 8.65, 13.10, 18.60 | 3.93, 12.43, 18.50, 25.63 |
| speed at upshift / cap (0x180) | −2.61/2.363, −5.08/4.831, −7.17/6.933, −10.31/10.076 | −2.35/2.348, −5.20/5.197, −7.59/7.335, −10.46/10.465 |
| dz ≥ 157.48 at | 23.29 s | 26.19 s |
| max \|jeep+0x4c\| before that | 13.53 | 11.10 |

The launch (first 3 s) is the same at both frame rates; the runs diverge once the speed reaches the per-gear cap
0x180. Observed: at 60 fps the speed overshoots the cap by up to ~0.25 at the upshift; uncapped it mostly sits on it
(e.g. −2.3474953 vs cap 2.3475 from 2.0 s). [INFERENCE] The cap is a hard clamp applied once per frame and IVP
integrates a whole frame after it, so higher frame rates clamp more and run slower; the upshift script fires
later because the tach rises against the clamped speed.
`jeep+0x48` = 100·t at both rates (200 at 2.0 s).

### 6.3 Frame-rate dependence (important)
`fpsrun.sh <fps> <profile row> <dir>` restarts the game with `DXVK_CONFIG="dxvk.maxFrameRate = <fps>"` (DXVK 3.2
has no `DXVK_FRAME_RATE`; `0` = uncapped) and runs the same test-track script with CAR5 (Car01, profile STOCKE).

| cap | DXVK HUD fps | ET (s, HUD) | upshifts after green (s) |
|---|---|---|---|
| 30 (fps30) | 29.9 | 25.01 | 3.97, 10.83, 15.10, 20.50 |
| 30 (fps30b) | 29.9 | 24.41 | 3.73, 9.13, 13.17, 18.27 |
| 60 (fps60) | 60.0 | 24.00 (or 24.08: LCD 0/8) | 3.50, 9.80, 14.53, 20.33 |
| none (st05, fps_uncapped, unc2, unc3) | ~1200 | 27.63, 28.25, 28.23, 27.17? | 3.2–3.9, 10.9–12.6, 16.3–18.6, 22.8–25.8 |

The race simulation is **frame-rate dependent**: at ~1200 fps the same car is ~3.5 s slower than at 30/60 fps.
30 vs 60 fps differ less than the run-to-run spread (~0.6 s). The era-correct reference is the capped
numbers; a fixed 60 Hz physics step in the port should be compared against 24.0–25.0 s for this car.
Cause UNKNOWN (candidates for PhysicsRE: per-frame constant terms not scaled by dt, or dt quantisation —
e.g. timeGetTime 1 ms resolution at ~0.8 ms frames).
Note: one fps60 attempt died with `VK_ERROR_DEVICE_LOST` right after DXVK enabled the limiter; the retry worked.

### 6.5 Low-lag timed runs (`timedrun.sh`, `wkey timed`)
`wkey timed <upshift-ms,...|tach:x> [brake <release-ms>]` drives a race from the game's own memory
(ReadProcessMemory, §6.4): race object `g_RaceGame` (0x4bd0ac), started `+0x298`, race clock `+0x278`, green time `+0x268`,
vehicle `+0x310`. 1st gear (E) is pressed as soon as `started` becomes 1; upshifts when race clock − green ≥ the
given times (or when the game tach `vehicle+0x2e0` ≥ x). `brake`: Space held during the countdown, 1st gear when
the countdown is 3.0..2.1 s (legal with Brake held), Space released `release-ms` after green. One line per game
frame: `t gear cap(0x180) tach(0x2e0) speed(jeep+0x4c) z(vehicle+0x24)` (+ wheel/body IVP speeds with
`WKEY_WHEELS=1`), `# gear N at t` when the game's gear field changes, and `result playerET (g_PlayerET 0x4a07d0) topSpeed
(g_RaceTopSpeed 0x4a07e0, displayed mph max)`. The E tap is held `WKEY_TAP` ms (default 60; a 30 ms tap was missed at 30 fps) and
released by the poll loop, so no frame is skipped. `timedrun.sh <fps> <row|quick> <dir> <runs> <args>` loads the
profile and repeats Test Track → Race! → driver → F3 → Go to Garage.

Stock CAR5 (Car01, profile STOCKE), Test Track, upshifts at 3.0/8.6/13.1/18.6 s, 60 fps cap (`timed60`, 5 runs;
game frame dt 0.0167):

| | timed60 (5 runs) | timed60_brake (2 runs, release +250 ms) |
|---|---|---|
| ET (playerET) | **23.2999, 23.3000 ×4** | 23.5833, 23.5833 |
| gear field changes at | 0, 3.0167, 8.6167, 13.1167, 18.6167 (±1 frame) | 0 (pre-green), same upshifts |
| first motion | 1.2167 | 1.4667 (= release 0.2667 + 1.2) |
| dz at 1.5/2.0/2.5/3.0 s | 0.093/0.821/2.030/3.248 | 0.000/0.356/1.208/2.124 |
| speed at dz = 157.48 (finish) | 11.40 (jeep units) | 11.46 |
| max speed (at t) | 13.49–13.59 (t ≈ 21.3–21.47) | 13.49–13.50 |
| topSpeed (HUD mph max) | 82.81–83.41 | 83.09–83.32 |

ET equals the time z crosses start + 157.48 exactly (finish line), so the race clock and the logged frames agree;
the ~0.3 s "ET − engagement" gap in §6.4 was drive.py's pixel green-detection lag. The game's speed peaks at
t ≈ 21.4 s in 5th and falls to 11.4 by the finish.

**30 fps cap** (`timed30`, `WKEY_STEP=35 WKEY_HOLD=100 WKEY_TAP=100`): ET 23.3076, 23.3743, 23.2073 (and 23.2741 in a
manual run). At 30 fps E taps are often not registered (even at 100 ms); `wkey timed` re-taps when the gear field has
not changed 250 ms after the release (`# retry E` lines), so the actual gear-change times differ per run (see the
`gear_change_s` lists in `reference_runs.json` `timed_runs`). With nearly equal shift times, 30 and 60 fps give the
same ET within ~0.1 s; [INFERENCE] the 30-vs-60 spread in §6.3 came from the pixel driver's shift timing.

**Wheels** (`wheels60`, `WKEY_WHEELS=1`: 4 × wheel `IVP_Core` rot_speed at core+0x94 (core = *(wheel+0xa4), wheel =
*(jeep+0x78+4i)) and body core speed at core+0xa4): ET 23.3000 ×2; every wheel |ω| saturates at 93.31 rad/s.
**Quick Race** (`quick60`, random upgraded car, upshift on game tach ≥ 0.9): run1 ET 13.97 (HUD top 136.9 mph,
|jeep+0x4c| up to 22.83 with wheels also at 93.31 rad/s), run3 ET 19.78; run2 is invalid (missed taps).

**Profile row note:** `fpsrun.sh`/`timedrun.sh` runs before this section were started with row 2; that click
falls between rows at 60 fps and kept the last-loaded STOCKE selected (garage screenshots show CAR5). Use row 4 (y 314).

### 6.6 AI opponent at 60 fps (`airun.sh`)
`airun.sh <fps> <save-dir> <row> "<pin x y>" <racer x|templates/racer_<Name>.png> <out-prefix> <shifts>` restores a
profile snapshot (`analysis/reference/saves/s03_before_ai60` = STOCKE before these races), starts the game, goes
Garage → RACE!! → location pin → racer → Race! → Last Minute Race! and runs `wkey timed`, which also logs the AI car
(`race+0x318`, after `ai`: z, speed jeep+0x4c, gear +0x14c, cap +0x180, tach +0x2e0, body core speed[3]) and prints
`oppET` (g_OpponentET 0x4a07cc). The street roster is re-rolled on every visit to the racers screen (also after restoring the
same saves), so racers are matched by a name template (exit 2 = not on the street this visit). `wkey racerslots`
prints the racers screen's track `+0x396`, slot values `+0x398[6]` (racer id = slot + track·10) and selected slot
`+0x384`; display x positions 105/227/331/453/575/698 map to array slots 2/5/0/4/1/3. A part blow-up of the player car
(random, race.md §11) ends the race with both DNF, so street attempts are repeated from the same snapshot.

Fast opponents: profile **MOISDNE** (cheat: $200000, respect 80, "Cheat Car A…" cars, all 180 hp stock). Only
Country Road and Drag Strip are unlocked until `respectMilestone` (file 0x150, memory profile+0x158) rises, so the
save was edited to 4 (`saves/s04_moisdne_tier4`, a fixture, not a played career). Drag strip: Calendar → REGISTER
(Auto Shopper Upcoming Events: brackets 20-22 / 15-20 / 12-15 / sub-12 with fee; checkbox + REGISTER! + YES) →
SKIP → YES → Dragstrip 0x0e (`screens/dragstrip.png`). The stage-3 run needed **one memory write** (`wkey poke`):
curStage g_DragCurStage 0x4a080c = 3 and stageWon[0] g_DragStageWon 0x4a0814 = 1 on the dragstrip screen before Race!, since no 180 hp car
qualifies sub-12; the bracket target table (11.0/9.8/9.0) was not touched.

| opponent (TIME in Racer##.ini / target) | location | AI ET at 60 fps | AI first motion | AI max speed (t) | file (`runs/ai60/`) |
|---|---|---|---|---|---|
| Speedy, Racer02 (21.6) | Country Road | 22.8833 ×2 | 1.20 s | 13.10 (18.0 s) | speedy1, speedy_opp1 |
| H.P., Racer06 (19.6) | Country Road | 19.7167 | 0.33 s | 14.65 (15.4 s) | hp1 |
| Rocco, Racer49 (8.9) | Lakefront | 8.7333 | 0.30 s | 31.05 | fast_rocco1 |
| King, Racer50 (8.8) | Lakefront | 8.8667 | 0.30 s | 31.13 | fast_king1 |
| drag sub-12 qualifying (11.0) | Drag strip | 11.15 (z crossing; type 6 writes no oppET) | 0.35 s | 27.66 | fast_drag_q11 |
| drag sub-12 stage 3 (9.0, poked stage) | Drag strip | 8.70 (z crossing 8.7167) | 0.30 s | 31.02 | fast_drag_s3_90 |

(uncapped cr01 earlier: Speedy 23.55.) The AI's ET equals its z crossing start + 157.48 (to one frame). The racers
screen shows TIME as "rumored time" (Speedy 21.60, King 8.80); `Racers.ini` holds different values (Speedy 20.9)
that this screen does not show.

### 6.7 Body test (`runs/body60/`)
MOISDNE cheat cars C and D (both 180 hp, traction Poor), Test Track, 60 fps, shifts at 3.0/8.6/13.1/18.6 s. Clean
runs (no re-tapped gear): Cheat Car C 23.30 (dz 3 s 3.304, max 13.411), Cheat Car D 23.2167 (3.312, 13.345);
stock CAR5 (Car01) 23.30 ×5. Runs whose 1st-gear tap was lost (gear 0 at 0.27–0.57 s) launch late and are listed
in `reference_runs.json` `body_runs` with `clean: false`. Bodies differ by ≤ ~0.1 s, the size of one re-tap/frame
jitter; no body/mass effect visible. Which `cfg/cars/*.ini` each cheat letter uses is UNKNOWN.

## 7. Render-state ground truth

### 7.1 RenderDoc: not possible (documented attempts)
- DXVK path: `renderdoccmd capture --opt-hook-children wine explorer … HotRod.exe` **does hook** the 32-bit game's
  Vulkan device (RenderDoc 1.46 log shows the device and memory types), but the game then dies:
  DXVK `Failed to map Vulkan memory: VK_ERROR_OUT_OF_HOST_MEMORY` (32 KB sampler heap) → page fault at 0x0216861C.
  Wine 11 WoW64 maps Vulkan memory for 32-bit processes below 4 GB via `VK_EXT_map_memory_placed`, which the
  RenderDoc layer does not pass through.
- wined3d (OpenGL) path (`HR_D3D=wined3d`, also with `MaxVersionGL=0x40006`): works without RenderDoc, but under
  RenderDoc `wined3d_adapter_gl_init: Failed to get a GL context` and the game shows a black window.

### 7.2 apitrace d3d8 trace (works — better than a Vulkan capture: the original API)
apitrace 14.0 win32 (`analysis/reference/tools/apitrace-14.0-win32`, from github.com/apitrace/apitrace releases)
`lib/wrappers/d3d8.dll` is copied next to HotRod.exe by `run.sh` when `HR_APITRACE` is set; it records every
`IDirect3D8`/`IDirect3DDevice8` call (states, textures with contents, vertex data) and forwards to DXVK.
Trace: `analysis/reference/apitrace/hotrod.trace` (19 GB: splash → main menu → profile → garage → test track race).
Read it on Linux with `apitrace dump --calls=<range> hotrod.trace`. Findings: §7.3.
Per-draw state tables: `tools/wine-reference/d3d8_frame_summary.py` (`apitrace dump --calls=A-B hotrod.trace |
d3d8_frame_summary.py > frame.md`) → `analysis/reference/apitrace/frame_garage.md` (calls 1860546–1861250),
`frame_race.md` (calls 5526822–5541147). State counts over calls 0–5541147: `states_upto_race.txt`.

### 7.3 What the original renders (facts from the trace)
Device-wide (set once): CULLMODE CCW, SHADEMODE GOURAUD, COLORVERTEX TRUE, AMBIENTMATERIALSOURCE MATERIAL.
Textures: all `CreateTexture` in POOL_MANAGED, full mip chains, X8R8G8B8 (opaque) or A8R8G8B8 (alpha), **non-power-
of-two sizes used** (800x600, 638x317, 246x475, 105x105, 26x26 …); mip filter POINT in 3D.

**Menus (frames 0…~14897, 12 draws/frame).** The whole 2D screen is composited on the CPU: back buffer
`LockRect` + one 1024x768x4 memcpy, then the image is uploaded as 12 `CopyRects` 256x256 tiles into one texture
and drawn as 12 `XYZRHW|DIFFUSE|TEX1` TRIANGLEFAN quads (stride 28): LIGHTING FALSE, ZFUNC ALWAYS, ZWRITE FALSE,
CLAMP, LINEAR mag/min, no mip, COLOROP SELECTARG1(TEXTURE), ALPHAOP DISABLE, ALPHABLEND FALSE, FOG FALSE.
i.e. the menu art is stretched 800x600→1024x768 in software; a port can draw the menu as one textured quad.

**Garage (11 indexed draws after the menu quads).** Car in viewport X605 Y419 363x272; projection m00 1.808997
m11 2.414213 (vertical FOV 45°, aspect 4:3), znear 0.05; view pitched −8.5°, world = car turntable rotation.
FVF `XYZ|NORMAL|DIFFUSE|TEX1` (stride 36) everywhere in 3D, TRIANGLELIST, DrawIndexedPrimitive.
LIGHTING TRUE but **all 8 lights disabled**, AMBIENT 0, EMISSIVEMATERIALSOURCE COLOR1 → the lit result is the
vertex colour (pre-lit meshes); FOG TRUE (inherited); DITHER TRUE. Material Diffuse/Ambient 1, Specular 0.8,
Power 500. Stage 0 MODULATE(TEXTURE, TFACTOR) with TEXTUREFACTOR 0xFFFFFFFF.
Car paint draw: stage0 BLENDTEXTUREALPHA (base texture vs paint colour), ALPHAOP SELECTARG2(DIFFUSE); stage1
TEXCOORDINDEX CAMERASPACEREFLECTIONVECTOR (env map, `TEX1` own texture), COLOROP BLENDFACTORALPHA, SPECULARENABLE
TRUE, TEXTUREFACTOR 0x004D804D in that frame (factor alpha = env-map blend amount, RGB = paint colour — inference
from the op set). Chrome-like draw: stage0 MODULATE with stage0 TEXCOORDINDEX CAMERASPACEREFLECTIONVECTOR.
Wheels/other parts: own WORLD, AMBIENT 0xFFFFFFFF, EMISSIVE from MATERIAL.

**Race (494 draws/frame, viewport 800x600 at 0,0 of the 1024x768 back buffer).**
1. Clear, 5 draws: lights off, fog off, ZFUNC LESS (sky dome / background).
2. ~170 world draws, fog on, ZFUNC LESSEQUAL, alternating two lighting setups: *unlit* (all lights off,
   AMBIENT 0, colour = vertex colour) and *sun-lit* (light 0 on, AMBIENT 0xFFAAAAAA).
   Light 0 (constant over the trace): DIRECTIONAL, Diffuse (2.1316, 2.0896, 1.8463) — overbright >1, Specular 1,
   Ambient 0, Direction (−0.3758, 0.7188, 0.5849). World material: Specular 0.6078, Power 300.
   Fog: vertex LINEAR, table NONE, RANGEFOG FALSE, start 11.421, end 210.214, colour 0xDBC79B (density 0.112
   set but unused in linear mode). Menu/garage state before the race sets fog start 10000 end 20000 colour 0.
3. Car paint (4 draws) as in the garage, plus 1 unlit paint draw.
4. From call 5536566 on, ALPHATESTENABLE TRUE, ALPHAREF 1, ALPHAFUNC GREATEREQUAL stays on for the rest of the 3D
   (~300 draws: roadside objects, cars); single draws with ZWRITE FALSE between groups (shadows/decals).
5. In the 3D part blending is sparse: single ALPHABLENDENABLE TRUE draws with SRCALPHA/ONE (additive, ZWRITE FALSE,
   light 0 off) at calls 5537971, 5538081, 5539724 and SRCALPHA/INVSRCALPHA at 5539751; everything else opaque.
6. HUD/overlays, ~18 draws at the end: ZFUNC ALWAYS, ALPHABLEND TRUE (SRCALPHA/INVSRCALPHA), ZWRITE FALSE, fog off,
   lights off.
NOT checked in the trace: vertex/pixel shader creation, cube textures, render targets, stencil (only
SetRenderState/SetTextureStageState/SetLight/SetMaterial/CreateTexture were scanned over calls 0–5541147).
