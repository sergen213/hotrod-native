# High scores / "Best Times" (screen 0x1f)

## 1. Header

| item | value |
|---|---|
| screen id | 0x1f |
| vtable | vt_HiScoresMenu 0x479b04 |
| ctor | 0043f290 (backdrop `menu\hiscores\best_times_background.jpg`, `best_times_hit.tga`, `best_times_ref.tga`) |
| slot 0 dtor | 0043f320 |
| slot 1 hover | 0042ffa0 (default) |
| slot 2 drawStatics | 0043f630 (default cpMenu::drawStatics (0x4304a0)) |
| slot 3 click | 0043f640 |
| slot 5 update | 0043f6a0 (Esc → main) |
| slot 6 enter | 0043f6c0 |
| slot 7 frame | 0043f350 (draws the table) |

Entry point: main 0x00 rid 3 (004406f0).

## 2. Art

`BEST_TIMES_REF.REF` 21 records (rids 0–19 = 10 rows × {name, time} cells, rid 20 = Back),
`BEST_TIMES_HIT.HIT` 1 record (Back only).

## 3. Elements (enter 0043f6c0)

| idx | rid | REF rect | image | kind | pick key | opt | blend | on screen |
|---|---|---|---|---|---|---|---|---|
| 0 | 0x14 (20) | (20,517,102,561) | menu\hiscores\best_times_back_roll.jpg (83x45) | rollover | 0xff000000 | 0 | 0 | BACK |

Text-cell rects (no elements, used only as text anchors):

| row | name rid: rect | time rid: rect |
|---|---|---|
| 0 | 0: (138,232,421,248) | 1: (434,232,658,248) |
| 1 | 2: (138,257,421,274) | 3: (434,257,658,274) |
| 2 | 4: (138,282,421,299) | 5: (434,282,658,299) |
| 3 | 6: (138,308,421,324) | 7: (434,308,658,324) |
| 4 | 8: (138,333,421,349) | 9: (434,333,658,349) |
| 5 | 10: (138,357,421,373) | 11: (434,357,658,373) |
| 6 | 12: (138,383,421,400) | 13: (434,383,658,400) |
| 7 | 14: (138,408,421,425) | 15: (434,408,658,425) |
| 8 | 16: (139,433,421,450) | 17: (434,433,657,450) |
| 9 | 18: (139,459,421,475) | 19: (434,459,657,475) |

## 4. Buttons (0043f640; no cpMenu::click (0x4305a0) call)

rid 0x14 → Menu_BackToMain (0x4524d0) → 0x00 main.

## 5. Text fields (frame 0043f350)

For each entry `i = 0 .. count-1` of the best-times list `g_HiScores` (0x4a0a70) (vector of 0x60-byte records
`{char name[80]; double time;}` at +8/+0xc; count = size/0x60), read via HiScores_GetEntry (0x4266b0)(list, i, &name, &time):

| field | x | y | font | format | source |
|---|---|---|---|---|---|
| name | `REF[2i].x0 + 4` | `REF[2i].y0` | +0xb4 (Ui_DrawTextf (0x456520)) | `"%s"` (name passed as the format string itself) | record +0x00 |
| time | `REF[2i+1].x0 + 0x18` (+24) | `REF[2i+1].y0` | +0xb4 | `"%4.2f"` | record +0x50 (double, seconds) |

Left-aligned, no highlighting. Rows with no entry are blank. A name containing `%` would be interpreted as a
printf format (original behaviour).

List maintenance (for context): HiScores_Insert (0x4265d0)(list, name, time) inserts sorted ascending by time (first record
with `time > new` gets the new one before it) and truncates to 10 entries; called from the race finish code
Race_ResultEvent (0x4229d0) with the elapsed time `(+0x278 − +0x268)` when game mode `g_RaceType (0x4a04e8) != 5` (quick races are not
recorded). Loaded at start-up from `HiScores.cfg` (HiScores_Load (0x426280); file format: save/profile doc).

## 6–7. Dynamic images, popups

None.

## 8. Keyboard

Esc (0x01) pressed → 0x00 main (0043f6a0).

## 9. Sounds

Framework only.

## 10. UNKNOWN

- Whether the time is per-track or overall (the list has no track field; one global list).
