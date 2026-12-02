# Fidelity audit vs the original game

Every reference screenshot in `analysis/reference/screens/` (1024x768 captures of the original under Wine, see
`manifest.tsv`) is reproduced in the port by replaying the manifest as a self-test scenario, captured on OpenGL and
Vulkan, and diffed.

## Method

```
python3 tools/refcompare/refcompare.py gen          # analysis/fidelity/{flow,extra}_{opengl,vulkan}.json
scripts/test-private.sh build-X bash -c 'for f in flow_opengl extra_opengl flow_vulkan extra_vulkan; do
    build-X/src/app/hotrod --self-test analysis/fidelity/$f.json > analysis/fidelity/$f.log 2>&1; done'
python3 tools/refcompare/refcompare.py compare      # analysis/fidelity/report.tsv + diff/<screen>.png
```

- Menus and loading screens are compared full-window; 3D views (race, showroom) use the original's 800x600
  top-left viewport. The port image is resized to the reference size.
- RMSE is over 0..255 RGB. Each `diff/<screen>.png` shows reference | GL | |diff| and blank | VK | |diff|.
- Randomness: the original seeds `srand(time)`, so dealer cars, paint colours, used-part deals, racers, the event
  week and opponents differ between any two runs. These screens are judged on layout, text, fonts, colours and
  behaviour, not RMSE. The flow pins the reproducible cases (career seed giving the same Country Road racer, the
  blown air filter).
- Race ETs in the screenshots are not comparable: the reference captures ran uncapped (~1200 fps), and the
  original's frame-coupled physics runs ~3 s slower there. At the 60 fps cap the port matches the original
  (stock test track 23.37 vs 23.30 s; six AI opponents within 0.15 s; `tests/data/re/reference_runs.json`,
  `PhysicsReference.*`).

GL and VK agree on every screen (max 0.1 RMSE apart).

## Results

| Screen | RMSE GL | RMSE VK | Status |
|---|---:|---:|---|
| apitrace_garage | 22.6 | 22.5 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| apitrace_race | 51.2 | 51.2 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| awards | 4.5 | 4.5 | match |
| calendar | 5.0 | 5.0 | match |
| calendar_event | 9.9 | 9.9 | match |
| calendar_skip_popup | 4.6 | 4.6 | match (new reference); event week random |
| controls | 7.8 | 7.8 | match |
| credits | 1.3 | 1.3 | match |
| display | 7.3 | 7.3 | match; resolution list is the port's own mode list |
| dragstrip | 20.7 | 20.7 | fixed (placing showed D.Q. before qualifying); event name random |
| garage | 25.6 | 25.6 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_after_blown | 24.5 | 24.5 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_after_paint | 17.7 | 17.7 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_after_testtrack | 23.6 | 23.6 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_after_tt02 | 23.2 | 23.2 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_blown_part_selected | 20.5 | 20.5 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_body | 20.6 | 20.6 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_chassis | 22.2 | 22.2 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_part_selected | 24.9 | 24.9 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_race_blocked_blown | 20.4 | 20.4 | fixed reference: the on-blocks popup stays until a key/click (`fa_garage_race_blocked.mkv`); port matches; car random |
| garage_reloaded | 24.2 | 24.2 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_sellcar_popup | 23.3 | 23.3 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| garage_viewcar | 53.6 | 53.6 | fixed (orbit camera/FOV); remaining = random car model/colour |
| hiscores | 7.4 | 7.4 | fixed (best times recorded); port ETs differ (physics) |
| intro_title_logo | 3.0 | 3.0 | match (video decode/scaling noise) |
| intro_title_video | 61.6 | 61.6 | match; fast camera move, ±1 video frame alignment dominates RMSE |
| intro_valusoft_video | 16.1 | 16.1 | match (video decode/scaling noise) |
| intro_video2 | 12.3 | 12.3 | match (video decode/scaling noise) |
| lastminute | 1.5 | 1.5 | match |
| main_menu | 1.6 | 1.6 | match |
| map | 1.0 | 1.0 | match |
| moisdne_created | - | - | match |
| moisdne_garage | - | - | match |
| moisdne_map | - | - | match |
| moisdne_map_tier4 | - | - | match |
| moisdne_racers_lake | - | - | match |
| moisdne_registered | - | - | match |
| moisdne_shopper_events | - | - | match |
| moisdne_skip_popup | - | - | match |
| moisdne_typing | - | - | match |
| mp_host | 3.7 | 3.7 | match (new reference) |
| mp_internet | 2.0 | 2.0 | match (new reference) |
| mp_lan | 1.0 | 1.0 | match (new reference) |
| multiplayer | 3.7 | 3.7 | match |
| multiplayer_next_returns_main | 106.3 | 106.3 | env difference: port hosts the lobby; under Wine DirectPlay fails and Next returns to the main menu |
| options | 1.1 | 1.1 | match |
| paintshop | 32.7 | 32.7 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| paintshop_decal | 34.4 | 34.4 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| paintshop_standard | 33.9 | 33.9 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| partstore | 18.3 | 18.3 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| partstore_buy_popup | 17.1 | 17.1 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| profile | 1.4 | 1.4 | match |
| profile_created | 4.5 | 4.5 | match |
| profile_from_garage | 5.1 | 5.1 | match |
| profile_new_popup | 2.1 | 2.1 | match |
| profile_save_popup | 7.0 | 7.0 | match |
| profile_saved | 17.4 | 17.4 | fixed reference: the popup stays until a key/click (Wine video `analysis/reference/audio/fa_profile_saved_popup.mkv`); port matches; profile rows differ (save state) |
| profile_typing_name | 2.9 | 2.9 | match |
| quickstats_dnf | 5.6 | 5.6 | match |
| quickstats_lost | 20.1 | 20.1 | layout match; ETs/opponent from physics + RNG |
| race_flyover_country | 55.9 | 55.9 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| race_flyover_quick | 41.4 | 41.4 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| race_flyover_testtrack | 45.8 | 45.8 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| race_in_progress_country | 46.0 | 46.0 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| race_in_progress_quick | 53.2 | 53.2 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| race_in_progress_testtrack | 31.0 | 31.0 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| race_loading | 3.7 | 3.7 | match |
| race_tree_country | 41.0 | 41.0 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| race_tree_quick | 42.3 | 42.3 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| race_tree_testtrack | 31.6 | 31.6 | HUD fixed (tach needle); remaining = random cars/opponent, physics ET, flyover/tree phase |
| racers | 14.6 | 14.6 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| racers_selected | 10.3 | 10.3 | match |
| shopper_cars | 34.2 | 34.2 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| shopper_cars_buy | 30.3 | 30.3 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| shopper_cars_namecar | 30.3 | 30.3 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| shopper_cars_namecar_typed | 30.5 | 30.5 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| shopper_cars_selected | 33.7 | 33.7 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| shopper_cars_sold | 33.3 | 33.3 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| shopper_cars_view | 49.1 | 49.1 | fixed (orbit camera/FOV); remaining = random car model/colour |
| shopper_events | 18.2 | 18.2 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| shopper_parts | 31.7 | 31.8 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| sound | 1.2 | 1.2 | match |
| splash_when_no_title_video | 1.2 | 1.2 | match |
| stats_career_blew_part | 34.1 | 34.1 | layout match; ETs/opponent from physics + RNG |
| stock_STOCKB_garage | 18.0 | 18.0 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| stock_STOCKB_profile | 6.9 | 6.9 | match |
| stock_STOCKB_shopper | 32.4 | 32.4 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| stock_STOCKC_garage | 25.0 | 25.0 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| stock_STOCKC_profile | 8.7 | 8.7 | match |
| stock_STOCKC_shopper | 32.6 | 32.6 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| stock_STOCKE_garage | 24.4 | 24.4 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |
| stock_STOCKE_profile | 10.0 | 10.0 | match |
| stock_STOCKE_shopper | 33.4 | 33.4 | layout match; random content (srand(time): car, colour, deals, parts, racers, event week) |

