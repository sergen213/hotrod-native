# Splash (screen 0x20)

## 1. Header

| item | value |
|---|---|
| screen id | 0x20 |
| vtable | vt_SplashMenu 0x479e0c |
| ctor | 004522b0 (backdrop `menu\splash\splash.jpg`, `splash_hit.tga`, `splash_ref.tga`) |
| slot 0 dtor | 00452340 |
| slot 1 hover | 0042ffa0 (default) |
| slot 2 drawStatics | 004304a0 (default) |
| slot 3 click | 00454020 (empty) |
| slot 5 update | 004523a0 |
| slot 6 enter | 004524e0 — cpMenu::enter (0x42e2f0) (load backdrop/REF/HIT), timer double +0x388 = 0 |
| slot 7 frame | 00452370 |
| helper | 004524d0 = switch to 0x00 |

Entry point: only the title-video player cpMenuSystem::playTitleVideo (0x456e40) switches here, and only when `videos\title.avi`
cannot be opened (VideoPlayer_IsOpen (0x46cad0) returns 0) — see startup.md. In a normal run the splash is never shown.

## 2. Art

`menu\splash\splash.jpg` 800x600, drawn opaque. `SPLASH_REF.REF` 1 record (48,535,162,591),
`SPLASH_HIT.HIT` 1 record same rect, pick key 0xff. No TGA sources exist for these.

## 3. Elements

None registered. The HIT rect returns key 0xff, so a click inside it plays sound 1 (ButtonClick) via the
framework and calls the empty click; hover finds no element (no MouseOver sound, nothing drawn).

## 4. Buttons / actions

None; leaving is done by update/frame:

| trigger | function | target |
|---|---|---|
| timer `+0x388 += frameDt` reaches `>= 10.0` s (double 0x476d90) | 00452370 | 0x00 main |
| any newly pressed key that is in the keyboard DIK→char table (digits, letters, punctuation, keypad digits; controls.md §9a): loop DIK 0..255, `+0x04` pending and in table → consumed with `+0x0c` | 004523a0 | 0x00 |
| pressed Space 0x39, Backspace 0x0e, Esc 0x01 or Enter 0x1c | 004523a0 | 0x00 |
| mouse click flag `g_MenuLeftClicked (0x4a0b60) != 0` (cleared) | 004523a0 | 0x00 |

## 5–7. Text, dynamic images, popups

None.

## 8. Timers

10.0 s auto-advance, measured with the menu frame delta (`g_MenuFrameDt` (0x4a0bf0), clamped to 0.1 s per frame when the
raw delta exceeds 0.1, cpMenuSystem::run (0x457140)).

## 9. Sounds

None of its own. The menu ambience loop starts on the first non-video menu frame (cpMenuSystem::run (0x457140)).

## 10. UNKNOWN

None.
