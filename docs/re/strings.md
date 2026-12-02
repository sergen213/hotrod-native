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
| s_FmtDurability 0x48bc14 | `Durability: %d of %d` | Garage_Frame+0x3ff 0x43c52f, Garage_Frame+0x735 0x43c865 (part panel) |
| s_FmtValue 0x48bc2c | `Value: $%d` | Garage_Frame+0x39b 0x43c4cb, Garage_Frame+0x6d1 0x43c801 |
| s_FmtInstallTime 0x48bc38 | `InstallTime: %3.1f hours` | Garage_Frame+0x337 0x43c467, Garage_Frame+0x66d 0x43c79d |
| s_FmtMph 0x48bbf8 | `%4.2fmph` | Garage_Frame+0xd77 0x43cea7 (car best speed) |
| s_NoTime 0x48bc0c | `--.--` | No time yet (Garage_Frame+0xaa7 0x43cbd7, RacersScreen_BuildRacerList+0xd0 0x454100, 0x459da8, 0x443304) |
| s_HandlingExcellent 0x488388 / s_HandlingGood 0x488380 / s_HandlingFair 0x488378 / s_HandlingPoor 0x488370 | `Excellent` / `Good` / `Fair` / `Poor` | Handling label `cpCarStats::getHandlingLabel` (0x406920) (economy.md thresholds) |
| s_DefaultCarName 0x488324 | `Default Car Name` | Car ctor/rename default |
| s_FmtDOfD 0x48aeec | `%d of %d` | 0x44326a, 0x443581 (shelf/page counter) |

## Calendar / events / shopper

| Addr | String | User |
|---|---|---|
| s_FmtWeekDayHour 0x48bbe0 | `Week %d Day %d Hour %d` | Calendar, racers, garage headers |
| s_WeekFmt 0x48de1c | `Week: %d` | Shopper events / HR page |
| s_Bracket20to22 0x48a2e0 / s_Bracket15to20 0x48a2d4 / s_Bracket12to15 0x48a2c8 / s_BracketSub12 0x48a2bc / s_BracketSub10 0x48a2b0 | `20-22 sec.` / `15-20 sec.` / `12-15 sec.` / `sub 12 sec.` / `sub 10 sec.` | Bracket labels (calendar `Calendar_DrawStatics` (0x433360), drag menu `DragMenu_UpdateEventAndPayout` (0x4397c0)) |
| s_Et20To22Sec 0x48f1b8 / s_Et15To20Sec 0x48f1ac / s_Et12To15Sec 0x48f1a0 / s_EtSub12Sec 0x48f194 | `20 - 22 sec` / `15 - 20 sec` / `12 - 15 sec` / `sub 12 sec` | Career screen `FUN_00459…` (no sub-10 variant) |
| 0x48f800..0x48f90c | 14 event titles (game.md table) | `Career_GetEventTitle` (0x463b90) |
| s_Qualify 0x48b398 | `Qualify` | Drag menu |
| s_FmtStageD 0x48b3a8 | `Stage %d` | Drag menu |
| s_PaintPriceHoursFmt 0x48d068 | `$%d  %d hours` | Paint shop price/time (two spaces) |
| s_FmtDollarD 0x48aef8 | `$%d` (format used for prices/money) | Shopper lists |

## Career / stats screens

| Addr | String | User |
|---|---|---|
| s_BestEtFmt 0x48f1dc | `%04.2f` | Best ET (career) |
| s_HoursFmt 0x48f1ec | `%d hours` | Career |
| s_TopSpeedMphFmt 0x48ea98 | `%4.2f mph` | Stats screen |
| s_MoneyLineFmt 0x48ea88 | `%s (Cur: $%d)` | Race result: money line |
| s_WinningsFmt 0x48ea6c | `$%d (Cur: $%d)` | Race result: winnings |
| s_DamageCostFmt 0x48ea54 | `$%d Damage (Cur: $%d)` | Collision penalty |
| s_LostCar 0x48ea7c | `lost car` | Pink-slip loss |
| s_RespectGainedFmt 0x48ea44 | `+%d (Cur: %d)` | Respect gained |
| s_FmtElapsedTime 0x489c0c | `%4.2f` | ET in HUD/results |
| s_FmtHudSpeed 0x489bfc | `%05.1f` | HUD speed |
| s_YourCar 0x489c20 | `YOUR CAR` | HUD label |

## Racers screen

| Addr | String |
|---|---|
| s_PartNameFmt 0x48edcc | `%s - Part(%s)` |

## Multiplayer results / lobby (player-visible)

| Addr | String |
|---|---|
| s_FmtMpResultTime 0x489b60 | `: %2i.%02i %s` |
| s_ColonDnf 0x489b58 | `: DNF` |
| s_Winner 0x489b7c | `(Winner)` |
| s_FmtWinsMoney 0x48c5c0 | `%s wins $%d` |
| s_Judge 0x48c5b8 | `Judge` |
| s_System 0x48c5f8 | `System` |
| s_PlayersAreRacing 0x48c600 | `The players are racing.` |
| s_PleaseWait 0x48c5dc | `Please wait for a moment.` |
| s_FmtHost 0x48c5d0 | `Host: %s` |
| s_NoSessionFound 0x48c9a0 | `No Session Found` |
| s_PlayerJoinedFmt 0x488918 | `%s has joined the the game!!!` |
| s_SessionNameFmt 0x48873c | `%s's Game` |
| s_InternetTcpIp 0x488664 | `Internet TCP/IP` |
| s_ProfileNoCarSelected 0x4888a4 | `This profile does not have a car selected!` |

GameSpy query values: `Standard`, `Track 01`–`Track 04`, `Test Track`, `Bonus Track` (0x489350..0x489398).

## Controls (options → controller)

Action names (table k_ControlActionLabels 0x48a664):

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

Display modes: `  %ux%ux%u` (s_FmtDisplayMode 0x48af68).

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