## Fixed in this audit

- OK popups ("PROFILE SAVED.", garage "up on blocks"): settled with timed Wine captures (own harness copy,
  `analysis/reference/audio/fa_*.mkv`): both stay until a key or click, exactly as the port does. The old
  references were taken before the click had registered; both were retaken (manifest `# fidelity-audit` rows).
- Voice tips were "once per process" in the port; the original keeps the once-flags in the **profile**
  (`voiceTipPlayed`, profile +0x15c, e.g. g_Profile_VoiceTipPlayed (0x4a0d8c) = [0] main menu, saved with it). Wine audio capture:
  a profile that had heard the welcome/profile tips got neither after a restart, while its first garage visit
  still played the garage tip. All ten screens now use `MenuSystem::claimVoiceTip(index)` on the loaded profile
  (`src/ui/menu.{h,cpp}`, `src/ui/screens/{main,profile}.cpp`, `src/career_ui/{garage,lastminute,paintshop,
  partstore,hub_calendar,hub_map,hub_racers,hub_shopper}.cpp`, removed `GarageTips`/`HubState` flags).
- Drag strip CURRENT STANDING showed "D.Q." before qualifying; Career_GetDragPlacement (0x4193f0) returns 1st for stage 0 before the
  qualified check (`src/game/career.cpp`, `tests/data/re/race_rules.json`, `tests/unit/game_rules.cpp`).

- Race HUD: the tach needle was never visible (drawn in the same pass before the cluster quad). The cluster now
  draws in its own pass, and the needle material (srShader 0x80c533, SRC_ALPHA/ONE + alpha test) maps to an
  unblended alpha-tested wedge as in the D3D8 trace (`frame_race` @5540916). `src/race/hud.cpp`,
  `src/scene/model.cpp`.
- Showroom (dealer "View car", garage "View car"): camera reimplemented from `Showroom_Update` (0x41dce0) — orbit radius 1.65
  around SPAWNPOINT01, polar 60°, FOV 65°, auto spin 5.5°/s, stick sets spin; car placed at the spawn location
  without the spawn rotation. `src/race/view.{h,cpp}`, `src/race/race_mode.{h,cpp}`.
