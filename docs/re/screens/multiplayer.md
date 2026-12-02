# Multiplayer setup (0x16 / 0x17 / 0x18) and lobby (0x19)

Framework: `docs/re/ui.md`. Coordinates are 800x600 virtual-canvas pixels. "REF n" = rect `n` of the screen's
REF file, `(x0,y0,x1,y1)` inclusive. Network layer (`cpDPFramework`, DirectPlay) is only described as far as the
UI depends on it.

Global state used by these screens:

| global | meaning |
|---|---|
| `g_NetFramework` (0x49a950) | DirectPlay framework object (created by main menu, `main.md` §8). `+0x38` session count, `+0x30` session list (record name = inline string at record+0x10, cpDPFrame::getSession (0x40e830)), `+0x268` last-error flag |
| `g_NetConnectionType` (0x4a07f0) | connection type: 1 = "Internet TCP/IP", 2 = "IPX". Set to 1 by main menu (MainMenu_Update (0x440560)) and at start-up (Game_Main (0x46de10)); never set to 2 → the LAN screen also uses TCP/IP (broadcast enumeration). IPX branches are dead |
| `g_NotifyGameSpy` (0x4a07ec) | "Notify GameSpy" flag; set to 1 by the DirectPlay wrapper init cpDPFrame::checkLobbyLaunch (0x40e080) (start-up, called from the app init at decomp line ~55442), toggled by the setup screen, and copied on the client from the host's lobby message +0x2c (Mp_OnLobbyStateMsg (0x411110) @0x4111c5). Not stored in SETTINGS.CFG (no access from the options save cpGameOptions::save (0x416520)). The Wine reference shows it unticked, consistent with cpDPFrame::checkLobbyLaunch (0x40e080) failing early under Wine's dplayx (unverified) |
| `g_GameStats` (0x4a04e0) | game-session object (`cpGameSession`); `+0x8` race type (`g_RaceType` (0x4a04e8), 3 = multiplayer), `+0x308` **host flag** (cpGameStats::setHost (0x417ad0) set / cpGameStats::isHost (0x417ac0) get, returns 0 unless race type 3), `+0x314/+0x318` ready flags of racer 1 (local) / racer 2 (remote) (cpGameStats::getRacerReady (0x417b60) get, cpGameStats::setRacerReady (0x417b30) set, cpGameStats::clearRacerReady (0x417b10) clear), `+0x310` u16 track index (`g_RaceLocation` (0x4a04f0)) |
| `g_LobbyPeerManager` (0x4a01c8) | lobby peer manager (0x82c bytes, ctor cpDPSession::cpDPSession (0x412070), init cpDPSession::createPlayer (0x412cb0)); `+0x828` remote player count, `+0x820` list → first remote player record |
| `g_LobbyNet` (0x49e978) | lobby network object: Net_PollMessages (0x410fe0) receive/poll, Mp_SendLobbyState (0x411540) send lobby state, Mp_SendChat (0x410a70) send chat, Mp_SendChatAsSpeaker (0x410ae0) send chat as other speaker, Mp_SendStartRace (0x4103f0) send "start race"; `+8` (`g_LobbyPeersRacing` (0x49e980)) = peers are racing |
| `g_MpLocalWins (0x4a07fc) / 0800 / 0804` | MP results this session: local wins / remote wins / ties (both DNF). Zeroed on Next in setup and when no remote player |
| `g_PlayerET (0x4a07d0) / 07cc` | last race time local / remote (float, s); 0 = none |

Remote player record (`*(g_LobbyPeerManager (0x4a01c8)+0x820)[0]`): `+4` name (string), `+0x120` ready, `+0x124` is host,
`+0x12c` car record, `+0x21c` u16 bet tier, `+0x21e` u16 reputation.

## A. Multiplayer setup 0x16 / 0x17 / 0x18

### 1. Header

One class, three instances distinguished by `mode = this+0x588` (u16).

| id | mode | screen | ctor |
|---|---|---|---|
| 0x16 | 0 | Host game | 00444ab0 (mode 0 via zeroing) |
| 0x17 | 1 | Join internet (IP entry) | 00444b90(1) |
| 0x18 | 2 | Join LAN (session search) | 00444b90(2) |


| slot | address | role |
|---|---|---|
| 0 | 00444b70 | dtor |
| 1 | 0042ffa0 | default hover |
| 2 | 00444c00 | drawStatics (§6) |
| 3 | 004455b0 | click (§4) |
| 4 | 0042e190 | no-op |
| 5 | 00445a40 | update: Esc / Enter (§7) |
| 6 | 00445c00 | enter (§3) |
| 7 | 004451a0 | frame: text, IP entry, search timer (§5, §7) |
| helpers | 00444d70 validate IP + enumerate; 00444e80 IP text entry; 00445540 connect; 004450e0 typed char; 004103d0 shut network + go to main menu |

