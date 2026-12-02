# Profile (screen 0x0a)

Profile file formats (`ProfileMaster.cfg`, `PlayerProfile%02u.cfg`) are documented by the save/profile team;
this page covers only what the screen shows and does. Profile manager object = `g_Profile` (0x4a0c30)
(count `g_ProfileCount` (0x4a1748), current loaded index `g_CurrentProfileIndex` (0x4a174c)).

## 1. Header

| item | value |
|---|---|
| screen id | 0x0a |
| vtable | vt_ProfileMenu 0x479cd0 |
| ctor | 0044afa0 |
| slot 0 dtor | 0044b090 |
| slot 1 hover | 0044eab0 — default hover only when no popup is active |
| slot 2 drawStatics | 0044b2f0 (list, overlay, popups) |
| slot 3 click | 0044b910 |
| slot 5 update | 0044be10 (keyboard, name entry, popup answers) |
| slot 6 enter | 0044d090 |
| slot 7 frame | 0044b130 (name-entry text) |
| helpers | 0044c220 Back, 0044c2b0 Next, 0044c390 start new profile, 0044c400 commit name, 0044cf30 remove |
| profile manager calls | Profile_BuildList (0x45fe80) list (count, names, rep, cash, time), Profile_Load (0x45e970) load(i), Profile_Save (0x45f630) save current, Profile_SaveMaster (0x45fe20) save master, Profile_Create (0x45e530) create(name), Profile_DiffersFromFile (0x45fc70) "differs from file", Racers_LoadDatabase (0x465940)(g_RacerDb 0x4a1768) post-load refresh |

Entry points: main 0x00 rid 0 / Enter (MainMenu_PlayGame (0x440910)). Garage 0x0c (0043e560) also switches here.

Screen state: `g_ProfileEnteringRow` (0x48d5e4) = row being named (−1 = not entering; global, persists across visits);
`g_ProfileSelectedRow` (0x4a0b08) = selected row; +0x384 remove-confirm flag (never set, dead); +0x388 "save before Next";
+0x38c "save before Back"; +0x390 save popup; +0x394 saved popup; +0x398 select popup; +0x39c please popup;
+0x3a0 load requested; +0x3a4 profile count; +0x3a8 name vector (std::string, 16 bytes each);
+0x3b8[8] reputation, +0x3d8[8] cash, +0x418[8] career time; +0x438 char name[≤12+1], +0x460 name length.

## 2. Art

Backdrop `menu\profile\profile_background.jpg` (column headers "Name / Reputation / Cash / Career Time" baked in).
`PROFILE_REF.REF` 15 records, `PROFILE_HIT.HIT` 15 records.

## 3. Elements (enter 0044d090)

| idx | rid | REF rect | image | kind | pick key | blend | on screen |
|---|---|---|---|---|---|---|---|
| 0 | (patched) | row rect | menu\profile\profile_overlay.tga (521x17 RGBA) | static (manual) | — | 1 | selected-row highlight |
| 1 | 0 | (429,111,483,165) | menu\generic\voicetip.jpg | static (manual) | — | 0 | voice-tip button idle |
| 2 | — | — | profile_save.jpg | popup Yes/No (212,194), flag +0x390 | — | — | "Do you want to save your profile?" |
| 3 | — | — | profile_saved.jpg | popup OK, flag +0x394 | — | — | "PROFILE SAVED." |
| 4 | — | — | profile_select.jpg | popup OK, flag +0x398 | — | — | "Hey! Who are you? Click on New Profile…" |
| 5 | — | — | profile_please.jpg | popup OK, flag +0x39c | — | — | "Please enter a name…" |
| 6 | 9 | (137,478,256,509) | profile_newprofile_roll.jpg | rollover | 0xf8000000 | 0 | New Profile |
| 7 | 0xe | (252,526,372,557) | profile_loadprofile_roll.jpg | rollover | 0xf0000000 | 0 | Load Profile |
| 8 | 10 | (365,478,515,508) | profile_removeprofile_roll.jpg | rollover | 0xe8000000 | 0 | Remove Profile |
| 9 | 0xd | (513,524,640,557) | profile_saveprofile_roll.jpg | rollover | 0xe0000000 | 0 | Save Profile |
| 10 | 0xb | (20,517,102,561) | profile_back_roll.jpg | rollover | 0xff000000 | 0 | Back |
| 11 | 0xc | (696,517,778,561) | profile_next_roll.jpg | rollover | 0xd8000000 | 0 | Next |
| 12 | 0 | (429,111,483,165) | menu\generic\voicetip_roll.jpg | rollover | 0x94000000 | 0 | voice-tip hover |

Row cells (REF only; rid = row + 1, table `g_ProfileRowCellTable` (0x48d5e8) = {rid, …} stride 8): row r = 0..7 →
REF[r+1]: (138,232,658,248), (138,257,658,274), (138,282,658,299), (138,308,658,324), (138,333,658,349),
(138,357,658,373), (138,383,658,400), (138,408,658,425). HIT keys rows 0..7: d0, c8, c0, b8, b0, a8, a0, 98.
Maximum 8 profiles.
Unused art: `profile_voicetip_roll.JPG`, `profile_yousure_popup.jpg` (never referenced).