- Best times: finished non-quick races were never inserted into the high-score table (reference shows both test
  track runs). `src/race/race_mode.{h,cpp}` (`RaceServices::recordHiScore`), `src/app/game_app.cpp`.
- Reference `race_loading.png` was a frame of the previous stats screen; replaced with the loading screen frame.
- Showroom camera tilt: stick Y (port: analog MenuDown − MenuUp, ×1000 = DirectInput lY range) moves the polar
  angle by 2·lY·dt, clamped 40..80° (`Showroom_Update` (0x41dce0)). `src/race/race_mode.{h,cpp}`.
- Race-start loading fade timing (see Sounds and transitions). `src/formats/cmx.cpp`.
- Self-test ops for the audit: `audio_events` (`src/ui/selftest_ops.cpp`, event log in `src/audio/game_sounds.{h,cpp}`),
  `race_drive.showroom_action`, `ui_title`, `ui_loading` (`src/ui/selftest_ops.cpp`), `race_drive.watch_flyover`
  (`src/race/selftest_ops.cpp`).

## Sounds and transitions

Every `cpGameSounds` call site in HotRod.exe (103 `call` sites of play 0x416820 / play-if-idle cpGameSounds::playIfIdle 0x4167b0 /
stop 0x416900 / ambience cpMenuSystem::create 0x457da0 / cpMenuSystem::leaveMenus 0x457430, found by disassembly because several functions are missing from the
Ghidra dump) was matched to its port counterpart:

| Trigger (original) | Port | Status |
|---|---|---|
| ButtonClick (1) on a registered click, MouseOver (3) on hover change, KeyHit (2) typing (garage name, MP chat) | ui/menu.cpp, career_ui/garage.cpp, net_ui | match |
| Title.ogg (0x0f) with the title video, stopped on skip/end; ambience not started during the video | ui/menu.cpp | match |
| Voice tips auto-played once per **profile** on first entry (profile voiceTipPlayed flag + not during menu init): main 0x13 (titleCounter > 3), profile 0x1a, garage 0x14, parts 0x19, paint 0x18, shopper *parts* page 0x1c, calendar 0x1b, racers 0x17, map 0x1e, last minute 0x16 | MenuSystem::claimVoiceTip | fixed (was once per process) |
| Voice-tip buttons replay their tip; navigation buttons stop it (calendar also stops 0x1d/0x1b, racers too) | per-screen code | match |
| RubberStamp 0x0c (events + Hot Rod shopper), Work_On_It 0x0d (garage), Start_1 beep 8 (MP setup) | career_ui, net_ui | match |
| Race: Revs 5 at start unless test track, tree Start_3/2/1/GO (10/9/8/11), Win 7 / Lose 6 per result event, Engine_Damage 0x0e on breakdown, bullet time 0x10–0x12; menu ambience stopped at race start, restarted on leave | race/session.cpp, race_mode.cpp | match |

Wine audio capture (`analysis/reference/audio/fa_menu_flow.flac` + `_actions.log`, PulseAudio null sink recorded
as float32 because Wine plays the stream at −84 dB): ButtonClick on every click, MouseOver on hover changes,
Garage_Screen on the first garage visit, Shopper on the Parts Galore page (not Auto Deals), Racing_Events on
the calendar, RubberStamp on event registration, Win_Race at the 30 s timeout of an idle quick race — all as in
the port. Welcome/Profile tips: once per profile (see Fixed).

Regression test: `tests/selftest/audio_triggers.json` (op `audio_events` reads the new `GameSounds` event log:
title, skip, welcome tip, profile tip once per profile, stops, race start/finish, jump-start DQ).

Transitions: menu screen changes are instantaneous in the original (ui.md) and the port. The race-start loading
fade (HUD_BlackFade_01) was wrong: the port held the picture opaque until t 30 because a key without material
fields was treated as a sample; the original interpolates 20 → 40 through it (race start video
`runs/qr01/run.mkv`, slow-then-fast fade). Fixed in `src/formats/cmx.cpp`.

## Remaining known differences

| Area | Difference | Reason |
|---|---|---|
| Race ETs | port ≈ 24 s on the test track for every stock car, original 28–30 s | physics tuning (physics owner). |
| Race flyover / tree phase | camera position at the same wall-clock time differs by ~0.5–1 s | reference times are measured from a video, HUD-appear detection lag. |
| Multiplayer Next | port hosts the lobby; Wine returns to the main menu | DirectPlay unavailable under Wine. |
| Display options | resolution list | port lists its own modes. |
| Screens without a reference | MP lobby (0x19), magazine (0x1e) | lobby: DirectPlay fails under Wine; magazine: needs earned covers (a won Hot Rod Tour). |
| Voice tips in Wine audio | a tip may be missing from a capture | flags are per profile (see Fixed); captures made with a profile that had already heard the tip have no tip — expected. |
