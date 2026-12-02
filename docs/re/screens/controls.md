# Controls (screen 0x02)

## 1. Header

| item | value |
|---|---|
| screen id | 0x02 |
| vtable | vt_ControlsMenu 0x4799f0 |
| ctor | 00435510 (backdrop `menu\controller\controls_background.jpg`, `controls_hit.tga`, `controls_ref.tga`) |
| slot 0 dtor | 00435740 |
| slot 1 hover | 0042ffa0 (default) |
| slot 2 drawStatics | 004357a0 |
| slot 3 click | 00435d40 |
| slot 5 update | 004365a0 |
| slot 6 enter | 00436600 |
| slot 7 frame | 00435a30 (key capture) → 00437180 (binding list) |
| helpers | 00437fd0 (poll controller input), 004380f0 (bind controller input), 00438090 (find controller input bound to an action), 004163b0 (default bindings), 00438830 (→ options) |

Entry point: options 0x01 rid 2 (00446050).

Member state: +0x384..+0x3b0 = 12 dword "capturing" flags (one per action, `k_NumControlActions` (0x48a630) = 12);
+0x3b4 = capture active; +0x3bc = list scroll offset (0..2); +0x3c0.. = hash DIK → element index of a key-name
glyph image.

## 2. Art

`CONTROLS_REF.REF` 40 records, `CONTROLS_HIT.HIT` 30 records. (`CONTROL_REF/HIT` are stale and unused.)

## 3. Elements (enter 00436600, registration order)

| idx | rid | REF rect | image | kind | pick key | blend | on screen |
|---|---|---|---|---|---|---|---|
| 0 | 0 | (66,188,166,211) | controls_joystick_roll.JPG | static optVar 0 (manual) | — | 0 | "Joystick" selected |
| 1 | 0xe | (55,213,168,234) | controls_gamepad_roll.JPG | static (manual) | — | 0 | "Gamepad" selected |
| 2 | 1 | (182,188,267,210) | controls_wheel_roll.JPG | static (manual) | — | 0 | "Wheel" selected |
| 3 | 0xf | (182,213,268,234) | controls_none_roll.JPG | static (manual) | — | 0 | "None" selected |
| 4–13 | 4–13 | (515+20k,192,530+20k,223), k=0..9 | controls_bar1..10.jpg (16x32), `sprintf("menu\controller\controls_bar%d.jpg", rid-3)` | static (manual) | — | 0 | sensitivity bars |
| 14–42 | 0 | — | menu\Font\HotRod01\ f1…f12, ctrl, alt, shift, space, tab, up_arrow, dn_arrow, lt_arrow, rt_arrow, pgup, pgdn, ins, home, del, end, bksp, enter `.tga` | static (manual), blend 1 | — | 1 | key-name glyph images |
| 43 | 0 | as idx 0 | controls_joystick_roll.JPG | rollover | 0xff000000 | 0 | Joystick |
| 44 | 0xe | as idx 1 | controls_gamepad_roll.JPG | rollover | 0xf8000000 | 0 | Gamepad |
| 45 | 1 | as idx 2 | controls_wheel_roll.JPG | rollover | 0xfc000000 | 0 | Wheel |
| 46 | 0xf | as idx 3 | controls_none_roll.JPG | rollover | 0xf4000000 | 0 | None |
| 47 | 2 | (470,191,508,224) | controls_minus_arrow_roll.JPG | rollover | 0xf0000000 | 0 | sensitivity "−" |
| 48 | 3 | (716,191,754,224) | controls_plus_arrow_roll.JPG | rollover | 0xc4000000 | 0 | sensitivity "+" |
| 49 | 0x16 | (553,324,589,392) | controls_up_arrow_roll.jpg | rollover | 0x9c000000 | 0 | list scroll up |
| 50 | 0x1d | (553,394,589,462) | controls_down_arrow_roll.jpg | rollover | 0x98000000 | 0 | list scroll down |
| 51 | 0x27 | (326,521,442,552) | controls_default_roll.JPG | rollover | 0x94000000 | 0 | DEFAULT KEYS |
| 52 | 0x26 | (27,499,114,547) | controls_back_roll.JPG | rollover | 0x90000000 | 0 | BACK |

