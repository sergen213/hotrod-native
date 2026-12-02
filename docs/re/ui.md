# Menu / UI system (HotRod.exe `cpMenu`, `cpMenuSystem`)

Source of truth: `analysis/decomp/HotRod/decomp.c` **plus** `decomp_vtbl.c` — most screen methods
are only reachable through vtables, Ghidra's auto-analysis left them undefined, so
`tools/ghidra/scripts/DecompVtableTargets.py` creates a function at every `.text` pointer in
`.rdata` and decompiles those (573 functions). Run it on a *copy* of `ghidra/HotRod` (project lock).
Per-screen documents: `docs/re/screens/*.md`. Parser: `src/formats/menumap.h`, fonts: `src/formats/font.h`.
Verification tooling: `tools/ui_preview/` (see end).

All menu art is 800x600 (virtual canvas, origin top-left, y down). Every coordinate below is in that space.

## 1. Screen table (`cpMenuSystem`, global object `g_MenuSystem` (0x4a0b10), vtable vt_cpMenuSystem `0x479eac`)

Screens are created once at start-up (cpMenuSystem::create (0x457da0)) and stored in a hash map `id -> cpMenu*`.
`cpMenuSystem::switchScreen (0x456690)(menuSys, id)` switches: unloads the current screen's resources (cpMenu::unloadResources (0x42e3b0)),
sets `current=id` (`+0x30`/`+0x34`) and calls the new screen's vtable slot 6 (*enter*), which
reloads its backdrop/REF/HIT and registers its elements. There is no fade or transition
animation in the switch itself; a screen change is instantaneous (next frame).

