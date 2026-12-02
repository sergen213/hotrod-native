# Sound (screen 0x04)

## 1. Header

| item | value |
|---|---|
| screen id | 0x04 |
| vtable | vt_SoundMenu 0x479de4 |
| ctor | 004516e0 (backdrop `menu\sound\sound_background.jpg`, hit/ref TGAs) |
| slot 0 dtor | 00451770 |
| slot 1 hover | 0042ffa0 (default) |
| slot 2 drawStatics | 004517a0 |
| slot 3 click | 00451a80 |
| slot 5 update | 00438810 (Esc → options) |
| slot 6 enter | 00451fb0 |
| slot 7 frame | 00454020 (empty) |

Entry point: options 0x01 rid 0 (00446050).

Working copy (global, not per screen): `g_SoundSfxLevel` (0x48e614) u16 = SFX level `S`, `g_SoundCdLevel` (0x48e616) u16 = CD level `C`.

## 2. Art

`SOUND_REF.REF` 29 records, `SOUND_HIT.HIT` 29 records (same rects).

## 3. Elements (enter 00451fb0)

| idx | rid | REF rect | image | kind | pick key | blend | on screen |
|---|---|---|---|---|---|---|---|
| 0–9 | 2–11 | (89+20k,274,104+20k,305), k=0..9 | sound_lbar1..10.jpg (16x32) | static (manual) | — | 0 | Sound FX bars |
| 10 | 0x18 | (253,323,284,354) | sound_check1_roll.jpg (32x32) | static (manual) | — | 0 | "Sound FX off" ticked |
| 11–20 | 0xe–0x17 | (508+20k,275,523+20k,306) | sound_rbar1..10.jpg | static (manual) | — | 0 | CD Audio bars |
| 21 | 0x19 | (670,327,701,358) | sound_check2_roll.jpg | static (manual) | — | 0 | "CD Audio off" ticked |
| 22 | 0x1a | (563,444,591,472) | menu\display\display_advanced_select.TGA | rollover | 0x28000000 | 1 | "Disable Menu Background Sounds" tick |
| 23 | 0x1b | (563,479,591,507) | menu\display\display_advanced_select.TGA | rollover | 0x20000000 | 1 | "Disable voicetip playback" tick |
| 24 | 0 | (44,273,82,306) | sound_leftminus_roll.jpg | rollover | 0xff000000 | 0 | Sound FX − |
| 25 | 1 | (290,273,328,306) | sound_leftplus_roll.jpg | rollover | 0xa8000000 | 0 | Sound FX + |
| 26 | 0xc | (463,274,501,307) | sound_rightminus_roll.jpg | rollover | 0xa0000000 | 0 | CD Audio − |
| 27 | 0xd | (709,274,747,307) | sound_rightplus_roll.jpg | rollover | 0x48000000 | 0 | CD Audio + |
| 28 | 0x1c | (13,515,97,558) | sound_back_roll.jpg | rollover | 0x30000000 | 0 | BACK |

Unregistered HIT keys: SFX bars f8,f0,e8,e0,d8,d0,c8,c0,b8,b0 (bar 1..10); CD bars 98,90,88,80,78,70,68,60,58,50;
SFX-off box 0x40 (rid 24 rect); CD-off box 0x38 (rid 25 rect). Hovering rids 0x1a/0x1b shows the tick image
(default hover), the boxes for options 0xd/0xf have no hover.

Enter also: `S = option 0xe`, `C = option 0x10`; `sndSetPrimaryVolume(option0xe * 0.1)`,
CD volume Audio_SetCdVolume (0x42dff0)(g_CdAudio (0x4a0a90), option0x10 * 0.1) (clamped to [0,1]) — regardless of the on/off options.

## 4. Buttons (click 00451a80)

First prints debug `"value: 0x%x\n"` to srOut (no UI effect), then cpMenu::click (0x4305a0) (no optVars).

By rid (registered elements other than 0, 1, 0xc, 0xd):

| rid | behaviour |
|---|---|
| 0x1a | option 0x2e toggled; menu ambience (`g_MenuSound (0x4a0bdc)+0x20c`) volume = 1.0 if now 0, else 0.1 |
| 0x1b | option 0x2f toggled (voice tips 0x13–0x1e suppressed when 1) |
| 0x1c | → 0x01 options |

All other keys (incl. rids 0, 1, 0xc, 0xd) go through a pick-key switch:

| key | effect |
|---|---|
| 0xff (SFX −) | if S != 0: S −= 1 |
| 0xa8 (SFX +) | S += 1, clamp 9 |
| 0xf8,f0,e8,e0,d8,d0,c8,c0,b8,b0 | S = 0,1,…,9 |
| 0xa0 (CD −) | if C != 0: C −= 1 |
| 0x48 (CD +) | C += 1, clamp 9 |
| 0x98,90,88,80,78,70,68,60,58,50 | C = 0,1,…,9 |
| 0x40 (SFX off box) | option 0xd toggled; if now on: option 0xe = S, `sndSetPrimaryVolume(S*0.1)` |
| 0x38 (CD off box) | option 0xf toggled; if now on: option 0x10 = C, CD volume `C*0.1` |

Then always:
- option 0xd == 0 → `sndSetPrimaryVolume(0)`; else if `S != option 0xe` → option 0xe = S, volume `S*0.1f`.
- option 0xf == 0 → CD volume 0; else if `C != option 0x10` → option 0x10 = C, CD volume `C*0.1`.

So while a channel is "off", its bar clicks change only the working copy, which is committed when switched back
on.

## 5. Text fields

None.

## 6. Dynamic images (drawStatics 004517a0)

1. CD bars: idx 11 … 11 + option 0x10 (`option+1` bars).
2. SFX bars: idx 0 … option 0xe.
3. option 0xd == 0 → idx 10 (SFX-off tick) at REF[0x18].
4. option 0xf == 0 → idx 21 (CD-off tick) at REF[0x19].
5. option 0x2e != 0 → idx 22 at REF[0x1a]; option 0x2f != 0 → idx 23 at REF[0x1b] (alpha).
6. Default statics (none).

Bars reflect the options, not the working copy, so with a channel off the bar does not move when clicked.
Options 0xe/0x10 have 12 choices but this UI keeps them in 0..9 (`option+1` = 1..10 bars).

## 7. Popups

None.

## 8. Keyboard

Esc pressed → 0x01 options (00438810).

## 9. Sounds

Framework only; volume changes apply immediately (primary = all DirectSound effects, CD = music channel
`g_CdAudio` (0x4a0a90)).

## 10. UNKNOWN

- Start-up applies volumes with factor 1/12 (startup.md) but this screen uses 0.1; which one the race uses is
  for the audio doc.