Members: `+0x384` selected session index (not initialised by the ctors; set to 0 after each enumeration),
`+0x388` IP text (char[], max 15 chars), `+0x488` status message (char[256], drawn when non-empty),
`+0x58c` search pending flag, `+0x590` (double) search delay.

Entry points:

| from | function | trigger |
|---|---|---|
| main 0x00 | 00440560 (frame) | MULTIPLAYER button, after the 0.3 s "initializing" delay and successful network init → 0x16 |
| setup (this class) | 004455b0 | mode rows (§4) |

### 2. Art

Backdrop `menu\multiset\multiset_background.jpg` (all modes). REF/HIT per mode (enter 00445c00):

| mode | REF | HIT |
|---|---|---|
| 0 | `multiset_host_ref.tga` → MULTISET_HOST_REF.REF, 11 rects | `multiset_host_hit` 6 rects |
| 1 | `multiset_internet_ref.tga`, 11 rects | `multiset_internet_hit` 6 rects |
| 2 | `multiset_network_ref.tga`, 14 rects | `multiset_network_hit` 8 rects |

REF 0–5 are identical in all modes: three check boxes (0 host, 2 join internet, 5 join LAN; 37x25, empty boxes
are part of the backdrop) and their labels (1, 3, 4).

| rid | REF rect | mode 0 (host) | mode 1 (internet) | mode 2 (LAN) |
|---|---|---|---|---|
| 0 | (189,205,225,229) | box of "Host" | | |
| 1 | (228,205,384,230) | "Host" label | | |
| 2 | (189,235,225,259) | box of "Join internet" | | |
| 3 | (228,235,505,260) | "Join internet" label | | |
| 4 | (228,262,584,289) | "Join LAN" label | | |
| 5 | (189,265,225,289) | box of "Join LAN" | | |
| 6 | | (240,322,535,348) notify label area, no image | (177,352,396,379) "Enter IP" label | (286,313,323,344) get-sessions box |
| 7 | | (189,323,225,347) notify check box | (402,355,636,376) IP field | (329,316,486,342) "Get sessions" label |
| 8 | | (176,367,606,439) help text | (174,388,606,436) help text | (205,348,254,382) left arrow |
| 9 | | (20,517,102,561) Back | same | (513,348,562,382) right arrow |
| 10 | | (696,517,778,561) Next | same | (266,353,504,378) session window |
| 11 | | | | (124,386,672,440) help text |
| 12 | | | | (20,517,102,561) Back |
| 13 | | | | (696,517,778,561) Next |

HIT (pick key byte → rect):

| key | mode 0 | mode 1 | mode 2 |
|---|---|---|---|
| 0xff | (188,204,385,231) Host row | same | same |
| 0xfc | (188,234,506,261) Join-internet row | same | same |
| 0xf8 | (188,264,585,290) Join-LAN row | same | same |
| 0xf4 | (186,322,520,348) notify row | (402,355,636,376) IP field | (284,312,487,346) get-sessions row |
| 0xf0 | Back | Back | (205,348,254,382) left arrow |
| 0xec | Next | Next | (513,348,562,382) right arrow |
| 0xe8 | | | Back |
| 0xe4 | | | Next |

### 3. Elements (enter 00445c00)