| id | screen | class vtable | ctor | enter (slot 6) | backdrop | doc |
|---|---|---|---|---|---|---|
| 0x00 | Main menu | vt_MainMenu 0x479b60 | 00440390 | 00440940 | menu\main\main_background.jpg | screens/main.md |
| 0x01 | Options | vt_OptionsMenu 0x479c08 | 00445f90 | 00446120 | menu\options\options_background.jpg | screens/options.md |
| 0x02 | Controls | vt_ControlsMenu 0x4799f0 | 00435510 | 00436600 | menu\controller\controls_background.jpg | screens/controls.md |
| 0x03 | Display | vt_DisplayMenu 0x479a68 | 00438840 | 00439470 | menu\display\display_background.jpg | screens/display.md |
| 0x04 | Sound | vt_SoundMenu 0x479de4 | 004516e0 | 00451fb0 | menu\sound\sound_background.jpg | screens/sound.md |
| 0x05 | Stats (career race result) | vt_StatsMenu 0x479e34 | 00452500 | 00452eb0 | menu\Stats\stats_background.jpg | screens/stats.md |
| 0x06 | Quick stats (quick race result) | vt_QuickStatsMenu 0x479e5c | 00453680 | 00453a40 | menu\quick stats\quickstats_background.jpg | screens/quickstats.md |
| 0x07 | Credits | vt_CreditsMenu 0x479a40 | 004386b0 | 004387e0 | menu\credits\credits_background.jpg | screens/credits.md |
| 0x09 | Map (street race locations) | vt_MapMenu 0x479b90 | 004410f0 | 00441c10 | menu\map\map_background.jpg | screens/map.md |
| 0x0a | Profile | vt_ProfileMenu 0x479cd0 | 0044afa0 | 0044d090 | menu\profile\profile_background.jpg | screens/profile.md |
| 0x0b | Racers (opponents) | vt_RacersMenu 0x479e84 | 00453b70 | 004548b0 | menu\racers\racers_background.jpg | screens/racers.md |
| 0x0c | Garage (career hub) | vt_GarageMenu 0x479ad0 | 0043a9a0 | 0043df80 | menu\garage\garage_background.jpg | screens/garage.md |
| 0x0d | Last minute tweaks | vt_LastMinuteMenu 0x479b2c | 0043f6f0 | 0043ffb0 | menu\lastminute\lastmin_background.jpg | screens/lastminute.md |
| 0x0e | Dragstrip (event ladder) | vt_DragstripMenu 0x479a94 | 004396f0 | 0043a550 | menu\dragstrip\dragstrip_background.jpg | screens/dragstrip.md |
| 0x0f | Calendar | vt_CalendarMenu 0x4799c8 | 00433290 | 00434b20 | menu\calendar\calendar_background.jpg | screens/calendar.md |
| 0x10 | Paint shop | vt_PaintShopMenu 0x479c38 | 004461b0 | 00447bf0 | menu\paintshop\paint_background.jpg | screens/paintshop.md |
| 0x11 | Parts store | vt_PartStoreMenu 0x479c9c | 00448d30 | 0044a090 | menu\partstore\parts_background.jpg | screens/partstore.md |
| 0x12 | Auto shopper: cars | vt_ShopperCarsMenu 0x479d44 | 0044d320 | 0044df80 | menu\shopper_cars\shopper_cars_background.jpg | screens/shopper.md |
| 0x13 | Auto shopper: parts | vt_ShopperPartsMenu 0x479d6c | 0044e750 | 0044f3e0 | menu\shopper_parts\…background.jpg | screens/shopper.md |
| 0x14 | Auto shopper: events | vt_ShopperEventsMenu 0x479d94 | 0044f810 | 00450630 | menu\shopper_events\…background.jpg | screens/shopper.md |
| 0x15 | Auto shopper: Hot Rod (HR) | vt_ShopperHrMenu 0x479dbc | 00450ab0 | 00451360 | menu\shopper_hr\shopper_hr_background.jpg | screens/shopper.md |
| 0x16/0x17/0x18 | Multiplayer setup: host (mode 0) / internet (mode 1, IP entry) / LAN (mode 2, session search) | vt_MpSetupMenu 0x479be0 | 00444ab0, 00444b90(1), 00444b90(2) | 00445c00 | menu\multiset\multiset_background.jpg | screens/multiplayer.md |
| 0x19 | Multiplayer lobby | vt_MpLobbyMenu 0x479bb8 | 00441dd0 | 004442d0 | menu\multiplayer lobby\multilobby_background.jpg | screens/multiplayer.md |
| 0x1d | Career (magazine covers / events intro) | vt_CareerMenu 0x479eb8 | 00459530 | 00459f40 | menu\career\career_background.jpg | screens/career.md |
| 0x1e | Magazine (cover viewer) | vt_MagazineMenu 0x479a18 | 00438380 | 00438620 | (none: cover image) | screens/magazine.md |
| 0x1f | High scores ("best times") | vt_HiScoresMenu 0x479b04 | 0043f290 | 0043f6c0 | menu\hiscores\best_times_background.jpg | screens/hiscores.md |
| 0x20 | Splash (only when `title.avi` fails to open) | vt_SplashMenu 0x479e0c | 004522b0 | 004524e0 | menu\splash\splash.jpg | screens/splash.md |

Non-cpMenu UI: start-up / title video (screens/startup.md), loading screen (screens/loading.md),
in-race HUD (screens/hud.md).

Ids 0x08 and 0x1a–0x1c are never registered (UNKNOWN whether ever referenced).

Globals: `g_MenuPreloading` (0x4a0a9c) = 1 while the menu system is being built at start-up (cpMenuSystem::create (0x457da0)), 0 after;
it suppresses once-per-session voice tips and other enter-time work during that pre-pass.
`g_MenuLeftClicked` (0x4a0b60) (= menuSys+0x50) is the left-click edge flag; some screens read/clear it directly.

### cpMenu vtable layout (base vt_cpMenu `0x479934`)

