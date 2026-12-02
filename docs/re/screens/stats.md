# Screen 0x05 — Stats (career street-race result)

Class vtable vt_StatsMenu `0x479e34` (slots: 0 dtor 004525c0, 1 hover 00452be0, 2 drawStatics 004525f0, 3 click 00452d10,
4 no-op 0042e190, 5 update 00453040, 6 enter 00452eb0, 7 frame 00454020 (empty), 8/9 0042e190/004282f0 defaults).
Ctor 00452500. Helpers: compute result 00453130, return 004530e0.

Ctor defaults: +0x384 money delta 0, +0x388 rep 0, +0x38c your time 17.0f, +0x390 opp time 17.0f,
+0x394 rematch bet 0, +0x398 (u16) racer index 0, +0x3a4 save-popup flag 0.

## Entry

| from | condition | function |
|---|---|---|
| post-race (`cpGame` end of race, Race_ProcessResults (0x423160)) | race type `g_RaceType (0x4a04e8) == 2` (street race vs racer); sets race result `g_RaceGame (0x4bd0ac)+0x32c = 2` if it was 4 or 0 | 00423160 |

Race type `g_RaceType` (0x4a04e8) (field `+8` of race setup `g_GameStats` (0x4a04e0)): 2 street race, 5 quick race (→ screen 0x06),
6/7 dragstrip qualifying/elimination (→ 0x0e), 4 shopper view-car, 1 test track, 3 multiplayer.
The class still contains a quick-race (type 5) code path (see §8); post-race never routes type 5 here.

## Art

Backdrop `menu\Stats\stats_background.jpg`; REF `STATS_REF.REF` 12 records, HIT `STATS_HIT.HIT` 4 records.

## Elements

Element index = registration order (enter 00452eb0); the popup also takes an element index.

| idx | image | kind | rid | pick | blend |
|---|---|---|---|---|---|
| 0 | menu\Stats\stats_you_lost.jpg (375x59) | static (manual) | 0 | – | 0 |
| 1 | menu\Stats\stats_you_won.jpg | static (manual) | 0 | – | 0 |
| 2 | menu\Stats\stats_you_won_unlock.jpg ("You've been invited to a new area!") | static (manual) | 0 | – | 0 |
| 3 | menu\Stats\stats_blow_part.JPG (485x166) | static (manual) | 6 | – | 0 |
| 4 | menu\Stats\stats_cargone.JPG (484x166) | static (manual) | 6 | – | 0 |
| 5 | menu\Stats\stats_garage.jpg (83x45, "Go to Garage") | static (manual) | 9 | – | 0 |
| 6 | menu\profile\profile_save.JPG | popup YesNo, flag +0x3a4, at (212,194) | – | – | – |
| 7 | menu\Stats\stats_mainmenu.jpg (83x45) | static (manual) | 9 | – | 0 |
| 8 | menu\Stats\stats_quickrace_popup.jpg (483x165, "Now get your own wheels…") | static (manual) | 6 | – | 0 |
| 9 | menu\Stats\stats_mainmenu_roll.jpg | static, drawn by hover override | 9 | – | 0 |
| 10 | menu\stats\stats_save_profile_roll.jpg (156x37) | rollover | 0x0b | 0xf8 | 0 |
| 11 | menu\Stats\stats_race_roll.jpg (64x32) | rollover | 7 | 0xff | 0 |
| 12 | menu\Stats\stats_return_roll.jpg (163x35) | rollover | 0x0a | 0xfc | 0 |
| 13 | menu\Stats\stats_garage_roll.jpg | rollover | 9 | 0xf4 | 0 |

Unused art in the folder: `stats_save_profile.JPG`, `stats_last_minute_roll.jpg`.

| rid | REF rect | HIT key | on screen |
|---|---|---|---|
| 0 | (208,187,582,245) | – | result banner (idx 0/1/2) |
| 1 | (360,249,529,267) | – | "Your Time" value |
| 2 | (380,277,549,295) | – | "Opponent's Time" value |
| 3 | (400,305,569,323) | – | "Money Won/Lost" value |
| 4 | (420,333,589,351) | – | "Reputation Points Earned" value |
| 5 | (440,362,609,380) | – | "Top Speed" value |
| 6 | (157,396,193,433) | – | anchor of the 485x166 overlay panels (blow part / car gone / quick race) covering the Race panel |
| 7 | (269,418,332,449) | 0xff | Race button ("Race this opponent again for") |
| 8 | (344,457,513,475) | – | rematch bet value |
| 9 | (680,460,762,504) | 0xf4 | Go to Garage / Main Menu |
| 10 | (184,505,346,539) | 0xfc | Racers Menu |
| 11 | (453,507,608,543) | 0xf8 | Save Profile |