Enter: rebuild the list from the manager (Profile_BuildList (0x45fe80)), `g_ProfileSelectedRow (0x4a0b08) = g_CurrentProfileIndex (0x4a174c)` (current profile), clear
all flags; auto voice tip 0x1a (Profile_Screen.ogg) once per process (`g_VoiceTipPlayed_Profile` (0x4a0db4)) when `g_MenuPreloading (0x4a0a9c) == 0`.

## 4. Buttons (click 0044b910)

Ignored while popup +0x390, +0x394, +0x398 or +0x39c is visible. cpMenu::click (0x4305a0) first (no optVars).

| rid / key | behaviour |
|---|---|
| 0 voice tip | play 0x1a |
| 9 New Profile | if count != 0: save current (Profile_Save (0x45f630)); ProfileMenu_BeginNewProfile (0x44c390)(count): only if not already entering and count ≤ 7 → `g_ProfileEnteringRow (0x48d5e4) = g_ProfileSelectedRow (0x4a0b08) = count`, clear name |
| 10 Remove | only if not entering and count ≥ 1: ProfileMenu_RemoveProfile (0x44cf30) — no confirmation (see below) |
| 0xb Back | ProfileMenu_OnBack (0x44c220) |
| 0xd Save | ProfileMenu_CommitName (0x44c400) (commit name if entering); if it returned 0 (not entering): save current (Profile_Save (0x45f630)), show "PROFILE SAVED." |
| 0xe Load | +0x3a0 = 1, then as Next |
| 0xc Next | ProfileMenu_OnNext (0x44c2b0) |
| row key, only when not entering | row r: if `r == g_ProfileSelectedRow (0x4a0b08)` and `r < count` → Next (clicking the selected row again = Next). Else if `r < count` → `g_ProfileSelectedRow (0x4a0b08) = r` (select). Else (empty row) → save current if count != 0, start new profile at row = count |

### Back ProfileMenu_OnBack (0x44c220)
Stop 0x1a. If ProfileMenu_CommitName (0x44c400) committed a name → stay. Else if the in-memory profile differs from
`PlayerProfile<g_CurrentProfileIndex (0x4a174c)>.cfg` (Profile_DiffersFromFile (0x45fc70) compares fields +0x34, +0x38, +0x3c, +0x108, +0x10c; missing file
= differs) → +0x38c = 1 (ask to save). Else: game mode `g_RaceType (0x4a04e8) == 3` (multiplayer): no car → 0x12 shopper
cars, else Mp_SendLobbyState (0x411540)(g_LobbyNet 0x49e978) and → 0x19 lobby; otherwise → 0x00 main.

### Next ProfileMenu_OnNext (0x44c2b0)
1. Entering with empty name → "please" popup.
2. If ProfileMenu_CommitName (0x44c400) committed a name → stay (Enter/Next/Save first commit the typed name).
3. count == 0 → "select" popup ("Who are you?").
4. If in-memory profile differs from file of the **selected** row (Profile_DiffersFromFile (0x45fc70)(b08)) → +0x388 = 1 (ask to save).
5. Else load row b08 (Profile_Load (0x45e970)), Racers_LoadDatabase (0x465940), stop 0x1a; current profile has no car → 0x12 shopper cars;
   else mode 3 → Mp_SendLobbyState (0x411540), 0x19 lobby; else → 0x0c garage.

### Commit name ProfileMenu_CommitName (0x44c400) (returns 1 when it consumed the action)
Not entering → 0. Entering with length 0 → stop entering, return 1. Else Profile_Create (0x45e530)(manager, name) creates the
profile (sets manager fields +0x34 = 5000, +0x38 = 0), applies name cheats (below), saves current
(Profile_Save (0x45f630)) and master (Profile_SaveMaster (0x45fe20)), Racers_LoadDatabase (0x465940), rebuilds the list, `g_ProfileEnteringRow (0x48d5e4) = -1`, return 1.
The new profile becomes the loaded one; the screen stays.

Name cheats (case-sensitive `strncmp`):

| typed name | n | effect (car/career details: career docs) |
|---|---|---|
| `MOISDNE` | 8 (exact) | field +0x38 = 0x50, +0x34 = 200000; adds a "Cheat Car %c"/"Cheat Car %c%c" for every car config from index 0x27 on except CarS.ini/CarR.ini |
| `SheBeast…` | 8 | adds car "She-mobile" (CarS.ini) |
| `Reptomicus…` | 10 | adds "Reptomicar" (CarR.ini) |
| `Invader…` | 7 | adds "Invadester" (CarI.ini) |
| `Brain…` | 5 | adds "Super Brain" (CarB.ini) |

(+0x34/+0x38 are what the list shows as cash / reputation — [INFERENCE] from the 5000 starting value.)