| slot | offset | role | default |
|---|---|---|---|
| 0 | +0x00 | scalar deleting dtor | 0042e1a0 |
| 1 | +0x04 | `hover(key, dx, dy)`: draw rollover of the element under the cursor | 0042ffa0 |
| 2 | +0x08 | `drawStatics()`: draw conditional static elements | 004304a0 |
| 3 | +0x0c | `click(key)`: button action (only called when key != 0) | pure |
| 4 | +0x10 | `postCursor(key)` | no-op 0042e190 |
| 5 | +0x14 | `update()`: per-frame keyboard/timer logic, called at end of input update (cpMenuSystem::updateInput (0x456720)) | no-op |
| 6 | +0x18 | `enter()`: (re)load resources + register elements | pure |
| 7 | +0x1c | `frame(key)`: per-frame draw of dynamic content (text, 3D, popups) | no-op |
| 8 | +0x20 | after `flipFrame` | no-op |
| 9 | +0x24 | after unlock, before endFrame (3D car render in garage/paint) | no-op |
| 10 | +0x28 | back / Esc handler | 0x430bd0 |

### Frame order (0x457140, cpMenuSystem::run, every frame)

0. While `g_TitleVideoActive` (0x48efdc) is set (title video) only the video is played (cpMenuSystem::playTitleVideo (0x456e40)); see screens/startup.md.
1. Update sound; ensure the menu ambience loop (`LONG_MENU_AMBIENT.OGG`, `+0xcc`) is playing.
   Its volume is 1.0, or 0.1 when game option 0x2e is non-zero (cpMenuSystem::create (0x457da0)).
2. Input update (cpMenuSystem::updateInput (0x456720)) then current screen slot 5 `update()`.
3. Clear to white, lock back buffer, blit backdrop opaque at (0,0).
4. `key = hitKey(hitTest(mouseX, mouseY))` (see §3).
5. slot 2 `drawStatics()`; slot 1 `hover(key,0,0)`; slot 7 `frame(key)`.
   If the screen changed during these calls, the new screen's backdrop + the three calls are redone.
6. Cursor `menu\cursor.tga` (32x32 RGBA) alpha-blended with its top-left at the mouse position
   (unless the cursor is hidden: `+0x5c`).
7. slot 4 `postCursor(key)`.
8. If a left click happened this frame and `key != 0`: play sound 1 (`ButtonClick.WAV`, not restarted if
   already playing, cpGameSounds::playIfIdle (0x4167b0)) and call slot 3 `click(key)`.
9. Unlock, slot 9, endFrame, slot 8, flip.

## 2. REF / HIT files (`*_REF.REF`, `*_HIT.HIT`)

Precomputed caches of rectangle scans of the colour maps `*_ref.tga` and `*_hit.tga`
(800x600 RGB, black background, one solid-colour rectangle per region). At runtime the game only
reads the binaries; the TGAs are re-scanned and the binaries rewritten only when the dev flag
`g_MenuScanRefFlag` (0x4a0a94) is set (cpMenu::scanRefs (0x42ed50) = scan REF, 0x42f390 `cpMenu::scanBackHits` = scan HIT).

File name: take the TGA path, replace the `.tga`/`.TGA` extension with `.REF` (resp. `.HIT`)
(cpMenu::loadRefs (0x42e7a0) / cpMenu::loadBackHits (0x42ea50); the archive is case-insensitive: `menu\main\main_ref.tga` ->
`MENU/MAIN/MAIN_REF.REF`). Count = file size / 20; no header.

Record (20 bytes, little-endian):

| off | type | field |
|---|---|---|
| 0 | u32 | x0 (left, inclusive) |
| 4 | u32 | y0 (top, inclusive) |
| 8 | u32 | x1 (right, inclusive) |
| 12 | u32 | y1 (bottom, inclusive) |
| 16 | u32 | REF: uninitialised garbage (heap pointer bytes) — ignore. HIT: `pixel << 8`, bytes `00 B G R`* |

\* every shipped HIT is greyscale (B=G=R), so channel order cannot be told from data.