## Result computation (enter → 00453130, skipped while `g_MenuPreloading (0x4a0a9c) != 0` = start-up preload pass)

Enter resets +0x3a0, +0x3a4 (popup), +0x3a8 (result kind), +0x3ac (part blown) to 0, then for race type 2:

- `+0x39c = 2`, racer `r = +0x398 = g_RaceLocation (0x4a04f0) >> 16`.
- bet `b` = racer table `g_RacerRecords (0x4a1770)[r*0x80 + 0x18]`, or `+0x1c` when wins vs this racer (`player+0x40+4r`,
  Profile_GetRacerWins (0x460110)) `> 9`.
- `+0x38c = g_PlayerET (0x4a07d0)` (your time, float), `+0x390 = g_OpponentET (0x4a07cc)` (opponent time, float).
- `+0x3ac = 1` when the current car fails cpCarStats::isRaceable (0x406130) (a required part missing/broken) → "blow part".
- by race result `R = g_RaceGame (0x4bd0ac)+0x32c`:

| R | effect | +0x3a8 |
|---|---|---|
| 1 (won) | if `g_PinkSlipRace (0x4a07d8) == 0` (bet was paid) money `g_ProfileMoney (0x4a0c64) += b`. If no pink slip (`g_PartBetActive (0x4a04f4) == 0`): Profile_AddMoney (0x463e70)(player,b) (money +b again and lifetime earnings +b). Else pink slip: opponent car copied (`g_OpponentCarRecord (0x4a0500)…`) and added to the garage (Career_AddPartToShelf (0x4606b0)). Then `g_PartBetActive (0x4a04f4) = 0`, `+0x384 = b`. If this is the first win vs `r` (wins==0): rep +2 (Profile_AddRespect (0x463e90)(player,2)), `+0x388 = 2`; else Profile_AddRespect (0x463e90)(player,0). Either returns 1 when total rep crosses 20/40/60/80 (area 1..4 unlocked) → `+0x3a8 = 3`. `wins++` (`g_ProfileCareerWins` (0x4a0d38)), `wins[r]++` (`g_ProfileLifetimeEarnings (0x4a0c70)[r]`) | 1 (3 on unlock) |
| 2, 5 (lost) | if bet was paid: `+0x384 = -b`, losses++ (`g_ProfileCareerLosses` (0x4a0d3c)), kind 2. Else (bet unpaid → car was the stake): kind 4, Career_LoseCurrentCar (0x460de0)(player) removes the current car | 2 / 4 |
| 3 | penalty `p` by `g_ProfileDamageLevel` (0x4a0d40) (player+0x110): 1→-90, 2→-150, 3→-300, 4→-900, other→-40; `+0x384 = p`; money `+= b + p` | 0 |
| 4 (jump start / out of lane) | Unreachable for street races vs racers: Race_ProcessResults (0x423160) rewrites result 4 and 0 to 2 (loss) first (row above), so a foul counts as a loss (stake lost; pink-slip car lost). If 4 ever reached here it would do **nothing**: switch `dec eax; cmp eax,4; ja` Career_ApplyStreetRaceResult+0x144 @0x453274, jump table 0x453650 = {Career_ApplyStreetRaceResult+0x155 0x453285, Career_ApplyStreetRaceResult+0x41f 0x45354f, Career_ApplyStreetRaceResult+0x45b 0x45358b, **Career_ApplyStreetRaceResult+0x4c0 0x4535f0**, Career_ApplyStreetRaceResult+0x41f 0x45354f}; entry 4 goes straight to the rematch-bet tail. No losses++, no money (the stake paid at race start stays lost), `+0x384 = 0`, no banner | 0 |

- finally `+0x394` = rematch bet (same table rule, re-read after the win count update).

