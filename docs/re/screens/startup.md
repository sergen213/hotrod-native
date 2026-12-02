# Start-up flow (process start → main menu)

Not a cpMenu screen. Covers what runs before the first menu frame and the title video.

## 1. Functions

| address | role |
|---|---|
| 0046de10 | game init (reads cfg, profiles, options, video mode, creates the menu system) |
| 00456110 (vtable vt_cpMenuSystem 0x479eac) | menu-system object `g_MenuSystem` (0x4a0b10) C++ ctor: `+0xc4 = 3` (title counter), `+0xe0 = 0.1` (frame dt), `+0xd8/+0xdc = -1.0` |
| 00457da0 | menu-system init: creates all screens, fonts, cursor, ambience; sets current screen 0x00 |
| 004563f0 | DirectPlay lobby-launch check after init |
| 00457140 | menu-system run (per frame); while `g_TitleVideoActive (0x48efdc) != 0` it only calls the title player |
| 00456e40 | title-video player (per frame) |

## 2. Init order (0046de10, decomp.c 73937…)

1. Load `cfg\gameoptions.ini` (tab-delimited; asserts if missing). Lines (comments skipped):
   0 `FULL_SCREEN`, 1 `DATAFILE` (`resource.rod`), 2–4 `RES_WIDTH/HEIGHT/DEPTH`, 5 `TRACK_NAMES`,
   6 `CONTROLLER`, 7 `FORCE_MENUEXIT`.
2. Open the data archive (`srBinIFStream::openZipFile`), `srand(time())`.
3. Profiles: Profile_LoadMaster (0x45fd80) (ProfileMaster), load current profile `g_CurrentProfileIndex` (0x4a174c) (Profile_Load (0x45e970)), Racers_LoadDatabase (0x465940).
4. Sound init, sound table cpGameSounds::loadTable (0x416950) (ui.md §6).
5. Keyboard vfunc +0x24(FULL_SCREEN == 1).
6. Options: cpGameOptions::load (0x416570)(&g_GameOptions (0x4a01d0), "SETTINGS.CFG") (load; defaults come from cpGameOptions::cpGameOptions (0x416260)/cpGameOptions::resetKeyBindings (0x4163b0),
   see options.md). Best times: HiScores_Load (0x426280) reads `HiScores.cfg` (hiscores.md).
7. Video mode from option 5 (0: 800x600x16, 1: 1024x768x16, 2: 800x600x32, 3: 1024x768x32) and option 6
   → Startup_InitDisplay (0x419d60)(&g_Renderer (0x4a0868), opt6, w, h, bpp). The render size is stored in `g_RenderWidth (0x4a086c)/870`.
8. `CONTROLLER` (line 6) if 0..4 overrides option 2 (controller type; -1 = not forced).
   `FORCE_MENUEXIT` (line 7) → `g_RaceGame (0x4bd0ac)[9]`.
9. cpMenuSystem::create (0x457da0)(&g_MenuSystem (0x4a0b10), 1): with `g_MenuPreloading (0x4a0a9c) = 1` it constructs every screen, calls each `enter` once
   and unloads it again (this is why voice-tip auto-plays check `g_MenuPreloading (0x4a0a9c) == 0`), then `g_MenuPreloading (0x4a0a9c) = 0`
   and switches to 0x00 main. Cursor `menu\cursor.tga`, start position (400,200). Fonts: +0xb4 and +0xbc
   both `menu\Font\HotRod01` scale 0.53, +0xb8 scale 0.35 (so +0xb4 and +0xbc render identically).
10. `g_NetConnectionType (0x4a07f0) = 1`; Net_CreateNetworkObject (0x4563f0): create network object; if the game was launched by a DirectPlay lobby
    (cpDPFrame::checkLobbyLaunch (0x40e080), "Launching Lobby") it sets `g_TitleVideoActive (0x48efdc) = 0` (no title video), may create a profile from
    the lobby player name, and if game mode `g_RaceType (0x4a04e8) == 3` switches to 0x19 (multiplayer lobby).
11. Volumes: if option 0xd (sound FX on) == 0 → primary and CD volume 0; else primary = opt 0xe × 1/12,
    CD = opt 0x10 × 1/12 (double k_VolumeScaleOneTwelfth 0x47a040 = 0.083333). (The Sound screen uses ×0.1 instead — sound.md.)

## 3. Title video (00456e40, called from 00457140 while `g_TitleVideoActive (0x48efdc) != 0`; initial value 1)

State: menuSys+0xc4 = counter (starts 3), +0xc8 = video object, +0x4c/+0x50 = joystick-button edge.

Per frame:
1. Poll joystick (Input_PollMouse (0x40b670)). If a joystick is present: button 0 state 0 → +0x4c = 1; state -1 (released)
   with +0x4c set → +0x50 = 1 (release edge).
2. **Skip**: pressed Space (0x39), Esc (0x01) or Enter (0x1c), or the joystick release edge → counter += 1,
   delete the video.
3. If counter <= 3:
   - No video object yet → play sound 0x0f `Title.ogg` if idle (cpGameSounds::playIfIdle (0x4167b0)), set menu ambience volume
     (`+0xcc` sound +0x20c) to 0.1, create the player (VideoPlayer_Construct (0x46c7b0)) for `videos\title.avi`, open (VideoPlayer_Open (0x46c850),
     flag 1). If open fails (VideoPlayer_IsOpen (0x46cad0) == 0): stop 0x0f, ambience volume 1.0 if option 0x2e == 0,
     counter += 1, delete video, `g_TitleVideoActive (0x48efdc) = 0`, **switch to 0x20 splash**, return.
   - Render/advance with time `GetTickCount() * 0.001` s (VideoPlayer_RenderFrame (0x46c980)). When it reports finished: stop 0x0f,
     ambience 1.0 if option 0x2e == 0, counter += 1, delete video.
4. Else (counter > 3): stop 0x0f, ambience 1.0 if option 0x2e == 0, `g_TitleVideoActive (0x48efdc) = 0`, delete video if any.
   The next frame runs the normal menu loop with the current screen (0x00 main).

Because the counter starts at 3, the video plays exactly once; any skip or its end finishes the title.
`_orig/install/videos/title.avi` (12 MB) is the only video. While the title runs, no menu screen is drawn and
the ambience loop is not started (the run loop returns before `add_sound`).

## 4. Resulting flow

```
process start → init (§2) → title.avi + Title.ogg (skippable) → main menu 0x00
                                  └─ title.avi missing → splash 0x20 (10 s / key / click) → main 0x00
lobby launch → (no title) → 0x19 multiplayer lobby when mode 3
main: PLAY GAME → 0x0a profile → (Next) garage 0x0c / shopper cars 0x12 (no car) — profile.md
main: QUICK RACE → race directly (main.md) → loading screen (loading.md)
```

First main-menu frame: the voice tip 0x13 auto-plays once (counter > 3 is now true, main.md §8).

## 5. UNKNOWN

- Video decoder/renderer internals (VideoPlayer_Construct (0x46c7b0)..VideoPlayer_IsOpen (0x46cad0)) and how the frame is scaled.
- Meaning of option 6 (passed to Startup_InitDisplay (0x419d60); display screen forces its numChoices to 1).
- Effect of keyboard vfunc +0x24 (probably DirectInput cooperative level).
