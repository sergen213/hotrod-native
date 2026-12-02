# Hot Rod: American Street Drag — native Linux port

A native Linux reimplementation of **Hot Rod: American Street Drag** (Canopy Games / ValuSoft, 2003), written in
C++26 with SDL3 and both an OpenGL 4.5 and a Vulkan 1.3 renderer. The goal is to play and feel exactly like the
original. It runs on **your own copy of the original game**: no game data is included or distributed.

## Status

The whole game is playable natively on OpenGL and Vulkan:

- **Career:** $5,000 start, used-car lots, the four shopper pages, garage, part store, paint shop (colours,
  decals), last-minute tweaks, calendar, city map, street races (cash, part and pink-slip bets), drag events, the
  King, the Hot Rod Tour and magazine covers. Profiles are byte-compatible with the original `PlayerProfileNN.cfg`
  (old saves import).
- **Races:** Quick Race and every career race type, with the original Christmas tree, HUD, cameras, replay, skid
  marks, voice tips, music and sounds.
- **Multiplayer:** LAN only, with this port's own protocol; it cannot play against the original Windows game.
  The original's Internet play used GameSpy and is gone.
- **Physics:** the original's deterministic 60 Hz drag model. It is calibrated against timed runs of the
  original under Wine; player and AI elapsed times match within about 0.2 s.

Every screen is compared against screenshots of the original: see [docs/FIDELITY.md](docs/FIDELITY.md) for the
per-screen results and the known differences. Reverse-engineering notes are in [docs/re/](docs/re/README.md).

## Requirements

- Linux x86-64 with a Vulkan 1.3 driver, or OpenGL 4.5 (Mesa, NVIDIA, AMD).
- The original game: an installed copy (for example under Wine) or the original CD / ISO image.

## Quick start

1. Download from the releases page (or build it, see below), one of:
   - `HotRod-<version>-x86_64.AppImage`: `chmod +x HotRod-*.AppImage && ./HotRod-*.AppImage`
   - Ubuntu 24.04 / Debian: `sudo apt install ./hotrod-native_<version>_amd64.deb`, then run `hotrod`
   - Arch Linux: `makepkg -si` in `packaging/arch/` (builds the tagged release)
2. On first start the game folder is searched automatically (Wine, Proton, Lutris, Heroic and Bottles prefixes,
   `~/Games`, the current directory). If none is found, a dialog asks you to choose the folder that contains
   `resource.rod`; the choice is validated and remembered in `~/.config/hotrod/settings.json`.
3. The launcher then opens (later: `hotrod --launcher`, or "Hot Rod Launcher" in the desktop menu entry's actions):
   game folder (with a data check), renderer (Auto/OpenGL/Vulkan, shows the detected GPU), resolution, window
   mode, VSync, FPS limit, anisotropic filtering, anti-aliasing, texture detail, volumes and audio device,
   controller type and "Configure controls" (opens the game's controls screen), the save folder and
   "Import saves" from an original install or Wine prefix. Changes are saved at once; LAUNCH starts the game.

## Getting the game files

**Already installed with Wine?** Nothing to do: the default install path
`drive_c/Program Files (x86)/ValuSoft/Canopy Games/Hot Rod American Street Drag` is found automatically.

**Only the CD or ISO?** Import it without Wine (needs `unshield` and `7z` or `bsdtar`):

```sh
scripts/import-from-iso.sh "/path/to/Hot Rod American Street Drag.ISO"   # or a .zip with the ISO, or the mounted CD
# installed packages: hotrod-import-iso "/path/to/Hot Rod American Street Drag.ISO"
./HotRod-*.AppImage --game-dir ~/.local/share/hotrod/game
```

The script extracts the InstallShield cabinets into the same layout the Windows installer creates
(`HotRod.exe`, `resource.rod`, `cfg/`, `Images/`, `paintshop/`, `menu/magazine/`, `ogg/`, `videos/`, ...).
Default destination: `~/.local/share/hotrod/game` (second argument to change it).

Check a game folder: `hotrod --game-dir <dir> --check-data` (verifies `resource.rod` against the retail CRC).

## Command line

```
hotrod [options]
  --renderer opengl|vulkan|auto   rendering backend (auto: Vulkan; if the chosen one cannot start, the other is used)
  --game-dir <dir>                original game folder (contains resource.rod); also $HR_GAME_DIR
  --width <n> --height <n>        window / fullscreen size
  --fullscreen | --borderless | --windowed
  --vsync on|off   --fps-limit <n>   --validation
  --screenshot-after <frames> <file.png>   render, save a screenshot and exit
  --self-test <scenario.json> [--self-test-report <report.json>]
  --check-data                    validate the game folder (full CRC) and exit
  --launcher                      open the launcher (game folder, renderer, graphics, audio, controls)
  --settings <file>               settings.json to use (default: $XDG_CONFIG_HOME/hotrod/settings.json)
  --log-level trace|debug|info|warn|error   --version   --help
```

Files: settings `~/.config/hotrod/settings.json`, saves and mods `~/.local/share/hotrod/{saves,mods}`,
logs `~/.local/state/hotrod/logs`.

Display: the original only ran at 4:3 (800x600 / 1024x768). Any window size or aspect works: menus keep their
800x600 art pillarboxed/letterboxed (never stretched), the race view keeps the original vertical field of view and
shows more to the sides on wider screens (Hor+), the race HUD stays in the centred 4:3 area. Window mode, size and
renderer can be changed in Options > Video (click the resolution text to cycle window mode/renderer); the change
applies when you answer YES to the restart prompt, without quitting.

Graphics enhancements in `settings.json` (`"renderer"` section; defaults match the original look):
`"anisotropy": 1` (1 = off like the original; e.g. 8 or 16 sharpens 3D textures at grazing angles — the HUD and
menus are never affected), `"msaa"` (the Video screen's anti-aliasing box sets 4), `"vsync"`, and
`"display": {"fpsLimit": 0}` (0 = unlimited).

## Building from source

Needs GCC ≥ 14 or Clang ≥ 18 (C++26), CMake ≥ 3.30, Ninja, `glslc`, Vulkan headers, OpenGL, zlib, GoogleTest,
nlohmann-json and glm; SDL3 is used from the system or downloaded and built automatically; FFmpeg is optional
(title video).

```sh
# Arch Linux
sudo pacman -S --needed base-devel cmake ninja sdl3 glm nlohmann-json gtest vulkan-headers shaderc ffmpeg
cmake --preset release
cmake --build --preset release
ctest --preset release
build/release/src/app/hotrod --game-dir /path/to/game
```

Ubuntu 24.04, other distributions, the AppImage and tests: see [docs/BUILDING.md](docs/BUILDING.md).

## License

The source code is licensed under the GNU General Public License v3.0 or later ([LICENSE](LICENSE)).
Third-party components: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

*Hot Rod: American Street Drag* and all of its data (models, textures, sounds, music, video, text, executables) are
the property of their respective owners. They are **not** covered by this license, are not part of this repository
and are never distributed with it. This project is not affiliated with or endorsed by Canopy Games or ValuSoft.
