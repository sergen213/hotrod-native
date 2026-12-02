# Screen 0x06 — Quick stats (quick race result)

Class vtable vt_QuickStatsMenu `0x479e5c` (slots: 0 dtor 00453720, 1 hover 004539a0 (= default cpMenu::hover (0x42ffa0)), 2 drawStatics 00453750,
3 click 004539c0, 4 no-op 0042e190, 5 update 00453ad0, 6 enter 00453a40, 7 frame 00454020 (empty)).
Ctor 00453680 (defaults: +0x384 your time 17.0f, +0x388 opponent time 17.0f). Helpers: result 00453b30,
go to main menu 004524d0.

## Entry

Post-race Race_ProcessResults (0x423160) with race type `g_RaceType (0x4a04e8) == 5` (quick race started by MainMenu_QuickRace (0x440a60) from the main menu
or from this screen).

## Art

Backdrop `menu\quick stats\quickstats_background.jpg`; REF `QUICKSTATS_REF.REF` 8 records, HIT 2 records.
The result banners come from the Stats folder.

## Elements (enter 00453a40)

| idx | image | kind | rid | pick |
|---|---|---|---|---|
| 0 | menu\Stats\stats_you_lost.jpg (375x59) | static (manual) | 0 | – |
| 1 | menu\Stats\stats_you_won.jpg | static (manual) | 0 | – |
| 2 | menu\quick stats\quickstats_raceagain_roll.jpg (163x35) | rollover | 6 | 0xff |
| 3 | menu\quick stats\quickstats_gotomenu_roll.jpg (156x37) | rollover | 7 | 0xfc |

| rid | REF rect | HIT | on screen |
|---|---|---|---|
| 0 | (208,187,582,245) | – | result banner |
| 1 | (360,249,529,267) | – | "Your Time" value |
| 2 | (380,277,549,295) | – | "Opponent's Time" value |
| 3 | (400,305,569,323) | – | "Money Won/Lost" box — never written |
| 4 | (420,333,589,351) | – | "Reputation Points Earned" box — never written |
| 5 | (440,362,609,380) | – | "Top Speed" value |
| 6 | (184,455,346,489) | 0xff | RACE AGAIN |
| 7 | (453,457,608,493) | 0xfc | GO TO MENU |

## Enter

Skipped entirely when `g_RaceType (0x4a04e8) == 3` (multiplayer). Resets +0x38c (won flag) = 0, registers elements, and unless
`g_MenuPreloading` (0x4a0a9c) (preload pass) calls 00453b30: `+0x384 = g_PlayerET (0x4a07d0)` (your time), `+0x388 = g_OpponentET (0x4a07cc)`
(opponent), `+0x38c = (g_RaceGame (0x4bd0ac)+0x32c == 1)` (won). No money, reputation or garage changes.

## drawStatics (00453750)

1. Banner at rid 0: won → idx 1, lost → idx 0.
2. Font +0xbc (Ui_DrawTextfAlt (0x456580)), at the REF top-left exactly:
   rid 1 `%4.2f` of +0x384 or `DNF` when <= 0.0; rid 2 same for +0x388; rid 5 `%4.2f mph` of `g_RaceTopSpeed` (0x4a07e0) (double).
3. Default statics only when type != 5 (none exist).

## Click (004539c0)

| rid | action |
|---|---|
| 6 RACE AGAIN | MainMenu_QuickRace (0x440a60): new quick race (random opponent `rand()%6`, same as main menu Quick Race) |
| 7 GO TO MENU | switch 0x00 |

## Update / keyboard (00453ad0)

Esc (1), Enter (0x1c) or Space (0x39) pressed → switch 0x00.

## Sounds

Framework click/hover only.