Enter prints `"MultiState value: <mode>"` to the log, clears `g_MpSearchDone` (0x4a0b00) (search done), `+0x58c`, `+0x590`.
All statics are registered with optVar 0 and drawn explicitly by slot 2 at their REF rect (element index order
matters, §6). Images are in `menu\multiset\`.

Mode 0 (host):

| idx | rid | image | kind | pick | blend | on screen |
|---|---|---|---|---|---|---|
| 0 | 0 | multiset_box_check.jpg (37x25) | static | — | 1 | tick in Host box |
| 1 | 1 | multiset_host.jpg (157x26) | static | — | 0 | "Host" highlighted |
| 2 | 3 | multiset_joinnet_grey.jpg (278x26) | static | — | 0 | "Join internet" grey |
| 3 | 4 | multiset_joinlan_grey.jpg (357x28) | static | — | 0 | "Join LAN" grey |
| 4 | 7 | multiset_notify_gamespy.jpg (226x43) | static | — | 0 | notify box + "Notify GameSpy" label, top-left at (189,323) (image larger than REF 7) |
| 5 | 8 | multiset_host_text.jpg (431x73) | static | — | 0 | help text |
| 6 | 7 | multiset_box_check.jpg | static | — | 1 | tick in notify box, drawn only if `g_NotifyGameSpy` (0x4a07ec) |
| 7 | 9 | multiset_back_roll.jpg (83x45) | rollover | 0xf0000000 | 0 | Back |
| 8 | 10 | multiset_next_roll.jpg (83x45) | rollover | 0xec000000 | 0 | Next |

Mode 1 (internet):

| idx | rid | image | kind | pick | blend | on screen |
|---|---|---|---|---|---|---|
| 0 | 2 | multiset_box_check.jpg | static | — | 1 | tick in Join-internet box |
| 1 | 1 | multiset_host_grey.jpg | static | — | 0 | "Host" grey |
| 2 | 3 | multiset_joinnet.jpg | static | — | 0 | "Join internet" highlighted |
| 3 | 4 | multiset_joinlan_grey.jpg | static | — | 0 | "Join LAN" grey |
| 4 | 7 | multiset_enter_ip_window.jpg (235x22) | static | — | 0 | IP text field |
| 5 | 6 | multiset_enter_ip.jpg (220x28) | static | — | 0 | "Enter IP address" label |
| 6 | 8 | multiset_ipaddress_text.jpg (433x49) | static | — | 0 | help text |
| 7 | 9 | multiset_back_roll.jpg | rollover | 0xf0000000 | 0 | Back |
| 8 | 10 | multiset_next_roll.jpg | rollover | 0xec000000 | 0 | Next |

Mode 2 (LAN):

| idx | rid | image | kind | pick | blend | on screen |
|---|---|---|---|---|---|---|
| 0 | 5 | multiset_box_check.jpg | static | — | 1 | tick in Join-LAN box |
| 1 | 1 | multiset_host_grey.jpg | static | — | 0 | "Host" grey |
| 2 | 3 | multiset_joinnet_grey.jpg | static | — | 0 | "Join internet" grey |
| 3 | 4 | multiset_joinlan.jpg | static | — | 0 | "Join LAN" highlighted |
| 4 | 6 | multiset_getsessions_box_unchecked.JPG (38x32) | static | — | 0 | search box, empty |
| 5 | 7 | multiset_getsessions.JPG (158x27) | static | — | 0 | "Get sessions" label |
| 6 | 10 | multiset_getsessions_window.jpg (239x26) | static | — | 0 | session-name window |
| 7 | 8 | multiset_getsessions_leftarrow.jpg (50x35) | static | — | 0 | left arrow |
| 8 | 9 | multiset_getsessions_rtarrow.jpg (50x35) | static | — | 0 | right arrow |
| 9 | 11 | multiset_getsessions_text.jpg (549x55) | static | — | 0 | help text |
| 10 | 6 | multiset_getsessions_box_checked.JPG (38x32) | static | — | 1 | search box ticked, after a search (§5) |
| 11 | 0 | menu\main\main_multi_popup.jpg (400x110) | static | — | 0 | "please wait" panel, drawn manually at (212,194) |
| 12 | 8 | multiset_getsessions_leftarrow_roll.jpg | rollover | 0xf0000000 | 0 | left arrow |
| 13 | 9 | multiset_getsessions_rtarrow_roll.jpg | rollover | 0xec000000 | 0 | right arrow |
| 14 | 0xc | multiset_back_roll.jpg | rollover | 0xe8000000 | 0 | Back |
| 15 | 0xd | multiset_next_roll.jpg | rollover | 0xe4000000 | 0 | Next |

Unused files in the folder: `check.tga`, `multiset_box_nocheck.tga`, `multiset_title.jpg`.

### 4. Buttons / actions (click 004455b0)

The first branch (cpMenu::click (0x4305a0) option cycling) never fires (no element has an optVar); its body is dead.
If the pick key belongs to a registered element, the switch is on `rid`; in mode 2 the rid is first remapped
`0xc→9, 0xd→10, 9→0x6e, 8→99`.

| case | trigger | action | target |
|---|---|---|---|
| 9 | Back (all modes) | Mp_ShutdownAndReturnToMenu (0x4103d0): Net_Shutdown (0x412e80) (shut network) | 0x00 |
| 10 | Next (all modes) | `g_MpLocalWins (0x4a07fc) = g_MpRemoteWins (0x4a0800) = g_MpTies (0x4a0804) = 0`. **Mode 0:** host flag = 1 (cpGameStats::setHost (0x417ad0)(race,1)); connect (MpConnect_Connect (0x445540), below); host session cpDPFrame::hostSession (0x40e9e0)(net, player name `g_ProfileName` (0x4a0c38), 1) (session name `"%s's Game"` s_SessionNameFmt @0x48873c); error (`net+0x268`) → Mp_ShutdownAndReturnToMenu (0x4103d0); if `g_NotifyGameSpy` (0x4a07ec) and TCP/IP: log `"GAMESPY: Notified.\n"` and GameSpy_StartQueryReport (0x417190)(g_GameSpyUserData 0x4a03d8) (GameSpy report), else log `"GAMESPY: Not Notified.\n"`. **Modes 1/2:** connect; return if `net==0` or session count `== 0` (click does nothing); join session `+0x384` (cpDPFrame::joinSession (0x40e870)); error → Mp_ShutdownAndReturnToMenu (0x4103d0). **Then (all):** `g_LobbyPeerManager (0x4a01c8) = new 0x82c` (cpDPSession::cpDPSession (0x412070)), cpDPSession::createPlayer (0x412cb0); if not host cpDPSession::enumeratePlayers (0x412a20) | 0x19 |
| 99 | left arrow (mode 2) | if count ≥ 2: `sel = sel−1`, wraps to `count−1` | — |
| 0x6e | right arrow (mode 2) | if count ≥ 2: `sel = (sel+1) % count` | — |
| 3 / 4 / 6 / 7 | (no registered element has these rids) | 3/4: cpGameStats::setHost (0x417ad0)(race, 1/0), clear message; 6: start search; 7: clear message, MpConnect_ValidateIpAddress (0x444d70) | unreachable from clicks except 6 (below) |

Connect MpConnect_Connect (0x445540): provider `"Internet TCP/IP"` (type 1) or `"IPX"` (type 2), address `""`
(cpDPFrame::connect (0x40eb70)); other type logs `"Unable to make a connection because no type defined."` and goes to 0x00.
Error flag → Mp_ShutdownAndReturnToMenu (0x4103d0) (0x00).

Pick keys without element (after logging `"0x%x"` s_FmtHex @0x48ca3c):

| mode | key | action | target |
|---|---|---|---|
| 0 | 0xf4 (notify row) | `g_NotifyGameSpy (0x4a07ec) ^= 1`, save options `SETTINGS.CFG` (cpGameOptions::save (0x416520)) | — |
| 0 | 0xfc | — | 0x17 |
| 0 | 0xf8 | — | 0x18 |
| 0 | 0xff | nothing | — |
| 1 | 0xff | — | 0x16 |
| 1 | 0xf8 | — | 0x18 |
| 1 | 0xfc, 0xf4 (IP field) | nothing (typing is always active) | — |
| 2 | 0xff | — | 0x16 |
| 2 | 0xfc | — | 0x17 |
| 2 | 0xf4 (get sessions) | case 6: `+0x58c = 1`, `+0x590 = 0.3` (double 0x3fd3333333333333) | — |

Mode switches go through cpMenuSystem::switchScreen (0x456690) (instant). The network object survives.

### 5. Text fields (frame 004451a0, all font +0xb4 unless noted)

| what | position | font | content | condition |
|---|---|---|---|---|
| IP text (mode 1) | (REF7.x0+8, REF7.y0+4) = (410,359) | +0xb4 (Ui_DrawTextf (0x456520)) | `+0x388` + `"|"` cursor | always in mode 1 when `g_NetConnectionType (0x4a07f0) == 1`; cursor appended while `sin(GetTickCount()·0.01) > 0` (period 628.3 ms, 50 % duty) |
| session name | mode 2: (REF10.x0+4, REF10.y0+4) = (270,357); modes 0/1: (REF8.x0−92, REF8.y0−24) = mode 1 (82,364), mode 0 (84,343) | +0xb4 | session record +0x10 of `sel` (`+0x384`) | `net+0x38 != 0` |
| status message | mode 2: (270,357); modes 0/1: (REF9.x0−92, REF8.y0−24) = mode 1 (−72,364), mode 0 (−72,343) | +0xbc (Ui_DrawTextfAlt (0x456580)) | `+0x488`: `"No Session Found"` s_NoSessionFound @0x48c9a0 or `"Invalid IP Address"` s_InvalidIpAddress @0x48c9b4 | `+0x488[0] != 0` |

The off-screen x = −72 for the mode-1 message is what the code computes (disassembly 0x445477–0x445490: `[REF+0xb4]−0x5c`,
`[REF+0xa4]−0x18`).

### 6. Dynamic images (drawStatics 00444c00, frame 004451a0)

1. Elements 0..N−1 drawn at their REF rect, N = 6 (mode 0), 7 (mode 1), 10 (mode 2).
2. Mode 0 and `g_NotifyGameSpy` (0x4a07ec): element 6 (tick in notify box) at REF 7.
3. `+0x58c` (search pending): element 11 (`main_multi_popup.jpg`) opaque at (212,194) (only mode 2 sets it).
4. Default static pass (nothing, no optVars).
5. Frame: mode 2 and `g_MpSearchDone (0x4a0b00) == 1` (a search has completed): element 10 (ticked search box) at REF 6.

No framework popups.

### 7. Keyboard (update 00445a40, slot 5)

| key | action |
|---|---|
| Esc (DIK 1) | play-if-idle sound 8 (`Start_1.WAV`), Mp_ShutdownAndReturnToMenu (0x4103d0) → 0x00 |
| Enter (0x1c) or keypad Enter (0x9c) | if host flag (`race+0x308`) == 0: connect, return if no net or 0 sessions, join `sel`, error → 0x00; else connect, host session, GameSpy notify as Next. Then create the peer manager like Next and switch to 0x19 |

The Enter path tests the host flag, not the mode. The flag is only set by Next in mode 0 (which leaves the
screen), so Enter on the host screen performs a join attempt (code-derived).

IP entry (MpConnect_HandleIpEntry (0x444e80), called from frame in mode 1):

- Character: MpConnect_ReadTypedChar (0x4450e0) scans DIK 0..255, returns the first key that is both down and newly pressed and has a
  mapping in the keyboard's DIK→ASCII table (App_Construct (0x46ec70)): `0-9` (main row and keypad), `A-Z` (upper case, no
  shift handling), `; ' , . - = [ ] \ /`, keypad `.` (DIK 0x53). No space. Appended (`"%s%c"`) only while
  `strlen < 15`. No sound.
