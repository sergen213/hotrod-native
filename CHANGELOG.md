# Changelog

## v0.5.0

- Gamepad: use A for Yes and B for No at exit prompts. Tap or hold A on a Parts Palace scroll arrow.
- Wheel and pedals: bind from rest and calibrate travel, direction and deadzone in Configure controls.
  Separate USB pedals can use their full travel without changing the steering wheel binding.
- The launcher opens on normal startup and accepts gamepad navigation. Select "Skip launcher on startup"
  to go straight to the game. `--launcher` still opens it.

## v0.4.1

- Windows setup: `HotRod-<version>-windows-x64-setup.exe` installs the game for the current user without
  administrator rights. Its "Game files" page takes your CD image (.iso, or the .zip holding it), an installed Hot
  Rod folder or the CD, and sets the game up right away. Start menu entries for the game and the launcher, an
  optional desktop shortcut and an uninstaller under Settings → Apps (it keeps your saves and settings). The
  portable zip stays available.
- `--import-game` also accepts an installed game folder and just remembers it.

## v0.4.0

- Windows version: `HotRod-<version>-windows-x64.zip` (Windows 10/11 x64). Extract it anywhere and run
  `hotrod.exe`; it finds an installed original under `Program Files (x86)\ValuSoft\Canopy Games` or imports the CD
  image like on Linux. OpenGL and Vulkan, LAN multiplayer, the launcher and the title video all work. Settings are
  kept in `%APPDATA%\hotrod`, saves, logs and an imported CD in `%LOCALAPPDATA%\hotrod`.
- Linux: the game no longer links against the Vulkan and OpenGL libraries; they are opened at start-up, so a
  missing Vulkan loader only disables the Vulkan renderer.

## v0.3.4

- Cars sit on the road with sun shadows on: the original's contact shadow under each car now stays on with the
  "Sun shadows" setting (under Speedville's overhead sun the shadow map alone hid each car's shadow under its body,
  so the cars looked like they were gliding over the road).

## v0.3.3

- Set up the game straight from the original CD image: a `.iso`, a `.zip` containing it (as downloaded from
  abandonware sites) or the mounted CD. Use "Import ISO/ZIP" in the launcher, "Import CD image…" in the first-start
  dialog or `hotrod --import-game <file>`. No Wine, `unshield` or `7z` needed. Picking an installed game folder works
  as before.
- `hotrod-import-iso` (the shell script) is gone; `hotrod --import-game` replaces it.

## v0.3.2

- The "Brain" profile-name cheat gives the "Super Brain" car again; "Invader" gives only the "Invadester", as in
  the original.
- Releases include `HotRod-Unlocked-profile.zip`: a ready-made "Unlocked" profile ($1,000,000, every map location).
- README: screenshots and the list of cheats.

## v0.3.1

- Night: street lamps light the road (parking lot, streets, lakeside); headlights now glow on each car's own lamps
  (they sat in front of the car before) and light the road from there; red tail lights.

## v0.3.0

- Cars sit on the road on Country Road (also the garage test track) and the Drag Strip: their spawn points are 0.57
  above the road; cars now follow the road surface.
- The moving yellow light beam in the middle of the road at the start (unused start-line flare effects) is gone.
- Sun shadows: cars, trees and buildings cast soft shadows (Options > Video > More > More, or the launcher;
  default: the original's blob shadows).
- Time of day: day (original), dusk, night or a day/night cycle; at night every car drives with headlights.
- Port cheat: a new profile named "Unlocked…" starts with every map location and $1,000,000;
  `hotrod --new-profile <name>` creates one from the command line.

## v0.2.2

- Confine mouse works with the SDL 3.2 bundled in the AppImage: a grab requested before the window has focus
  takes effect when it gains focus.

## v0.2.1

- Confine mouse is re-applied only while the window has focus after a live settings change.

## v0.2.0

- In-game graphics settings: Options > Video and a new More page (also from the race pause menu: Esc, then O) with
  renderer, resolution, window mode, VSync, FPS limit, anti-aliasing, anisotropy, fog distance, race HUD layout,
  menu scaling, pause when unfocused and confine mouse. Every change applies at once, including switching between
  OpenGL and Vulkan mid-race; no restart.
- Smooth at any refresh rate: cameras, HUD needles, smoke, flyover, showroom orbit and menu animations interpolate
  between the 60 Hz simulation steps; race results are identical at 30, 60, 144, 240 fps and uncapped.
- Widescreen: loading fade and magazine cover fixed for wide screens; optional HUD at the screen edges.
- F12 screenshots (as in the original), saved to `saves/ScreenShots`.
- Roster test: every car (including cheat cars) rendered and raced on the test track and the drag strip.
- Tested on radeonsi/RADV, llvmpipe/lavapipe and zink, on Wayland and X11.
- Source comments and RE docs name the original functions (`docs/re/symbols.md`).

## v0.1.0

First playable release. Needs your own copy of the original game (installed under Wine, or imported from the CD/ISO
with `hotrod-import-iso`).

- Full single-player game: career from $5,000 through street races, drag events, the King, the Hot Rod Tour and
  magazine covers; Quick Race; garage, part store, used-car lots, paint shop and decals; original menus, music,
  voice tips and sounds.
- OpenGL 4.5 and Vulkan 1.3 renderers (`--renderer opengl|vulkan|auto`, switchable in Options > Video), any
  resolution and aspect ratio (menus pillarboxed, races Hor+), launcher (`hotrod --launcher`).
- Keyboard, gamepads, wheels and pedals with the original controller types and calibration.
- Original profiles (`PlayerProfileNN.cfg`) load and save byte-compatibly; saves import from a Wine install.
- LAN multiplayer (port-native protocol).
- AppImage, Debian package and Arch PKGBUILD.

Known limitations:
- Multiplayer cannot connect to the original Windows game (DirectPlay); the original Internet play (GameSpy) is not
  available.
- A few physics constants are measured from the original rather than derived from its code (documented in
  `docs/re/physics.md`); elapsed times match the original within about 0.15 s at its 60 fps cap. The original's
  frame-time-dependent AI double shift is not reproduced.
- The multiplayer lobby and the magazine screen have no reference capture of the original (see
  `docs/FIDELITY.md`).