### Remove ProfileMenu_RemoveProfile (0x44cf30)
Let `n = count − 1`. If `b08 < n`: for `i = b08+1 … count−1`: load profile i, `g_CurrentProfileIndex (0x4a174c) = i−1`, save
(shifts later profiles up one slot). Else if `b08 == n` and `b08 != 0`: `b08 −= 1`. Then
`g_ProfileCount (0x4a1748) −= 1`, `g_CurrentProfileIndex (0x4a174c) = g_ProfileCount (0x4a1748)`, save master, rebuild the list.

## 5. Text fields

List (drawStatics 0044b2f0), for each profile row r < count, anchor `R = REF[r+1]`, all at `y = R.y0`:

| column | x | format | source |
|---|---|---|---|
| name | R.x0 + 8 | `"%s"` | name vector +0x3a8 |
| reputation | R.x0 + 0x84 (+132) | `"%d"` | +0x3b8[r] |
| cash | R.x0 + 0xe6 (+230) | `"$%d"` | +0x3d8[r] |
| career time | R.x0 + 0x136 (+310) | `"Week %d Day %d Hour %d"` | +0x418[r] = t → week = t/36 + 1; r36 = t%36; r36 < 8 → day 1, hour r36+1; r36 < 28 → day r36/4, hour r36%4 + 1 (days 2–6); else day 7, hour r36−28+1 (Calendar_SplitHours (0x462000)) |

Font: selected row (`r == g_ProfileSelectedRow (0x4a0b08)`) +0xbc, others +0xb4 (identical fonts). Left-aligned.

Name entry (frame 0044b130), only while entering: text `"%s|"` when `sin(GetTickCount()*0.01) > 0`, else `"%s"`
(blinking bar cursor, ≈628 ms period), at `(REF[b08+1].x0 + 8, REF[b08+1].y0)`, font +0xbc.

## 6. Dynamic images

drawStatics order: voicetip idle (idx 1) at REF[0]; list rows; for the selected row (only if it is an existing
profile, `b08 < count`) the overlay idx 0 is re-pointed to that row's rid and alpha-blended at REF[b08+1]
(after the text — drawn over it); if +0x388 or +0x38c → +0x390 = 1 (save popup shown); draw active popup
(cpMenu::drawPopup (0x430f00)); default statics.

## 7. Popups (index = registration order, all at (212,194))

| idx | image | kind | trigger | answer |
|---|---|---|---|---|
| 1 | profile_save.jpg | Yes/No | Next/Load/Back with unsaved changes (+0x388 / +0x38c) | see §8 |
| 2 | profile_saved.jpg | OK | Save Profile | dismiss |
| 3 | profile_select.jpg | OK | Next with no profiles | dismiss |
| 4 | profile_please.jpg | OK | Next/Enter with empty name | dismiss |

## 8. Keyboard / popup answers (update 0044be10)

Popup 1 answered (Menu_PollPopupAnswer (0x431190)):
- +0x388 (Next/Load): YES → clear mouse-click flag `g_MenuLeftClicked` (0x4a0b60), save current, load b08, Next.
  NO → if +0x3a0 (Load) load b08; +0x3a0 = 0; Next. (With the Next button and NO, nothing is loaded, so Next
  finds the same difference and asks again — code-derived.)
- +0x38c (Back): YES → save current, Back. NO → reload `g_ProfileSelectedRow` (0x4a0b08) from file (discard changes), Back.
Popups 2–4 answered → nothing more this frame.

No popup answered:
- +0x388 pending: `Y` (0x15) or any mouse click (`g_MenuLeftClicked` (0x4a0b60)) → save, load b08, Next; `N` (0x31) → load b08,
  Next.
- +0x38c pending: `Y` or mouse click → save, Back; `N` → reload b08, Back.
- Neither pending:
  - Entering a name: for each DIK 0..255 with a pending press (`+0x04`) that is in the keyboard DIK→char table
    (controls.md §9a), consume it (`+0x0c`); the
    first such key ends the scan (one character per frame, no auto-repeat). If its char is `A`–`Z` or `0`–`9`
    (keypad digits included): append `toupper(c)` if L-Shift (0x2a) or
    R-Shift (0x36) is held, else `tolower(c)` (digits unchanged), only while length < 12. Other chars are
    ignored. Then: Space pressed is consumed and ignored (no spaces in names); Backspace (0x0e) deletes the
    last char; Esc cancels entry (`g_ProfileEnteringRow (0x48d5e4) = -1`, `g_ProfileSelectedRow (0x4a0b08) = 0`); the press is consumed, so the following Esc
    check does not also trigger Back.
  - (+0x384 remove confirmation: N clears, Y removes — unreachable, nothing sets +0x384.)
  - Then: Esc → Back; else Enter (0x1c) → Next; else keypad Enter (0x9c) → Next.

No KeyHit sound (id 2) is played by this screen.

## 9. Sounds

| id | when |
|---|---|
| 0x1a Profile_Screen.ogg | auto once per process on enter; voice-tip click |
| stop 0x1a | Back, successful Next |
| 1 / 3 | framework (row clicks also click-sound, no hover sound) |

## 10. UNKNOWN

- Exact meaning of manager fields +0x34/+0x38/+0x3c/+0x108/+0x10c (profile doc).
- Arguments of the `"Cheat Car %c"` sprintf (decompiler lost them).