Scan algorithm (identical for both; reproduces all 56 shipped files that have a colour map (60 files total) on rects and
HIT values, verified by `tools/ui_preview` logic, see §8): iterate `y = 0 .. h-3`, `x = 1 .. w-3`
(row-major, so record order = top-to-bottom, left-to-right of top-left corners). Pixel "set" = non-black;
out-of-image reads are unset. A pixel is a top-left corner when it is set, the pixel above is unset (or y=0),
the pixel left is unset, and the pixels right and below are set. Bottom = walk down from (x,y) while set;
right = walk right along the bottom row while set. Record `{x, y, right, bottom}`.

Stale extras not used by the game: `CONTROLLER/CONTROL_REF.REF`, `CONTROL_HIT.HIT` (the game loads
`controls_*`). `SPLASH_*` have no TGA (single rect (48,535)-(162,591)).

### Meaning

- **REF** rect index = **rid** ("reference id"). Each element is drawn with its image's top-left at
  `REF[rid].(x0,y0)`; image size normally equals the rect size (checked by `tools/ui_preview/compose.py`).
- **HIT** rects are hotspots. Hit test (cpMenu::hitTest (0x42fc90)): first record (file order) with
  `x0<=mx<=x1 && y0<=my<=y1` returns its value `v`, else 0.
  **Pick key** = `(v & 0xffff0000) << 8` (cpMenuSystem::run (0x457140), cpMenu::findElementByPickKey (0x42feb0)), i.e. `byte[18] << 24` —
  the grey level in the top byte. Buttons are registered with pick keys like `0xff000000`,
  `0xfc000000`, …: the HIT TGA paints buttons in greys 0xff, 0xfc, 0xf8, … (usually step 4; magazine uses 0xfb).

## 3. Elements (`cpMenu` +0x44 vector of pointers to 0x1c-byte records)

Vector layout: +0x48 data, +0x4c capacity, +0x50 count. Element index = registration order (popups
include). REF rects live at +0x54 (data) / +0x58 (cap) / +0x5c (count), HIT rects at +0x60/+0x64/+0x68.
Screens often print text at `REF[rid].(x0,y0)` (+(4,4) is common) and several rewrite an element's rid
at runtime to draw it in list slots. After `cpMenuSystem::switchScreen` (0x456690) switches, callers poke fields of the new
screen through `g_CurrentScreen` (0x4a0b40) (= menuSys+0x30, current screen), e.g. last-minute return id `+0x3b0`.

```
struct Element { u32 rid; u32 pickKey; u32 optVar; u32 optValue; u32 optDir; u32 blend; Surface* img; };
```

| registration | signature | meaning |
|---|---|---|
| rollover cpMenu::addRollover (0x430bf0) | `(img, rid, pickKey, optVar, optDir, blend)` | button; pickKey must be non-zero and unique per screen (asserts) |
| static cpMenu::addStatic (0x430620) | `(img, rid, optVar, optValue, blend)` | overlay with pickKey 0 |
| popup cpMenu::addPopup (0x430890) | `(img, bool* visibleFlag, kind, x, y)` | modal popup (§4); also consumes one element index (`+0x50`), so later element indices shift by one — screens that index elements directly rely on this |

Images are JPG or TGA loaded via the archive (Ui_LoadImage (0x42f980)). `blend=0`: opaque blit (surface vfunc
0x7c); `blend!=0`: alpha blend with alpha 1.0 (vfunc 0x74, uses TGA alpha).

- Static draw (slot 2, cpMenu::drawStatics (0x4304a0)): draws every element with `pickKey==0 && optVar!=0 &&
  options[optVar] == optValue` at `REF[rid]`. Statics registered with `optVar==0` are only drawn
  manually by screen code (often at explicit coordinates via cpMenu::drawElementAt (0x430230) `drawAt(elem,x,y)`).