Race type 5 path (dead for this screen): `+0x39c=5`, times as above, `+0x3a8 = 1` if R==1 else 2.

## drawStatics (004525f0) — draw order

1. Type 5: idx 7 (main menu, rid 9), idx 8 (quick race panel, rid 6).
   Else: kind 4 → idx 4 (car gone, rid 6); else `+0x3ac` → idx 3 (blow part, rid 6); then always idx 5 (garage, rid 9).
2. Banner at rid 0: kind 1 → idx 1, kind 2 → idx 0, kind 3 → idx 2, kind 0/4 → none.
3. Text, all font +0xbc (Ui_DrawTextfAlt (0x456580)), at the REF rect top-left exactly (no offset):

| rid | format | value |
|---|---|---|
| 1 | `%4.2f`, or `DNF` when value <= 0.0 | +0x38c your time |
| 2 | `%4.2f`, or `DNF` when <= 0.0 | +0x390 opponent time |
| 5 | `%4.2f mph` | `g_RaceTopSpeed` (0x4a07e0) (double, race top speed) |
| 3 | (not drawn in type 5) `$%d (Cur: $%d)` (+0x384, money); kind 4 → `lost car`; pink-slip win (`g_PartBetActive (0x4a04f4) && R==1`, unreachable after enter clears it) → `%s (Cur: $%d)` (`g_OpponentCarName` (0x4a0514) C string or "", money); then if R==3 overrides with `$%d Damage (Cur: $%d)` (+0x384, money) | |
| 4 | (not in type 5) `+%d (Cur: %d)` | +0x388, total rep Profile_GetTotalRespect (0x463b60)(player) (= player+0x38 + current car's rep bonus cpCarStats::getPartRespect (0x4062d0)) |
| 8 | (only when kind != 4 and `+0x3ac == 0`) `%d` | +0x394 rematch bet |

4. Default statics cpMenu::drawStatics (0x4304a0) (nothing option-bound on this screen).

## Hover (00452be0)

Draws popups (cpMenu::drawPopup (0x430f00)). If a popup is active nothing else. When `+0x3ac || kind==4 || type 5`, keys 0xff,
0xfc, 0xf8 draw nothing (buttons dead); in type 5 key 0xf4 draws idx 9 (main-menu roll) at rid 9. Otherwise default
hover (rollover + MouseOver sound on key change).

## Click (00452d10)

Ignored while the save popup is up (+0x3a4). Same suppression as hover (in type 5, 0xf4 → return 004530e0).
Then generic option click, then by rid:

| rid | action |
|---|---|
| 7 Race | type 5: MainMenu_QuickRace (0x440a60) (new quick race). Else cpGameStats::init (0x417a10)(race setup); if `+0x394 <= money`: `money -= +0x394`, `g_PinkSlipRace (0x4a07d8) = 0`; else `g_PinkSlipRace (0x4a07d8) = 1` (car becomes the stake); type `= 2`; switch 0x0d; `lastMinute(+0x3b0) = 5` (Last Minute's return screen, set on `g_CurrentScreen` (0x4a0b40) = current screen after the switch) |
| 9 Garage | switch 0x0c |
| 10 Racers Menu | return 004530e0 |
| 11 Save Profile | if type != 5: `+0x3a4 = 1` (show save popup) |

Return 004530e0: type 5 → screen 0x00. Else `g_PinkSlipRace (0x4a07d8) = 0`; kind 4 or `+0x3ac` → 0x0c garage, else 0x0b racers.

## Update / keyboard (00453040)

- Menu_PollPopupAnswer (0x431190) popup state: while the save popup is visible nothing else runs; when it closes with YES
  (and +0x3a4==0) → Profile_Save (0x45f630)(player) saves the profile. NO: nothing.
- Esc (DIK 1), Enter (0x1c) or Space (0x39) pressed → return 004530e0 (even when the Race/Racers buttons are disabled).

## Sounds

Only the framework's click (1) and hover (3). No voice tip, no win/lose sound here.

## UNKNOWN

- Meaning of race result 3 (damage penalty) and 5, and of `g_ProfileDamageLevel` (0x4a0d40) (player+0x110) — engine damage level?
- `g_MenuPreloading` (0x4a0a9c) exact meaning (set during menu-system construction; this doc treats it as the preload pass).
