# Displayed strings

Source: `analysis/decomp/HotRod/strings.tsv`, game strings 0x488080–0x4902f0. The format is
`address 'text'` → the function that uses it.

Almost all menu text (titles, button labels, popups, bracket art, shopper blurbs) is **baked
into JPG/TGA art** under `menu/**`, not stored as strings. A reimplementation renders those
images. The only runtime text is the formatted strings below, drawn with the menu font
(`menu/Font`, see ui.md).

The ~700 path strings, ~70 asserts/diagnostics and engine debug prints are not listed, except
where a player can see them.

## Garage / part info panel

| Addr | String | User |
|---|---|---|
| 0x48bc14 | `Durability: %d of %d` | 0x43c52f, 0x43c865 (part panel) |
| 0x48bc2c | `Value: $%d` | 0x43c4cb, 0x43c801 |
| 0x48bc38 | `InstallTime: %3.1f hours` | 0x43c467, 0x43c79d |
| 0x48bbf8 | `%4.2fmph` | 0x43cea7 (car best speed) |
| 0x48bc0c | `--.--` | No time yet (0x43cbd7, 0x454100, 0x459da8, 0x443304) |
| 0x488388 / 0x488380 / 0x488378 / 0x488370 | `Excellent` / `Good` / `Fair` / `Poor` | Handling label `FUN_00406920` (economy.md thresholds) |
| 0x488324 | `Default Car Name` | Car ctor/rename default |
| 0x48aeec | `%d of %d` | 0x44326a, 0x443581 (shelf/page counter) |

## Calendar / events / shopper

| Addr | String | User |
|---|---|---|
| 0x48bbe0 | `Week %d Day %d Hour %d` | Calendar, racers, garage headers |
| 0x48de1c | `Week: %d` | Shopper events / HR page |
| 0x48a2e0 / 0x48a2d4 / 0x48a2c8 / 0x48a2bc / 0x48a2b0 | `20-22 sec.` / `15-20 sec.` / `12-15 sec.` / `sub 12 sec.` / `sub 10 sec.` | Bracket labels (calendar `FUN_00433350`, drag menu `FUN_004397c0`) |
| 0x48f1b8 / 0x48f1ac / 0x48f1a0 / 0x48f194 | `20 - 22 sec` / `15 - 20 sec` / `12 - 15 sec` / `sub 12 sec` | Career screen `FUN_00459…` (no sub-10 variant) |
| 0x48f800..0x48f90c | 14 event titles (game.md table) | `FUN_00463b90` |
| 0x48b398 | `Qualify` | Drag menu |
| 0x48b3a8 | `Stage %d` | Drag menu |
| 0x48d068 | `$%d  %d hours` | Paint shop price/time (two spaces) |
| 0x48aef8 | `$%d` (format used for prices/money) | Shopper lists |

## Career / stats screens

| Addr | String | User |
|---|---|---|
| 0x48f1dc | `%04.2f` | Best ET (career) |
| 0x48f1ec | `%d hours` | Career |
| 0x48ea98 | `%4.2f mph` | Stats screen |
| 0x48ea88 | `%s (Cur: $%d)` | Race result: money line |
| 0x48ea6c | `$%d (Cur: $%d)` | Race result: winnings |
| 0x48ea54 | `$%d Damage (Cur: $%d)` | Collision penalty |
| 0x48ea7c | `lost car` | Pink-slip loss |
| 0x48ea44 | `+%d (Cur: %d)` | Respect gained |
| 0x489c0c | `%4.2f` | ET in HUD/results |
| 0x489bfc | `%05.1f` | HUD speed |
| 0x489c20 | `YOUR CAR` | HUD label |

## Racers screen

| Addr | String |
|---|---|
| 0x48edcc | `%s - Part(%s)` |

## Multiplayer results / lobby (player-visible)

| Addr | String |
|---|---|
| 0x489b60 | `: %2i.%02i %s` |
| 0x489b58 | `: DNF` |
| 0x489b7c | `(Winner)` |
| 0x48c5c0 | `%s wins $%d` |
| 0x48c5b8 | `Judge` |
| 0x48c5f8 | `System` |
| 0x48c600 | `The players are racing.` |
| 0x48c5dc | `Please wait for a moment.` |
| 0x48c5d0 | `Host: %s` |
| 0x48c9a0 | `No Session Found` |
| 0x488918 | `%s has joined the the game!!!` |
| 0x48873c | `%s's Game` |
| 0x488664 | `Internet TCP/IP` |
| 0x4888a4 | `This profile does not have a car selected!` |

GameSpy query values: `Standard`, `Track 01`–`Track 04`, `Test Track`, `Bonus Track` (0x489350..0x489398).

## Controls (options → controller)

Action names (table 0x48a664):

- `Accelerate`, `Steer Left`, `Steer Right`, `Brake`, `Boost`, `Escape`
- `Shift Up`, `Shift Down`, `Switch Cam`, `Slo-Motion`, `Skip Key`

Binding suffixes:

| Group | Suffixes |
|---|---|
| Gamepad buttons | ` & PadA`/`B`/`X`/`Y`/`L`/`R` |
| Pad directions | ` & PadLeft`/`PadRight`/`PadUp`/`PadDown` |
| Wheel buttons | ` & WheelA`…`WheelZ` |
| Wheel controls | ` & WheelL`/`WheelR`, ` & L.Pedal`/` & R.Pedal` |
| Joystick | ` & JoyUp`/`JoyDown` |
| Generic | ` & Button%d` |

Default keys per the manual: W/E/Q/A/D/B/Space (race.md).

Display modes: `  %ux%ux%u` (0x48af68).

## Profile cheats (entered as profile names; not displayed)

- `MOISDNE`
- `SheBeast` → `She-mobile`
- `Reptomicus` → `Reptomicar`
- `Invader` → `Invadester`
- `Brain` → `Super Brain`
- `Cheat Car %c`, `Cheat Car %c%c`

## Text baked into images (transcribed)

Lot blurbs `menu/SHOPPER_CARS/shopper_cars_desc_01..17.jpg`, in order:

1. Good runner, excellent shape! One owner, lovingly cared for.
2. Dream car will sell fast! Don't miss this steal!
3. The car you've always wanted, at a price you can afford!
4. Don't pass this one up! It's a beauty!
5. Buy today and make your dreams come true! Air freshener included!
6. Rocco sez "At these prices, you can't miss!"
7. A real find! The little old lady only drove to church once a MONTH!
8. No bondo here! Just like the day it left the factory!
9. This is the ride you've always dreamed of. Great shape!
10. Put yourself in the driver's seat today and cruise the town!
11. Rocco's mother's car, must sell! Special deal!
12. A unique fixer-upper opportunity! Get it FAST!
13. Rocco's Deal of the Week! It's a diamond in the rough!
14. You don't see a deal like this every day! Buy now!!
15. You know you want this mint condition vehicle!
16. This car is "da bomb", you know it!!
17. It's love at first sight with this classic beauty!

Other baked text (menu titles, popups such as `*_nomoney_popup`, `garage_onblocks_popup`,
`calendar_badcar_popup`, `racers_slips_popup`, `racers_part_popup`) is not transcribed here.
It is rendered as images and has no string form.

## Debug strings a player can see in the original (console only)

`Car just broke down!\n`, `Car Value: `, `Car Stat Dump---…`. These print to the debug
stream (`srOut`), not on screen.
