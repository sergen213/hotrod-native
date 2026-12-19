# Hot Rod: American Street Drag — native Linux and Windows port

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/X4J02COYWB)

A native reimplementation of **Hot Rod: American Street Drag** (Canopy Games / ValuSoft, 2003) for Linux and
Windows, written in C++26 with SDL3 and both an OpenGL 4.5 and a Vulkan 1.3 renderer. The goal is to play and feel
exactly like the original. It runs on **your own copy of the original game**: no game data is included or
distributed.

![Drag race on Country Road with sun shadows](docs/screenshots/race-day.jpg)

| | |
|---|---|
| ![Start-line flyover, sun shadows](docs/screenshots/race-flyover.jpg) | ![Night: street lamps and headlights](docs/screenshots/night-flyover.jpg) |
| ![Dusk race](docs/screenshots/race-dusk.jpg) | ![Main menu](docs/screenshots/main-menu.jpg) |
| ![Garage](docs/screenshots/garage.jpg) | ![Auto Shopper used-car lot](docs/screenshots/used-cars.jpg) |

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

- Linux x86-64 or Windows 10/11 x64, with a Vulkan 1.3 driver or OpenGL 4.5 (Mesa, NVIDIA, AMD, Intel).
- The original game: an installed copy (for example under Wine) or the original CD / ISO image.

## Quick start

1. Download from the releases page (or build it, see below), one of:
   - `HotRod-<version>-x86_64.AppImage`: `chmod +x HotRod-*.AppImage && ./HotRod-*.AppImage`
   - Ubuntu 24.04 / Debian: `sudo apt install ./hotrod-native_<version>_amd64.deb`, then run `hotrod`
   - Arch Linux: `makepkg -si` in `packaging/arch/` (builds the tagged release)
   - Windows: `HotRod-<version>-windows-x64-setup.exe` installs per user (no administrator rights) and asks for the
     game files: your CD image (.iso, or the .zip holding it), an installed Hot Rod folder or the CD, or later. It
     adds Start menu entries "Hot Rod" and "Hot Rod Launcher"; uninstall from Settings → Apps. Or extract
     `HotRod-<version>-windows-x64.zip` anywhere and run `hotrod.exe`. Settings are kept in `%APPDATA%\hotrod`,
     saves and logs in `%LOCALAPPDATA%\hotrod`; an installed original under `Program Files (x86)\ValuSoft\Canopy
     Games` is found automatically.
2. On first start the game folder is searched automatically (Wine, Proton, Lutris, Heroic and Bottles prefixes,
   `~/Games`, the current directory, an imported CD in `~/.local/share/hotrod/game`). If none is found, a dialog
   asks you to choose the folder that contains `resource.rod`, or to import your CD image (`.iso`, or the `.zip`
   holding it); the choice is validated and remembered in `~/.config/hotrod/settings.json`.