- Backspace (DIK 0x0e): delete the last char (if any).
- Enter / keypad Enter: clear message, validate (MpConnect_ValidateIpAddress (0x444d70)): message = `"Invalid IP Address"`; if
  `strlen > 6` and exactly 3 `'.'` among chars `[1..len−1]`: reset net `+0x60/+4`, connect `"Internet TCP/IP"` to
  the typed address (cpDPFrame::connect (0x40eb70)); on error clear the error and keep the message; else clear the IP text and the
  message, enumerate sessions (cpDPFrame::enumSessions (0x40ef00), blocking); none → `"No Session Found"`; `sel = 0`.
  The same Enter press is also seen by slot 5 (runs earlier in the frame), which tries a join first.

LAN search timer (frame): while `+0x58c`: `+0x590 −= frameDt`; when ≤ 0: clear message, host flag = 0
(cpGameStats::setHost (0x417ad0)(race,0)), connect, enumerate (cpDPFrame::enumSessions (0x40ef00)); none → `"No Session Found"`; `sel = 0`,
`g_MpSearchDone (0x4a0b00) = 1`, `+0x58c = 0`. The 0.3 s delay exists so the "please wait" panel is drawn before the blocking
enumeration.

Every frame: if `g_NetConnectionType (0x4a07f0) == 1` and the TCP/IP service provider is missing (cpDPFrame::hasServiceProvider (0x40f4d0) substring search of
the provider list) → 0x00.

