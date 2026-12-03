# Changelog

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