Glyph-image hash (+0x3c0, built in enter): DIK → element index

| DIK | key | idx | DIK | key | idx |
|---|---|---|---|---|---|
| 0x3b–0x44 | F1–F10 | 14–23 | 0xc8 | Up | 31 |
| 0x57 | F11 | 24 | 0xd0 | Down | 32 |
| 0x58 | F12 | 25 | 0xcb | Left | 33 |
| 0x1d | L-Ctrl | 26 | 0xcd | Right | 34 |
| 0x38 | L-Alt | 27 | 0xc9 | PgUp | 35 |
| 0x2a | L-Shift | 28 | 0xd1 | PgDn | 36 |
| 0x39 | Space | 29 | 0xd2 | Insert | 37 |
| 0x0f | Tab | 30 | 0xc7 | Home | 38 |
| | | | 0xd3 | Delete | 39 |
| | | | 0xcf | End | 40 |
| | | | 0x0e | Backspace | 41 |
| | | | 0x1c | Enter | 42 |

Binding-list cells (REF only, no elements). Row *r* = 0..9 (HIT keys of the left cells: c0, bc, ba, b8, b4, b0,
ac, a8, a4, a0; right cells have no HIT):

| row | label rid (left, `k_ControlsLabelRids` (0x48a6bc)) | key rid (right) | label rect |
|---|---|---|---|
| 0 | 16 | 17 | (217,262,380,285) / (382,262,545,285) |
| 1 | 18 | 19 | y 287–310 |
| 2 | 20 | 21 | y 312–335 |
| 3 | 23 | 24 | y 337–360 |
| 4 | 25 | 26 | y 362–385 |
| 5 | 27 | 28 | y 387–410 |
| 6 | 30 | 31 | y 412–435 |
| 7 | 32 | 33 | y 437–460 |
| 8 | 34 | 35 | y 462–485 |
| 9 | 36 | 37 | y 487–510 |

(left x 217–380, right x 382–545 for every row.)

## 4. Actions and option variables

Bindable actions (`k_ControlActionOptionIdx` (0x48a634) option index, `k_ControlActionLabels` (0x48a664) label), default DIK (cpGameOptions::resetKeyBindings (0x4163b0)):

| action | label | option | default key |
|---|---|---|---|
| 0 | Accelerate | 0x12 | 0x11 W |
| 1 | Steer Left | 0x13 | 0x1e A |
| 2 | Steer Right | 0x14 | 0x20 D |
| 3 | Brake | 0x16 | 0x39 Space |
| 4 | Boost | 0x1f | 0x30 B |
| 5 | Escape | 0x21 | 0x01 Esc |
| 6 | Shift Up | 0x1b | 0x12 E |
| 7 | Shift Down | 0x1c | 0x10 Q |
| 8 | ScreenShot | 0x22 | 0x58 F12 |
| 9 | Switch Cam | 0x1a | 0x3b F1 |
| 10 | Slo-Motion | 0x19 | 0x32 M |
| 11 | Skip Key | 0x23 | 0x3d F3 |