### 8. Sounds

| id | when |
|---|---|
| 1 ButtonClick | any click with a pick key (framework) |
| 3 MouseOver | hover on Back/Next/arrows |
| 8 Start_1.WAV | Esc (play-if-idle) |

No voice tip.

## B. Multiplayer lobby 0x19

### 1. Header

| item | value |
|---|---|
| screen id | 0x19 |
| vtable | vt_MpLobbyMenu 0x479bb8 |
| ctor | 00441dd0 (backdrop `menu\multiplayer lobby\multilobby_background.jpg`, `multilobby_hit.tga`, `multilobby_ref.tga`; chat deque at +0x484) |
| slot 0 | 00442240 dtor |
| slot 1 | 0042ffa0 default hover |
| slot 2 | 00442340 drawStatics (§6) |
| slot 3 | 00443a20 click (§4) |
| slot 4 | 00442d90 postCursor: network poll + chat typing (§8) |
| slot 5 | 00443f30 update: Esc → leave (00443f50) |
| slot 6 | 004442d0 enter |
| slot 7 | 00443120 frame (§5) |
| helpers | 00443f50 leave lobby; 004425c0 add chat message; 00442b10 draw chat; 00442980 typed char |

Members: `+0x384` chat input (char[]), `+0x484..+0x4b0` deque of chat lines `{char* name, char* text, int hasName}`
(`+0x490` front, `+0x4b0` size), `+0x4b4` ring index (0..17) into 18 text buffers of 255 bytes at `+0x4b8` and
name buffers of 40 bytes at `+0x3686`, `+0x3e5c` winner (0 none, 1 racer 1 / local, 2 racer 2 / remote),
`+0x3e60` prize paid, `+0x3e68` (double) state-resend timer.

Entry points:

| from | function | trigger |
|---|---|---|
| setup 0x16/0x17/0x18 | 004455b0 case 10, 00445a40 | Next / Enter after host or join |
| race end | 00423160 (race type 3) | after every MP race (posts result chat lines, §9) |
| garage 0x0c | 0043d360 (click), 0043e560 (Esc) | Back when `g_RaceType (0x4a04e8) == 3` (calls Mp_SendLobbyState (0x411540) first) |
| profile 0x0a | 0044c220, 0044c2b0 | Back when race type 3 and the profile has a car (else 0x12 shopper) |

### 2. Art

Backdrop `menu\multiplayer lobby\multilobby_background.jpg`; REF 30 rects, HIT 13 rects.

### 3. Elements (enter 004442d0)

