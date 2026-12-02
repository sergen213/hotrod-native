# Credits (screen 0x07)

## 1. Header

| item | value |
|---|---|
| screen id | 0x07 |
| vtable | vt_CreditsMenu 0x479a40 |
| ctor | 004386b0 (backdrop `menu\credits\credits_background.jpg`, `credits_hit.tga`, `credits_ref.tga`) |
| slot 0 dtor | 00438740 |
| slot 1 hover | 0042ffa0 (default) |
| slot 2 drawStatics | 0043f630 (default cpMenu::drawStatics (0x4304a0)) |
| slot 3 click | 00438770 |
| slot 5 update | 00438810 (Esc → options) |
| slot 6 enter | 004387e0 |
| slot 7 frame | 0042e190 (no-op) |

Entry point: options 0x01 rid 3 (00446050).

## 2. Art

Backdrop `menu\credits\credits_background.jpg` 800x600 — the complete credits text is baked into this image
(static page, no scrolling). `CREDITS_REF.REF` 1 record, `CREDITS_HIT.HIT` 1 record.

## 3. Elements (enter 004387e0)

| idx | rid | REF rect | image | kind | pick key | opt | blend | on screen |
|---|---|---|---|---|---|---|---|---|
| 0 | 0 | (7,503,106,563) | menu\credits\credits_back_roll.jpg (100x61) | rollover | 0xff000000 | 0 | 0 | BACK |

## 4. Buttons (00438770)

cpMenu::click (0x4305a0) first (no optVar → never consumes). rid 0 → Menu_SwitchToOptions (0x438830) → 0x01 options.

## 5–7. Text, dynamic images, popups

None.

## 8. Keyboard

Esc (0x01) pressed → 0x01 options (00438810 → Menu_SwitchToOptions (0x438830)).

## 9. Sounds

Framework only.

## 10. UNKNOWN

None.
