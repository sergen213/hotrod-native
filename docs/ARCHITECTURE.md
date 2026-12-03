# Architecture and shared contracts

Native Linux reimplementation of *Hot Rod: American Street Drag* (Canopy Games / ValuSoft, 2003).
The original runs on Canopy's **Cine/CinePlay 2.3** layer (`CineCore`, `Cine3D`, `CineBSP`, `CinePhysics`,
`CineSound`, `Cineplay`, `cpmemory`) on top of Hybrid Graphics' **SurRender 3D** runtime (`dx.dll`, D3D8 driver
plugin `cpD3D8.dll`); physics is a statically linked **Ipion Virtual Physics** (the "Havok" connection), plus
Cal3D, DevIL and MSVC6 runtimes. See `docs/research.md` and `docs/re/README.md`.

## Layout

| Path | Owner module / target | Purpose |
|---|---|---|
| `src/core` | `hr_core` | logging, VFS (`vfs.h`), tab-delimited INI parser, config, paths, game-dir detection, image decode (stb) |
| `src/install` | `hr_install` | game import from the original CD (`--import-game`): ZIP and ISO9660 readers, InstallShield cabinets via vendored libunshield |
| `src/formats` | `hr_formats` | original binary formats: CMX models, LVL levels, PKG, DB, REF/HIT menu maps, fonts |
| `src/render` | `hr_render_api`, `hr_render` | backend-neutral contract (`renderer.h`) and factory |
| `src/render_gl` | `hr_render_gl` | OpenGL 4.5 core backend (`gl_renderer.h`: `hr::render::gl::createRenderer/prepareWindowHints`) |
| `src/render_vk` | `hr_render_vk` | Vulkan 1.3 backend (`vk_renderer.h`: `hr::render::vk::createRenderer`) |
| `src/platform` | `hr_platform` | SDL3 window, display modes, event pump, fixed-timestep loop, clocks |
| `src/audio` | `hr_audio` | SDL3 audio device, mixer, WAV/OGG decode, 3D-ish engine sound |
| `src/media` | `hr_media` | FFmpeg video decode (title.avi, MS-MPEG4 v2) streamed into renderer textures |
| `src/input` | `hr_input` | keyboard/mouse/gamepad/wheel/pedals, bindings, calibration, dead zones |
| `src/physics` | `hr_physics` | vehicle drivetrain/tyre simulation reproducing CinePhysics/HotRod.exe behaviour |
| `src/game` | `hr_game` | game data (cars, parts, racers, tracks), career, economy, race rules, AI |
| `src/save` | `hr_save` | player profiles (`PlayerProfileNN.cfg` compatible), settings |
| `src/scene` | `hr_scene` | CMX/LVL → renderer: texture cache, car assembly (paint, decals, parts), level scenes, cameras, particles, viewer support |
| `src/race` | `hr_race` | race session (tree, staging, AI, timing, DQ), race cameras, HUD, quick race, results/quickstats, dragstrip screen |
| `src/career_ui` | `hr_career_ui` | career screens: hub, calendar, map, magazine, racers, shopper pages, garage, part store, paint shop, last minute |
| `src/net_ui` | `hr_net_ui` | multiplayer setup and lobby screens |
| `src/ui` | `hr_ui` | original menu engine; screens register via `ui/registry.h` (`registerScreen(id, factory)`), app calls `registerModuleScreens()` |
| `src/net` | `hr_net` | LAN multiplayer |
| `src/devtools` | `hr_devtools` | `--self-test` runner + op registry, screenshot diffing, debug overlay |
| `src/app` | `hotrod` | executable, CLI |
| `tools/<name>` | one executable per dir | `hrtool` (archive inspect/extract/verify, format dumps) etc. |
| `tests/unit/*.cpp` | `hr_unit_tests` (GTest) | unit/integration tests |
| `tests/selftest/*.json` | ctest `selftest.<name>` | scenarios run via `hotrod --self-test` |
| `docs/re/` | — | reverse-engineering findings, one file per subsystem/format |

Rules:
- Namespace `hr::<module>`. Include paths are relative to `src/` (`#include "core/vfs.h"`).
- A module adds itself with `src/<module>/CMakeLists.txt` defining `hr_<module>`; `src/CMakeLists.txt`
  picks it up automatically. Libraries that have unit tests append themselves:
  `set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_<module>)`.
- C++26, `-Wall -Wextra -Werror`. Do not lower the standard.
- No Wine/Direct3D/Windows dependency in shipped code. Original assets are read from the user's install;
  nothing from `_orig/` is ever committed (gitignored), nor raw decompiler output (`analysis/`, gitignored).

## Original game data (local dev copy, gitignored)

- `_orig/iso/` — CD image contents (InstallShield 6 cabs).
- `_orig/install/` — `unshield` output by component.
- `_orig/game/` — **simulated install directory** (symlinks) matching the REAL InstallShield layout
  (verified by GameRE from data1.hdr and WineRef by running Setup.exe under Wine):
  `HotRod.exe`, `resource.rod`, DLLs, `cfg/` (gameoptions.ini, cars/*.ini), `Images/` (Candycoats TGAs),
  `paintshop/` (paint/decal jobs), `menu/magazine/`, `ogg/`, `videos/`, `modding/`, `Manual/`.
  Original resolution: resource.rod (zip) FIRST, then disk dirs added via addPath
  (`cfg, sounds, ogg, images, pkg, cmx, levels`, case-insensitive). See docs/re/data.md.
  This is the default `--game-dir` for development and tests (`HR_GAME_DIR` env overrides).
- `_orig/rod/` — `resource.rod` unzipped for browsing (never used at runtime).
- `analysis/decomp/<Binary>/{functions.tsv,strings.tsv,imports.tsv,exports.tsv,decomp.c}` — Ghidra 12
  full decompilation of every original binary. Ghidra projects cached in `ghidra/<Binary>`.
  Re-run: `tools/ghidra/scripts/DumpAll.py` (see docs/re/README.md).

`resource.rod` is a standard PKZIP archive (deflate) — 1880 entries: `cfg/`, `cmx/` (models),
`images/`, `levels/` (`*.lvl`), `menu/` (JPG/TGA art + `*.REF`/`*.HIT` maps), `pkg/`, `sounds/` (WAV).

## Tests and game data

Unit tests find the game via `$HR_GAME_DIR`, else compile definition `HR_DEFAULT_GAME_DIR`
(`_orig/game`). Tests that need original data call `GTEST_SKIP()` when it is absent (CI).
Fixtures you author yourself (synthetic) go under `tests/data/` (`HR_TEST_DATA_DIR`).

## Self-test JSON (`hotrod --self-test file.json`)

```json
{
  "name": "garage_render",
  "renderer": "opengl" | "vulkan" | "both" | "none",
  "window": {"width": 1024, "height": 768, "hidden": true},
  "steps": [ {"op": "<registered op>", "...": "args"} ]
}
```
Ops are registered by modules through `hr::devtools::registerOp(name, fn)` (see `src/devtools/selftest.h`).
Exit code 0 only when every step passes; results are printed as one line per step and written to
`--self-test-report <file>` as JSON when given.

## Rendering

`src/render/renderer.h` is the only rendering API visible to game code. Both backends implement it fully
(lighting, alpha test/blend, env-mapped paint, fog, shadows, sprites). The UI uses an 800x600 virtual
canvas (original menu art is 800x600) mapped to the window with aspect-correct pillar/letterboxing.
`--renderer opengl|vulkan|auto`.