- Hover (slot 1 default cpMenu::hover (0x42ffa0)): looks up the element by pick key; if the key differs from the
  last hovered *registered* key (`+0x370`, reset to 0 only by `enter`, cpMenu::enter (0x42e2f0)) plays sound 3
  (`MouseOver.WAV`) — so leaving a button to empty space and coming back does not replay it; draws the
  element at `REF[rid]+(dx,dy)` (cpMenu::drawElement (0x430050), which itself alpha-blends when `blend != 0`).
- Click: generic part cpMenu::click (0x4305a0) — if the element has `optVar != 0` it cycles game option `optVar`
  (`optDir==0`: `value=(value+1)%numChoices`, else `value-1` wrapping) and the click is consumed.
  Otherwise the screen's `click` switches on `element.rid` — **the button id used by screen code is
  the rid**, not the pick key.

Game options (`cpGameOptions` at `g_GameOptions` (0x4a01d0), pairs `{numChoices,value}` at `+4+8*i`; get cpGameOptions::get (0x416690),
cycle cpGameOptions::cycle (0x4166a0), define cpGameOptions::define (0x416700); defaults in cpGameOptions::resetKeyBindings (0x4163b0) and its caller). Indices used by the
menu framework (full list: screens/options.md §10): 0x2e = menu background sound reduced (ambience volume 0.1 instead of 1.0), 0x2f = voice tips off (suppresses sounds
0x13–0x1e), 2 = controller type (2 = gamepad drives the cursor). 0x12–0x2d are key bindings
(DirectInput scan codes). Others: see per-screen docs.

## 4. Popups (`cpMenu` +0x374 vector of 0x1c-byte records)

`{vtbl, bool* visible, kind, isPaper, elementIndex, x, y}`. `isPaper = 1` when the image path contains
`"shopper_"` (string s_ShopperPrefix 0x48a0bc; the newspaper-style shopper popups). A popup is active while `*visible != 0`; the first
active one is drawn at `(x,y)` (cpMenu::drawPopup (0x430f00)) and blocks hover/click of the screen (Menu_IsPopupBlocking (0x431050) returns 1).

- `kind == 0` (message / OK): dismissed by Esc, any key, or any click (Menu_PollPopupAnswer (0x431190)); answer = yes.
- `kind != 0` (Yes/No): two buttons relative to the popup origin (bounds inclusive, Menu_IsPopupBlocking (0x431050)):
  YES `dx∈[76,144], dy∈[71,104]`, NO `dx∈[246,314], dy∈[70,104]`. While hovered the 68x32 roll image is
  drawn opaque at `(x+76, y+71)` resp. `(x+246, y+70)` (offsets from the disassembly at Menu_IsPopupBlocking+0x94 0x4310e4/Menu_IsPopupBlocking+0xbc 0x43110c;
  the decompiler drops the x add): `generic\popup_yes_roll.JPG`/`popup_no_roll.JPG` (g_PopupYesRollImg (0x4a0b30)/34) or,
  for paper popups, `popup_paper_yes_roll.JPG`/`popup_paper_no_roll.JPG` (g_PopupPaperYesRollImg (0x4a0b38)/3c). A click on
  YES injects key `Y` (DIK 0x15), on NO key `N` (0x31) (Menu_PollPopupAnswer (0x431190)); `Y` -> answer yes, `N` -> answer no.
  On answer `*visible = 0` and the screen reads `{popupIndex+1, yes/no}` (Menu_PollPopupAnswer (0x431190) out-params).
  The first out-param is already the first visible popup's index+1 before it is answered; screens use
  it to block their own keys while a popup is open.

Popup art is 400x110 (most) or ~485x166 (stats). `popup_paper_ok_roll.JPG` exists for paper OK popups.

## 5. Text / fonts

Two font classes. Glyph files: `menu\Font\HotRod01\NNN.tga` (NNN = decimal ASCII, 033–126), 32-bit
RGBA TGAs, 32 px tall (widths 7–32), near-black art (RGB <= 40) with alpha: menu text is dark;
the colour is baked into the art (cpFont2D does no tinting). At scale 0.53 glyphs are 16 px tall, at 0.35 11 px. Also
key-name glyphs (`f1.tga`…`enter.tga`, `up_arrow.tga`…) drawn as images on the controls screen.