Other defaults set by cpGameOptions::resetKeyBindings (0x4163b0) (not shown on this screen): 0x15 = 0x1f S, 0x17 = 0x3c F2, 0x18 = 0x19 P,
0x1d = 0x2e C, 0x1e = 0x22 G, 0x20 = 0x0f Tab. Controller inputs (value = bound action's option index):
0x24 button1 = 0x12 (Accelerate), 0x25 button2 = 0x1b (Shift Up), 0x26 button3 = 0x1f (Boost),
0x27 button4 = 0x16 (Brake), 0x28–0x2b buttons 5–8 = 0 (none), 0x2c up = 0x12, 0x2d down = 0x16.

Controller type = option 2: 0 none, 1 joystick, 2 gamepad, 3 wheel. Sensitivity = option 3 (0..9, default 5).

## 5. Buttons (click 00435d40)

If capture is active (+0x3b4) the generic option handler is skipped and **every registered button is ignored**;
only the unregistered bar/row cells below work. Otherwise cpMenu::click (0x4305a0) first (no optVars → never consumes).

| rid / key | behaviour |
|---|---|
| rid 0 (Joystick) | option 2 = 1 |
| rid 1 (Wheel) | option 2 = 3 |
| rid 0xe (Gamepad) | option 2 = 2 |
| rid 0xf (None) | option 2 = 0 |
| rid 2 (−) | if option 3 != 0: option 3 −= 1 (cpGameOptions::cycle (0x4166a0) dir 1) |
| rid 3 (+) | if option 3 < 9: option 3 += 1 |
| rid 0x16 (up) | if scroll > 0: scroll −= 1 |
| rid 0x1d (down) | if scroll < 2: scroll += 1 |
| rid 0x26 (Back) | → 0x01 options |
| rid 0x27 (Default Keys) | clear capture flags, cpGameOptions::resetKeyBindings (0x4163b0) (restore all key + controller bindings above), +0x3b4 = 0 |
| HIT keys 0xec,0xe8,0xe4,0xe0,0xdc,0xd8,0xd4,0xd0,0xcc,0xc8 (bars 1..10) | cancel capture if active; option 3 = bar index 0..9 |
| HIT keys 0xc0,0xbc,0xba,0xb8,0xb4,0xb0,0xac,0xa8,0xa4,0xa0 (rows 0..9) | clear all capture flags; flag[scroll + row] = 1; +0x3b4 = 1 (start capture for that action) |

The selection (none/joystick/gamepad/wheel) and sensitivity take effect immediately (option values).

## 6. Drawing

### drawStatics 004357a0
1. Selected controller type image: option 2 = 0 → idx 3 (None) at REF[0xf]; 1 → idx 0 (Joystick) REF[0];
   2 → idx 1 (Gamepad) REF[0xe]; 3 → idx 2 (Wheel) REF[1]. Opaque.
2. Sensitivity: bars idx 4 … 4 + option 3 (i.e. `option3 + 1` bars, 1..10) at their REF rects, opaque.
3. Default statics (none).

### Binding list 00437180 (every frame, after capture handling; arg `cap` = index of the capturing action, or 13 when none)

`blink = sin(GetTickCount() * 0.01)` (double k_BlinkTickScale 0x4796a8 = 0.01; period ≈ 628 ms). For each visible row
`r = 0..9`, action `a = r + scroll`, `v = option[actionOpt[a]]`, label cell `L = REF[leftRid[r]]`,
key cell `K = REF[leftRid[r] + 1]`:

1. Label `actionLabel[a]` at `(L.x0 + 4, L.y0 + 4)`, font +0xbc if `r == cap` (compares the **unscrolled** row
   with the action index), else +0xb4. Both fonts are identical (startup.md), so no visible difference.
2. If `a == cap` and `blink <= 0`: skip the key column for this row (blinking while capturing).
3. Key name at `(K.x0 + 4, K.y0 + 4)`:
   - `v` in the glyph-image hash → that image alpha-blended (vfunc 0x74, alpha 1.0) at its native size;
     `w = imageWidth + 4`.
   - else if `actionOpt[a] == 0x21` (Escape action) → text `"Esc"`, font +0xb4; `w = width("Esc") + 4`.
   - else → `"%c"` with the character the keyboard DIK→char table (§9a) gives for `v` (0 if absent), font +0xb4;
     `w = width + 4`.
4. Controller suffix (font +0xb4) at `x = trunc(K.x0 + w)`, `y = K.y0 + 4`, by option 2 and
   `c = Controls_FindOptionForAction (0x438090)(actionOpt[a])` (first of options 0x24..0x2b, then 0x2c, 0x2d whose value equals the action
   option; 0 = none):

| type | c = 0x24..0x2b | 0x2c | 0x2d | extra |
|---|---|---|---|---|
| 1 joystick | `" & Button%d"`, n = c − 0x23 (1..8) | `" & JoyUp"` | `" & JoyDown"` | — |
| 2 gamepad | 0x24 `" & PadA"`, 0x25 `" & PadB"`, 0x26 `" & PadX"`, 0x27 `" & PadY"`, 0x28 `" & PadL"`, 0x29 `" & PadR"`, 0x2a `" & Button7"`, 0x2b `" & Button8"` | `" & PadUp"` | `" & PadDown"` | action 1 always `" & PadLeft"`, action 2 always `" & PadRight"` (checked before `c`) |
| 3 wheel | 0x24 `" & WheelA"`, 0x25 `" & WheelB"`, 0x26 `" & WheelC"`, 0x27 `" & WheelX"`, 0x28 `" & WheelY"`, 0x29 `" & WheelZ"`, 0x2a `" & WheelL"`, 0x2b `" & WheelR"` | `" & R.Pedal"` | `" & L.Pedal"` | — |
| 0 none | nothing | | | |

## 7. Key / button capture (frame 00435a30)

For the first action `i` (0..11) whose capture flag is set:
1. `old = option[actionOpt[i]]`.
2. Controller: Controls_PollControllerCapture (0x437fd0) polls device `g_InputSystem` (0x4906a0): if an axis device is present, Y < 0 → 0x2c, Y > 0 → 0x2d
   (raw value, no dead zone in this code); else first pressed button 0..7 → 0x24 + n. If non-zero:
   Controls_AssignActionCode (0x4380f0)(code, actionOpt[i]) clears every option 0x24..0x2d that currently holds `actionOpt[i]`, then
   `option[code] = actionOpt[i]`; clear all capture flags, +0x3b4 = 0; return (no list drawn this frame).
3. Keyboard: for DIK k = 0..255 except 1 (Esc can never be bound): if `pressed(k)` and (k has a glyph image, or
   the DIK→char table maps k to a char c whose glyph is loaded in font +0xb4 (Ui_FontHasGlyph (0x4134d0))): clear capture
   flags, +0x3b4 = 0, `option[actionOpt[i]] = k` (later keys in the same frame overwrite).
4. Swap: if the new value differs from `old`, every **other** action whose option equals the new value gets `old`.
After the loop: Esc pressed → clear capture flags, +0x3b4 = 0. Then draw the list (§6).

## 8. Keyboard (update 004365a0)

Esc pressed: capture active → cancel capture; else → 0x01 options.

## 9. Sounds

Framework only (click 1 also for bar/row cells since their HIT keys are non-zero; hover sound 3 only on
registered rollovers).

## 9a. Keyboard object facts (App_Construct (0x46ec70), vtable vt_MenuKeyboard 0x47a04c)

Key state byte `+0x36[dik]`: set to 1 by the input poll (MenuKeyboard_Poll (0x46d850)) on a press edge, cleared on release.
vfunc +0x04 (0046e810) = `state != 0` (pending press, not consumed); +0x0c (0046e830) = return `state != 0`
**and clear it** (consume); +0x08 (0046e850) = set state (inject). So a press is seen by exactly one `+0x0c`
call; later `+0x0c` calls in the same frame return false (Esc in update cancels capture, the frame's Esc check
then sees nothing).

DIK → char table (`+0x248` hash, entries `{next, u8 dik, u8 char}`), built in App_Construct (0x46ec70):

| chars | DIKs |
|---|---|
| `1`–`9`, `0` | 0x02–0x0a, 0x0b |
| `A`–`Z` (uppercase) | A 1e, B 30, C 2e, D 20, E 12, F 21, G 22, H 23, I 17, J 24, K 25, L 26, M 32, N 31, O 18, P 19, Q 10, R 13, S 1f, T 14, U 16, V 2f, W 11, X 2d, Y 15, Z 2c |
| `;` `'` `,` `.` `-` `=` `[` `]` `\` `/` | 27, 28, 33, 34, 0c, 0d, 1a, 1b, 2b, 35 |
| keypad `.` `0`–`9` | 53; 0 52, 1 4f, 2 50, 3 51, 4 4b, 5 4c, 6 4d, 7 47, 8 48, 9 49 |

`=` and `\` have no loaded font glyph (ui.md §5), so those two keys cannot be bound (Ui_FontHasGlyph (0x4134d0) returns 0).
Keys in neither this table nor the glyph-image hash (e.g. right Ctrl/Alt/Shift, Caps Lock, keypad operators)
cannot be bound. Keypad digits display as the plain digit.

## 10. UNKNOWN

- Native sizes of the key-glyph TGAs (drawn unscaled; read the files).
- How race code consumes options 0x24–0x2d and sensitivity (input/physics doc).