3. The launcher opens on normal startup. Check **Skip launcher on startup** to go straight to the game.
   To reopen it, use `hotrod --launcher` or "Hot Rod Launcher" in the desktop menu. The launcher includes:
   game folder (with a data check), renderer (Auto/OpenGL/Vulkan, shows the detected GPU), resolution, window
   mode, VSync, FPS limit, anisotropic filtering, anti-aliasing, texture detail, volumes and audio device,
   controller type and "Configure controls" (opens the game's controls screen), the save folder and
   "Import saves" from an original install or Wine prefix. Changes are saved at once; LAUNCH starts the game.
   Use the D-pad or left stick to navigate, A to select (launch by default), and B to quit.

## Getting the game files

**Already installed with Wine?** Nothing to do: the default install path
`drive_c/Program Files (x86)/ValuSoft/Canopy Games/Hot Rod American Street Drag` is found automatically.

**Only the CD or ISO?** Import it without Wine or any other tool: the Windows setup's "Game files" page,
"Import CD image…" in the first-launch dialog, "Import ISO/ZIP" in the launcher, or from the command line:

```sh
hotrod --import-game "/path/to/Hot Rod American Street Drag.ISO"   # or the .zip holding the ISO, or the mounted CD
./HotRod-*.AppImage --import-game Hot-Rod-American-Street-Drag_Win_EN_ISO-Version.zip
```

The InstallShield cabinets are extracted into the same layout the Windows installer creates (`HotRod.exe`,
`resource.rod`, `cfg/`, `Images/`, `paintshop/`, `menu/magazine/`, `ogg/`, `videos/`, ...) and the folder is
remembered as the game folder. Default destination: `~/.local/share/hotrod/game` (`--game-dir <dir>` to change it).
Given an installed game folder (one holding `resource.rod`), `--import-game` only remembers it; nothing is copied.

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
  --import-game <iso|zip|dir>     set up the game folder from the original CD (.iso, a .zip holding it, the
                                  mounted CD) into --game-dir (default ~/.local/share/hotrod/game), or
                                  remember an installed game folder; exit
  --new-profile <name>            create a career profile and exit; a name starting with "Unlocked" (port cheat,
                                  also in the game's new-profile screen) gets every map location and $1,000,000
  --launcher                      open the launcher (game folder, renderer, graphics, audio, controls)
  --input-script <file>           timed keyboard/mouse events, e.g. "6.5 click", "10.3 key W down", "58 quit"
  --settings <file>               settings.json to use (default: $XDG_CONFIG_HOME/hotrod/settings.json)
  --log-level trace|debug|info|warn|error   --version   --help
```

Files: settings `~/.config/hotrod/settings.json`, saves and mods `~/.local/share/hotrod/{saves,mods}`,
logs `~/.local/state/hotrod/logs`.

Display: the original only ran at 4:3 (800x600 / 1024x768). Any window size or aspect works: menus keep their
800x600 art pillarboxed/letterboxed (never stretched), the race view keeps the original vertical field of view and
shows more to the sides on wider screens (Hor+), the race HUD stays in the centred 4:3 area.

### Wheel and pedals

Open **Configure controls** in the launcher or **Options → Controller** in the game. For a quick
binding, select the action with the pedal released, then press the pedal. For custom travel:

1. Choose **Calibrate**. Use **Separate** for independent throttle and brake axes, **Combined**
   if they move the same axis in opposite directions.
2. Click each device name to cycle through connected devices. Choose the axis with −/+.
   The wheel and pedals can be on different USB devices. Choose **Skip** to leave a control alone.
3. Release both pedals, center the wheel and select **Start**. Follow the prompts through full
   travel and back to rest. Check the bars and adjust inversion or deadzone as needed.
4. **Save** enables Wheel mode. **Reset** reloads saved values; **Cancel** or Esc discards changes.

On gamepad, A confirms and B cancels the race exit prompt. In Parts Palace, move the cursor
over a scroll arrow and tap A for one step or hold it to keep scrolling.

### In-game graphics settings

Every graphics setting of the launcher is also in the game, on the original menu art, and applies at once (no
restart, no prompt; also OpenGL ↔ Vulkan, the race and replay keep going where they were):

- **Options > Video** (the original Display screen): resolution (◄ ►), gamma, world/texture detail,
  anti-aliasing box (4x), nitrous blur box. **More** opens the full page.
- **Options > Video > More**: renderer, resolution, window mode, VSync, FPS limit, anti-aliasing (off/2x/4x/8x),
  anisotropy, fog distance, race HUD layout, menu scaling, pause unfocused, confine mouse. The line at the bottom
  shows the renderer and GPU that run now. Its **More** opens shadows and time of day.
- **During a race**: Esc shows the original "EXIT TO MENU?" dialog; press **O** for Options (Sound, Video,
  Controller, Credits). Back/Esc from Options returns to the paused race; N resumes it.
- **Without a mouse** (as in every menu): a pad's stick/d-pad or the arrow keys move the pointer, A or Enter clicks,
  B or Esc goes back.

The launcher and the game share one settings model: both write `settings.json` and `SETTINGS.CFG`.

### Graphics enhancements

Bug fixes are always on; enhancements are off by default (the original look) and can be set in the launcher or in
`~/.config/hotrod/settings.json`. Details and verification: [docs/RENDERING.md](docs/RENDERING.md#modern-fixes-and-enhancements).

Always on (bug fixes):

- **Any frame rate**: the game simulates at a fixed 60 Hz and draws every frame between two ticks interpolated
  (cars, wheels, steering, cameras incl. flyover/replay/end camera/showroom orbit, tach needle, Christmas tree,
  loading fade, smoke, level animations). Race results are identical at 30, 60, 144, 240 fps and uncapped.
- **Widescreen**: the race-start loading picture fades with black bars outside its 4:3 area (no sudden world at the
  sides); magazine covers use the centred 4:3 part of the frame instead of a squashed one.
- **ScreenShot key** (F12, rebindable): `~/.local/share/hotrod/saves/ScreenShots/shotNNNN.png`, in races and menus.

Options (`settings.json` key, default):

| Setting | Key | Default |
|---|---|---|
| Anisotropic filtering of 3D textures (HUD and menus never) | `renderer.anisotropy` | `1` (off) |
| Anti-aliasing (the Video screen's box sets 4) | `renderer.msaa` | `1` (off) |
| VSync | `renderer.vsync` | `true` |
| Frame-rate limit (0 = unlimited) | `display.fpsLimit` | `0` |
| Fog distance multiplier (see further down the strip) | `renderer.fogDistance` | `1.0` |
| Menu scaling: `linear` or `sharp` (sharp-bilinear upscaling of the 800x600 art) | `renderer.uiFilter` | `"linear"` |
| Race HUD: `4:3` (centred) or `wide` (side boxes and cluster at the screen edges) | `display.hudLayout` | `"4:3"` |
| Shadows: `blob` (the original's) or `sun` (shadow map: cars, trees, buildings cast real shadows) | `renderer.shadows` | `"blob"` |
| Time of day: `day`, `dusk`, `night` (head and tail lights, lit street lamps) or `cycle` (a day in 12 minutes) | `renderer.timeOfDay` | `"day"` |
| Pause game and sound while the window is not focused | `display.pauseOnFocusLoss` | `false` |
| Keep the mouse pointer inside the window | `input.confineMouse` | `false` |

## Cheats

Cheats are profile names: type the name when creating a new profile (Play Game > profile screen), or run
`hotrod --new-profile <name>`. Names are case-sensitive; "starts with" names may continue, e.g. "Unlocked Joe".

| Profile name | Effect |
|---|---|
| `MOISDNE` (exactly) | $200,000, respect 80 and one of every car ("Cheat Car A", "Cheat Car B", ...) except She-mobile and Reptomicar |
| starts with `SheBeast` | bonus car "She-mobile" |
| starts with `Reptomicus` | bonus car "Reptomicar" |
| starts with `Invader` | bonus car "Invadester" |
| starts with `Brain` | bonus car "Super Brain" |
| starts with `Unlocked` (this port only) | $1,000,000, full respect, every city-map location open |

Ready-made profile: each release has `HotRod-Unlocked-profile.zip` (an "Unlocked" profile; install steps in its
`README.txt`).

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