### cpFont2D (menu text; cpFont2D::cpFont2D (0x413020) ctor, cpFont2D::load (0x4132e0) load, cpFont2D::draw (0x413140) draw, cpFont2D::width (0x413280) width)

- Load: for codes 0x21–0x3b, 0x3f–0x5b, 0x5d–0x7e load `"%s\%03u.tga"` (so `<`, `=`, `>`, `\` are
  **not** loaded although `060/061/062/092.TGA` exist) and rescale the surface to
  `(trunc(w*sx), trunc(h*sy))` (cpFont2D::loadGlyph (0x413070); `ftol` = truncation).
- The menu system owns three fonts (cpMenuSystem::create (0x457da0)): `+0xb4` and `+0xbc` scale 0.53 (identical), `+0xb8` scale 0.35.
  Printf-style helpers draw with them: Ui_DrawTextf (0x456520) (font +0xb4), Ui_DrawTextfSmall (0x4565e0) (+0xb8),
  Ui_DrawTextfAlt (0x456580) (+0xbc): `(menuSys, x, y, fmt, ...)`, 1024-byte buffer. Ui_GetTextfWidth (0x456640) = width of
  formatted text in font +0xb4.
- Draw `(x,y)` = top-left of the first glyph; for each byte:
  space -> `x += width('t')`; tab -> `x += 10*width('t')`; CR/LF -> ignored (no line break);
  unloaded code -> skipped, no advance; else alpha-blit the glyph at `(x, y)` and `x += glyphWidth`.
  Glyphs `g j p q y` are drawn at `y + trunc(0.15*glyphHeight)` (descender drop; constant -0.15 at
  0x477e68). No kerning, no per-glyph bearing: advance = scaled image width.
- Width (cpFont2D::width (0x413280)): sum of glyph widths, but a space counts `width('A')` (inconsistent with draw,
  which uses 't'); tabs/unknowns count 0. Right/centre alignment is done by callers with this width.

### cpFont3D (cpFont3D::printText (0x413a90).., load path `"menu\Font\HotRod01\0%u.tga"`)

Pool of 256 square 3D letter quads drawn by a HUD camera (vertical FOV 60°, at (0,0,-0.7)); the `0%u`
pattern loads codes 44–59 and 63–90 (`044.tga`…`090.tga`: `,`–`;` and `?`–`Z`, no lower case). Used by the race HUD; see screens/hud.md §2.

## 6. Sounds and voice tips (`cpGameSounds`, `g_GameSounds` (0x4a0358), 31 slots, table cpGameSounds::loadTable (0x416950))

Play cpGameSounds::play (0x416820)(id) (restarts if playing; ids 0x13–0x1e suppressed when option 0x2f != 0),
play-if-idle cpGameSounds::playIfIdle (0x4167b0), stop cpGameSounds::stop (0x416900). Files are in `sounds/` (rod) / `ogg/` (install).

| id | file | use |
|---|---|---|
| 0 | LOADING.WAV | loaded but never played |
| 1 | ButtonClick.WAV | any button click |
| 2 | KeyHit.WAV | typing |
| 3 | MouseOver.WAV | hover enters a new button |
| 5 | Revs.WAV | |
| 6 / 7 | Lose_Race.WAV / Win_Race.WAV | |
| 8–11 | Start_1/2/3/GO.WAV | start lights |
| 0x0c | RubberStamp.WAV | shopper stamps |
| 0x0d | Work_On_It.WAV | garage work |
| 0x0e | Engine_Damage.wav | |
| 0x0f | Title.ogg | title music |
| 0x10–0x12 | bullet_time_enter/inside/exit.wav | |
| 0x13 | Welcome_Screen.ogg | voice tip: main menu |
| 0x14 | Garage_Screen.ogg | voice tip: garage |
| 0x15 | Hot_Rod_Drag_Tour.ogg | voice tip |
| 0x16 | Last_Minute_Tweaks.ogg | voice tip: last minute |
| 0x17 | Opponent_Screen.ogg | voice tip: racers |
| 0x18 | Paint_Car_Screen.ogg | voice tip: paint shop |
| 0x19 | Parts_Store.ogg | voice tip: parts store |
| 0x1a | Profile_Screen.ogg | voice tip: profile |
| 0x1b | Racing_Events.ogg | voice tip |
| 0x1c | Shopper.ogg | voice tip: shopper |
| 0x1d | Skip_to_Race_Day.ogg | voice tip |
| 0x1e | Starting_a_Race.ogg | voice tip |

The `ogg/*_Screen.ogg` etc. (10–27 s) are Dave McClelland voice tips, not music. Menu music is the
`LONG_MENU_AMBIENT.OGG` loop. Each screen with a voice tip plays it from its voicetip button
(`generic\voicetip.jpg`/`voicetip_roll.jpg`, 55x55) and some auto-play it once per profile (flag in profile +0x15c, save.md) guarded by
global flags (e.g. main menu MainMenu_Update (0x440560): id 0x13 once `g_Profile_VoiceTipPlayed` (0x4a0d8c); last-minute enter LastMinute_Enter (0x43ffb0):
id 0x16 once `g_VoiceTipPlayed_LastMinute` (0x4a0dc0)); navigation buttons stop the screen's tip (cpGameSounds::stop (0x416900)). Exact triggers
per screen: see the screen docs.

## 7. Input

Menu-system input state (menuSys `g_MenuSystem` (0x4a0b10) + offset): mouse x/y `g_MenuMouseX` (0x4a0b4c)/`b50` (+0x3c/+0x40),
mouse delta `b54`/`b58` (+0x44/+0x48), left held `b5c` (+0x4c), left click edge `b60` (+0x50),
right held `b64` (+0x54), right click edge `b68` (+0x58), cursor hidden `b6c` (+0x5c), cursor frozen
`b48` (+0x38, set during slider/rotate drags: deltas still update but the cursor does not move),
frame dt `g_MenuFrameDt` (0x4a0bf0) (double, clamped to 0.1 s).

- Mouse: relative DirectInput deltas x2 added to the cursor; clamped to
  `[0, 799-cursorW] x [0, 599-cursorH/2]`. Left click = button release edge (`+0x50`), right = `+0x58`.
- Gamepad (option 2 == 2): stick moves the cursor scaled by frame time; dead zone UNKNOWN (see controls.md).
- Keyboard interface `g_Keyboard` (0x4bd0b0) (vtable vt_MenuKeyboard 0x47a04c): +0x04 `pending(dik)` = a press is pending and not
  yet consumed; +0x0c `consume(dik)` returns the pending press and clears it (only the first check in a
  frame sees it); +0x08 `inject(dik)` queues a press. DIK->char table App_Construct (0x46ec70) (screens/controls.md §9a). Common keys: Esc (1) = back, Enter (0x1c) = default action, `Y`/`N` for popups.
  Per-screen keys are in slot 5 `update()`.

## 8. Verification tooling (`tools/ui_preview/`)

- `extract_elements.py` parses `decomp*.c` and writes `analysis/ui/elements.json`: every element
  registration (function, kind, image, args).
- `compose.py` composes each screen (backdrop + rollovers + option-bound statics at `REF[rid]`) into
  `analysis/ui_preview/<id>_<name>_all.png` and a debug view `_refs.png` (REF rects green with rid,
  HIT rects red with pick-key byte); prints elements whose image size differs from `REF[rid]`
  (those are manually positioned or popups). Expected residue (8): calendar voice-tip art is 55x55 in a
  56x56 rect, and the multiset enter function registers different rids per mode (the compositor applies
  all branches to every mode).
