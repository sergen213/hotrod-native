# Loading screen (not a cpMenu screen)

Drawn directly with the renderer by drawLoading (0x46ce90)(percent) — a blocking "draw one frame" call made at fixed
points while a race loads. No input, no timer, no animation between calls.

## 1. Functions and call sites

| address | role |
|---|---|
| 0046ce90 `drawLoading(u16 percent)` | draws backdrop + bar for `percent`, presents one frame |
| 0046db80 | menu-phase main loop: after cpMenuSystem::run (0x457140) (menu run), if `g_RaceStartRequested (0x4a0354) != 0` (race requested by main/quick race, garage, lobby…): cpMenuSystem::leaveMenus (0x457430)(menuSys,0) (leave menus), `g_InRacePhase (0x4bd0a8) = 1`, `g_MenuToRaceFloatA (0x48fe68)/6c = -1.0`, Race_LoadRace (0x46d380), `g_RaceStartRequested (0x4a0354) = 0` |
| 0046d380 | race load; calls percent 10, 75, 80, 90 (only when game mode `g_RaceType (0x4a04e8) != 4`), 100 |
| 0041fdf0 | level/track load (called from 0046d380 between 10 and 75); percent 15, 20, 25, 35, 40, 50, 55, 60, 65, 68, 70 (decomp.c 23816–24175; some are conditional) |
| 00423160 | race end → menus: percent 100, then cpMenuSystem::create (0x457da0)(menuSys, 0) re-creates the menus |

Before the first draw, Race_LoadRace (0x46d380) saves the options to `SETTINGS.CFG` (cpGameOptions::save (0x416520)) and validates the
option-5 display mode (resets option 5 to 0 if `getDisplayMode` fails).

## 2. Art

| file | size | use |
|---|---|---|
| menu\loading\loading.jpg | 800x600 | backdrop |
| menu\loading\Loading_bar_Left.jpg | 32x32 | left cap |
| menu\loading\Loading_bar_Center.jpg | 32x32 | stretchable middle |
| menu\loading\Loading_bar_Right.jpg | 32x32 | right cap |

`menu\progress.TGA` and `menu\loading\HUD_LoadingFade_01.tga` are **not referenced** by any string in
HotRod.exe (strings.tsv). The race does fade the loading picture out using its own copy
`images\HUD_LOADINGFADE_01.TGA` via `HUD_BlackFade_01.cmx` (~2 s at race start, see hud.md §7).

## 3. Geometry (from disassembly 0x46ced6–0x46cf54, 0x46d204–0x46d290)

`W,H` = actual back-buffer size (`g_RenderWidth` (0x4a086c), `g_RenderHeight` (0x4a0870)); all integer math, unsigned, truncating:

| value | formula | at 800x600 |
|---|---|---|
| bar length `L` | `((percent*736)/100) * W / 800` | 7.36 px per % (736 at 100) |
| cap width `cw` | `W*32/800` | 32 |
| cap height `ch` | `H*32/600` | 32 |
| bar top `y` | `H*538/600` | 538 |

## 4. Drawing (one call)

1. First call (surfaces `g_LoadingBackdropSurface (0x4bd0d0)..dc` are null): import the four JPGs; resize (surface vfunc 0x5c)
   backdrop to `W x H`, left/right caps to `cw x ch`; copy each into a fresh 0xe-format colour surface
   (vfunc 0x80). The backdrop copy `g_LoadingBackdropSurface` (0x4bd0d0) is a persistent canvas.
2. If `percent != 0`: resize the centre piece to `L x ch`, then alpha-blend (vfunc 0x74, alpha 1.0) **onto the
   canvas**: left cap at `(0, y)`, centre at `(cw, y)`, right cap at `(cw + L, y)`. The canvas keeps earlier
   bars (calls are monotonic, so the new bar covers the old one).
3. Present: `beginFrame`, lock, opaque blit of the canvas at (0,0) size `W x H` (vfunc 0x7c), unlock,
   `endFrame`, `flipFrame`.
4. If `percent == 100`: release all four surfaces (next call reloads them).

At 100 % the bar spans x = 0 … 799 (32 + 736 + 32). There is no text, no percentage number and no fade.

## 5. Sound

`LOADING.WAV` (sound id 0) is in the sound table but no call site plays id 0 (all 51 `cpGameSounds::play` (0x416820) /
`cpGameSounds::playIfIdle` (0x4167b0) call sites push a non-zero constant or are the sound module itself). Race_LoadRace (0x46d380) calls
`flush_sound_system()` / `update_sound_system()` before loading.

## 6. UNKNOWN

- Exact conditions for each Level_LoadRace (0x41fdf0) percentage (level-loader doc).
- Whether the alpha channel of the JPG caps matters (JPGs have none, so blend = opaque copy in practice).
