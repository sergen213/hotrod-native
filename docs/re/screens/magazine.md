# Magazine cover viewer (id 0x1e)

| item | value |
|---|---|
| class vtable | vt_MagazineMenu 0x479a18 |
| ctor | 00438380 (backdrop path `+0x16c` set to "" — no fixed backdrop; HIT/REF paths) |
| dtor (slot 0) | 00438410 |
| hover (slot 1) | 0042ffa0 (default) |
| drawStatics (slot 2) | 0043f630 (thunk to default 004304a0) |
| click (slot 3) | 00438440 |
| update (slot 5) | 00438690 |
| enter (slot 6) | 00438620 |
| frame (slot 7) | 00454020 (no-op) |
| helpers | 00438560 load cover, 00438520 free backdrop |

Entry point: Career screen covers thumbnail rid 20 (00459e20 case 0x14), only when
covers count `g_Profile_MagazineCoverCount` (0x4a0d84) (profile +0x154) != 0.
`MAGAZINE_REF.REF` 3 records, `MAGAZINE_HIT.HIT` 3 records.

State: `+0x384` current cover index (0-based).

## Backdrop = saved cover

Magazine_LoadCoverBackdrop (0x438560) (if `g_Profile_MagazineCoverCount (0x4a0d84) != 0`): frees the previous backdrop, formats
`sprintf(+0x16c, "%s\COVER%i.JPG", g_Profile_Dir (0x4a0d5c), +0x384)` — `g_Profile_Dir` (0x4a0d5c) = profile +0x12c
(profile directory string) — loads it through the archive file manager and decodes it
(Ui_LoadImage (0x42f980)) as the screen backdrop (`+0x04`). Asserts if the file is missing.

Cover files are produced at race end in Race_UpdateScene (0x41cca0) (0x41d11f..0x41d161): when the result flag
`+0x0c == 1` and `g_Profile_MagazineCoverCount (0x4a0d84) < 10`, it composes `"%s\COVER%i.JPG"` (profile dir, index = old count)
with the overlay template `menu\magazine\magazine_%02i.tga` (count+1; shipped in
`_orig/install/covers/menu/magazine/magazine_01..10.tga`, 800x600 RGBA: cover frame with a transparent
window for the race screenshot; the arrows, the hint text and the Back button art are baked into the
template), increments `g_Profile_MagazineCoverCount` (0x4a0d84), and hands both names to Magazine_ComposeCoverImage (0x467a40) (screenshot composition, renderer;
not part of this screen). Max 10 covers.

## Elements (enter 00438620)

`+0x384 = 0`; Magazine_LoadCoverBackdrop (0x438560); reload REF (cpMenu::loadRefs (0x42e7a0)) and HIT (cpMenu::loadBackHits (0x42ea50)); then:

| rid | REF rect | image | kind | pick key | blend | on screen |
|---|---|---|---|---|---|---|
| 0 | (13,457,85,495) | magazine\magazine_leftarrow_roll.jpg | rollover | 0xff000000 | 0 | previous cover |
| 1 | (132,457,204,495) | magazine\magazine_rightarrow_roll.jpg | rollover | 0xfc000000 | 0 | next cover |
| 2 | (69,549,140,588) | magazine\magazine_back_roll.jpg | rollover | 0xfb000000 | 0 | Back |

HIT: identical rects to REF, greys 0xff, 0xfc, 0xfb (note 0xfb, not the usual step of 4).
Only rollovers are drawn; the un-hovered arrow/back art comes from the cover template.

## Click (00438440) — after generic cpMenu::click (0x4305a0)

| rid | action |
|---|---|
| 0 | `idx -= 1`; if `idx < 0`: `idx = g_Profile_MagazineCoverCount (0x4a0d84) - 1`; reload cover |
| 1 | `idx += 1`; if `idx == g_Profile_MagazineCoverCount (0x4a0d84)`: `idx = 0`; reload cover |
| 2 | switch to Career 0x1d |

## Keyboard (update 00438690)

Esc (DIK 1) -> Career 0x1d. No text, no popups, no sounds besides the framework click/hover sounds.

## UNKNOWN

- Exact composition of the cover JPG (screenshot placement/scale under the template) is in Magazine_ComposeCoverImage (0x467a40) (renderer).
- Condition that sets the race-result flag `+0x0c == 1` in Race_UpdateScene (0x41cca0) (owned by race/game RE).