All images in `menu\multiplayer lobby\`. Statics have optVar 0 and are drawn by slot 2 only.

| idx | rid | REF rect | image | kind | pick | on screen |
|---|---|---|---|---|---|---|
| 0 | 23 | (340,463,419,489) | multilobby_countryroad_roll.JPG (80x27) | static | — | track button "Country Road" selected (track 0) |
| 1 | 21 | (340,434,419,460) | multilobby_officepark_roll.JPG | static | — | "Office Park" selected (track 1) |
| 2 | 15 | (340,344,419,370) | multilobby_mainstreet_roll.JPG | static | — | "Main Street" selected (track 2) |
| 3 | 17 | (340,373,419,399) | multilobby_river_roll.JPG | static | — | "River" selected (track 3) |
| 4 | 19 | (340,403,419,429) | multilobby_lake_roll.JPG | static | — | "Lake" selected (track 4) |
| 5 | 25 | (340,494,419,520) | multilobby_dragstrip_roll.JPG | static | — | "Drag Strip" selected (track 5) |
| 6 | 11 | (65,246,360,302) | multilobby_racer1_winner.JPG (296x57) | static | — | racer 1 winner banner |
| 7 | 12 | (440,246,735,302) | multilobby_racer2_winner.JPG (296x57) | static | — | racer 2 winner banner |
| 8 | 1 | (268,124,343,158) | multilobby_racer1_ready_roll.JPG (76x35) | static | — | racer 1 "Ready" lit |
| 9 | 2 | (641,125,717,157) | multilobby_racer2_ready_roll.JPG (77x33) | static | — | racer 2 "Ready" lit |
| 10 | 0 | (552,49,631,99) | multilobby_gamespy.jpg (80x51) | static | — | GameSpy logo |
| 11 | 0x1c | (399,546,506,589) | multilobby_garage_roll.jpg (108x44) | rollover | 0xd4000000 | "To the garage" |
| 12 | 0x1b | (259,546,366,589) | multilobby_profile_roll.jpg (108x44) | rollover | 0xd8000000 | "Change profile" |
| 13 | 0x1a | (10,546,92,590) | multilobby_back_roll.jpg (83x45) | rollover | 0xdc000000 | Back |
| 14 | 0x1d | (700,546,782,590) | multilobby_race_roll.jpg (83x45) | rollover | 0xd0000000 | RACE!! |

#### 3a. All REF rects (MULTILOBBY_REF.REF)

| rid | rect | use |
|---|---|---|
| 0 | (552,49,631,99) | GameSpy logo |
| 1 | (268,124,343,158) | racer 1 Ready button |
| 2 | (641,125,717,157) | racer 2 Ready indicator |
| 3 | (220,127,252,154) | racer 1 Rep box (text) |
| 4 | (596,127,628,154) | racer 2 Rep box (text) |
| 5 | (174,161,341,186) | racer 1 Name |
| 6 | (549,161,716,186) | racer 2 Name |
| 7 | (174,190,341,215) | racer 1 Last Time |
| 8 | (549,190,716,215) | racer 2 Last Time |
| 9 | (174,219,341,244) | racer 1 Wins |
| 10 | (549,219,716,244) | racer 2 Wins |
| 11 | (65,246,360,302) | racer 1 winner banner |
| 12 | (440,246,735,302) | racer 2 winner banner |
| 13 | (431,312,780,339) | chat row 6 (oldest shown) |
| 14 | (431,341,780,368) | chat row 5 |
| 15 | (340,344,419,370) | track Main Street |
| 16 | (431,370,780,397) | chat row 4 |
| 17 | (340,373,419,399) | track River |
| 18 | (431,399,780,426) | chat row 3 |
| 19 | (340,403,419,429) | track Lake |
| 20 | (431,428,780,455) | chat row 2 |
| 21 | (340,434,419,460) | track Office Park |
| 22 | (431,457,780,484) | chat row 1 (newest) |
| 23 | (340,463,419,489) | track Country Road |
| 24 | (432,490,779,515) | chat input line |
| 25 | (340,494,419,520) | track Drag Strip |
| 26 | (10,546,92,590) | Back |
| 27 | (259,546,366,589) | Change profile |
| 28 | (399,546,506,589) | To the garage |
| 29 | (700,546,782,590) | RACE!! |

HIT (MULTILOBBY_HIT.HIT): 0xff (268,124,343,158) racer 1 Ready, 0xfc (641,125,717,157) racer 2 Ready,
0xf8 Main Street, 0xf4 River, 0xf0 Lake, 0xec Office Park, 0xe8 Country Road (REF 15/17/19/21/23 rects),
0xe0 (432,490,779,515) chat input, 0xe4 Drag Strip (REF 25), 0xdc Back, 0xd8 profile, 0xd4 garage,
0xd0 RACE (REF 26–29 rects).

### 4. Buttons / actions (click 00443a20)

Registered elements (switch on rid):

| rid | action | target |
|---|---|---|
| 0x1a Back | MpLobby_Back (0x443f50): Net_Shutdown (0x412e80) (shut network), clear chat deque | 0x00 |
| 0x1b profile | clear racer 1 ready (cpGameStats::clearRacerReady (0x417b10)(race,0)) | 0x0a |
| 0x1c garage | clear racer 1 ready | 0x0c |
| 0x1d RACE | `g_RaceType (0x4a04e8) = 3`; **host only** (host flag), remote present (`+0x828`), remote ready (`+0x120`); otherwise nothing. Then `race+0x11c = 0`, track level name (cpGameStats::getTrackLevelName (0x4183a0)) → `race+0x138`, set up local car (Car_BuildRaceCarRecord (0x408b20), cpGameStats::setPlayerCar (0x417b80)) and remote car (remote+0x12c, CarStats_Dump (0x419000), CarRecord_CopyFrom (0x440f10), cpGameStats::setOpponentRecord (0x417d90)), `g_ReplayPlayback (0x4a04ec) = 0` (not replay), `+0x3e60 = 0`, send start (Mp_SendStartRace (0x4103f0)(g_LobbyNet (0x49e978))), `g_RaceStartRequested (0x4a0354) = 1` (leave menus and load race, loading.md) | race |

The local Ready flag is not required to start.

Other pick keys (not registered elements). A local table maps track keys to track index:
`0xf8→2 Main Street, 0xf4→3 River, 0xf0→4 Lake, 0xec→1 Office Park, 0xe8→0 Country Road, 0xe4→5 Drag Strip`.

- Host and key in the table: `g_RaceLocation (0x4a04f0) = index`, clear racer 1 ready, send state (Mp_SendLobbyState (0x411540)).
- Otherwise: key 0xff (racer 1 Ready) toggles racer 1 ready (cpGameStats::getRacerReady (0x417b60)/b30/b10); then send state. Any other key
  (0xfc, 0xe0, track keys on the client) only sends the state.

Track index → level (cpGameStats::getTrackLevelName (0x4183a0)): 0 `TRACK_TEST_00.LVL`, 1–4 `TRACK_%02d.LVL`, 5 `TRACK_DRAG_01.LVL`.

### 5. Text fields (frame 00443120; all font +0xb4 Ui_DrawTextf (0x456520) unless noted)

The frame returns at once unless this screen is current (`g_CurrentScreen (0x4a0b40) == this`).

| field | position | format | source | condition |
|---|---|---|---|---|
| racer 1 Rep | (224,131) = REF3+4 | `"%d"` | Profile_GetTotalRespect (0x463b60)(profiles) = profile+0x38 + current car rep (cpCarStats::getPartRespect (0x4062d0)) | always |
| racer 1 Name | (178,165) = REF5+4 | `"%s"` / `"Host: %s"` s_FmtHost @0x48c5d0 | player name `g_ProfileName` (0x4a0c38) | "Host: " when host flag |
| racer 1 Last Time | (178,194) = REF7+4 | `"--.--"` s_NoTime @0x48bc0c if no MP race yet (wins+losses+ties = 0) or time ≤ 0; `"%4.2f"` if 0 < t ≤ 90; `"DQ"` s_DQ @0x48c5cc if t > 90 | `g_PlayerET` (0x4a07d0) | always |
| racer 1 Wins | (178,223) = REF9+4 | `"%d of %d"` s_FmtDOfD @0x48aeec | `g_MpLocalWins` (0x4a07fc), total = 07fc+0800+0804 | always |
| racer 2 Rep | (600,131) = REF4+4 | `"%d"` | remote +0x21e (u16) | remote present |
| racer 2 Name | (553,165) = REF6+4 | `"%s"` / `"Host: %s"` | remote +4 | "Host: " when remote +0x124 |
| racer 2 Last Time | (553,194) = REF8+4 | as racer 1 | `g_OpponentET` (0x4a07cc) | remote present |
| racer 2 Wins | (553,223) = REF10+4 | `"%d of %d"` | `g_MpRemoteWins` (0x4a0800) | remote present |
| chat | §8 | | | |

Each frame while a remote is present, racer 2 ready (`race+0x318`) mirrors remote `+0x120`.

**Bet**: `bet = (min(localTier, remoteTier) + 1) × 25` dollars. Local tier Profile_UpdateRespectLevel (0x4605c0) from rep r:
r < 20 → 0, < 35 → 1, < 55 → 2, < 70 → 3, else 4 (the backdrop says 0-20/20-40/…/80-100: the art and the code
disagree). Remote tier = remote +0x21c.

**Winner / prize**: `+0x3e5c` is set by race end (Mp_SetRaceWinner (0x456390) via Race_ProcessResults (0x423160)): local time < remote time → 1,
else 2 (equal times → 2); both DNF → stays (ties counter). If both last times > 90 → `+0x3e5c = 0`. When
`+0x3e5c == 1` and `+0x3e60 == 0`: `+0x3e60 = 1`, add `bet` to money (Profile_AddMoney (0x463e70): profile+0x34 += bet,
lifetime winnings +0x128 += bet), add chat line speaker `"Judge"` text `"<name> wins $<bet>"` (`"%s wins $%d"`
s_FmtWinsMoney @0x48c5c0), send it to the peer as a Judge line (Mp_SendChatAsSpeaker (0x410ae0)). The loser pays nothing in this code.

If no remote is present: `g_MpLocalWins (0x4a07fc) = g_MpRemoteWins (0x4a0800) = g_MpTies (0x4a0804) = 0`, `g_OpponentTargetTime (0x4a05e8) = 0`.

Every frame `+0x3e68 += frameDt`; above 5.0 s (`[0x4796d0]`) → send state (Mp_SendLobbyState (0x411540)), reset.

### 6. Dynamic images (drawStatics 00442340)

Order: racer 1 Ready lit (idx 8 at REF 1) if ready[0]; racer 2 Ready lit (idx 9 at REF 2) if ready[1]; selected
track (element index = `g_RaceLocation` (0x4a04f0), i.e. idx 0–5 above, at its rid); winner banner idx 6 (REF 11) if
`+0x3e5c == 1`, idx 7 (REF 12) if `== 2`; then the default static pass. Frame: GameSpy logo idx 10 at REF 0 if
`g_NotifyGameSpy (0x4a07ec) && g_NetConnectionType (0x4a07f0) == 1`.

### 7. Popups

None.

### 8. Chat and keyboard

postCursor 00442d90 (slot 4, after the cursor, every frame):

1. Net_PollMessages (0x410fe0)(g_LobbyNet (0x49e978)): process network messages.
2. Typed char (MpLobby_ReadTypedChar (0x442980), same table as §A.7): Left/Right Shift (DIK 0x2a/0x36) down → `toupper`, else
   `tolower`. Appended if the width (font +0xb4, Ui_GetTextfWidth (0x456640)) of `input+char` < 347 (= REF24.x1 − REF24.x0).
   Sound 2 `KeyHit.WAV` (restart) per char.
3. Space (DIK 0x39) pressed: append `' '` under the same width test. No sound.
4. Backspace (0x0e): delete last char.
5. Enter (0x1c): if input non-empty: add chat line (player name, input), send it (Mp_SendChat (0x410a70)), clear input.
   Keypad Enter is not handled here.

Esc (slot 5, 00443f30): MpLobby_Back (0x443f50) → 0x00.

Input line (MpLobby_DrawChat (0x442b10)): at (436,494) = REF24+4, font +0xb4, input + `"|"` while
`sin(GetTickCount()·0.01) > 0`.

Add line (MpLobby_AddChatLine (0x4425c0)(name, text)): `s = ": " + text` (`": %s"` s_FmtColonS @0x48c5ac). Split into lines: for each line the
width budget is 347 − width(name) (first line) or 347 (later lines); characters are appended while the budget is
> 0, each subtracting its own width (`"%c"`), so a line may overshoot by one character. Before each push, if the
deque holds more than 20 lines the oldest (back) is removed. Each line is pushed to the front with
`hasName = (line index == 0)`. Plays sound 2 (play-if-idle) once per message.

Draw (MpLobby_DrawChat (0x442b10)): the 6 newest lines, newest at REF 22, then REF 20, 18, 16, 14, 13 (x = REF.x0+4 = 435,
y = REF.y0+4 = 461, 432, 403, 374, 345, 316). A line with `hasName`: name in font +0xbc (Ui_DrawTextfAlt (0x456580)) at x,
then the text in font +0xb4 at `x + width(name)` (width in font +0xb4); otherwise the text at x.

System lines (frame): when the chat is empty and `g_LobbyPeersRacing` (0x49e980) (peers racing: set when the start message is
handled in Mp_OnStartRace (0x4106d0), cleared by the race once both MP times exist, Race_UpdateMpCountdownSync (0x4244c0)) → add `"System"`:
`"The players are racing."` and `"System"`: `"Please wait for a moment."`.

### 9. Sound / music / voice tips

| id | when |
|---|---|
| 1 ButtonClick | any click (framework) |
| 2 KeyHit | each typed char (restart); each added chat message (play-if-idle) |
| 3 MouseOver | hover on the 4 rollovers |

No voice tip. The menu ambience loop keeps playing (framework).

Race-end chat lines (Race_ProcessResults (0x423160), race type 3) posted with Mp_PostChatLine (0x456320) into this screen's chat before the
switch to 0x19: local `"<name>: %2i.%02i <tag>"` (`": %2i.%02i %s"` s_FmtMpResultTime @0x489b60, time×100 truncated; times < 0 count
as 30.0) with tag `"(Winner)"`, `"(Tie)"` or `" "`; `": DNF"` if the local result state is 4. Remote line likewise
with the remote name, `": DNF"` if remote time > 90. Details of the result logic: race.md.

## 10. UNKNOWN

- Network message formats (Mp_SendLobbyState (0x411540), Net_PollMessages (0x410fe0), Mp_SendChat (0x410a70), Mp_SendChatAsSpeaker (0x410ae0), Mp_SendStartRace (0x4103f0)) and how the
  client reaches the race (start message handler Mp_OnStartRace (0x4106d0)) — not part of the UI.
- Whether the mode-1 status message at x = −72 is visible at all (renderer clipping not checked).
- Fonts +0xb4 and +0xbc are the same glyphs at the same 0.53 scale (cpMenuSystem::create (0x457da0)), i.e. identical.
- `+0x384` (selected session) is uninitialised until the first enumeration; behaviour of the arrows before
  that depends on heap contents (count is 0 then, so the arrows do nothing).
