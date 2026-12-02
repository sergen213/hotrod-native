# Multiplayer: original protocol (DirectPlay 4 + GameSpy QR) and the port's LAN protocol

Sources: `analysis/decomp/HotRod/decomp.c` (Ghidra 12), objdump of `HotRod.exe`, constants read from the PE.
Modules `cpDPFrame.cpp` (0x40dc40..0x40ff10), `cpDPMessages.cpp` (0x4103d0..0x411b00), `cpDPSession.cpp`
(0x412070..0x412ed0), `cpGameSpyQuery.cpp` (0x417100..0x417700), GameSpy QR1 SDK (0x46e3a0..0x46f000),
remote car `cpJeepNet` (vtable vt_cpJeepNet 0x4798ec). UI side: `screens/multiplayer.md`. Race side: `race.md` §6 (type 3).
Tags as in `research.md`: [VERIFIED] read in code, [INFERENCE] reasoned, UNKNOWN.

## 1. Summary

| item | value |
|---|---|
| session layer | **DirectPlay 4** (`IDirectPlay4A`, dplayx.dll), service provider TCP/IP only (IPX branches dead) |
| players | **2** (`dwMaxPlayers = 2`; a third joiner is kicked) |
| transport of game messages | `IDirectPlay4::SendEx(..., DPSEND_GUARANTEED, ...)` for **every** message, incl. per-frame car state |
| what is synced in the race | remote car pose (body + 4 wheel world matrices), |speed|, nitro-fired one-shot, sender clock — every frame |
| race start | each side freezes its countdown until the peer reports "level loaded"; no host-chosen start time |
| result | each side sends its own ET; both decide the winner locally from the two ETs |
| chat | yes, lobby only (`{name[32], text[64]}`), plus "Judge" prize lines |
| internet listing | GameSpy QR1 (query & reporting) — initialised with the **wrong gamename/key** (§7) |
| port of this project | native LAN protocol (§8), not wire-compatible (§6) |

## 2. DirectPlay usage [VERIFIED]

GUIDs (read from HotRod.exe):

| address | GUID | identity |
|---|---|---|
| k_CLSID_DirectPlay 0x47a138 | d1eb6d20-8923-11d0-9d97-00a0c90a43cb | CLSID_DirectPlay |
| k_IID_IDirectPlay4A 0x47a148 | 0ab1c531-4745-11d1-a7a1-0000f803abfc | IID_IDirectPlay4A |
| k_CLSID_DirectPlayLobby 0x47a108 | 2fe8f810-b2a5-11d0-a787-0000f803abfc | CLSID_DirectPlayLobby |
| k_IID_IDirectPlayLobby3A 0x47a118 | 2db72491-652c-11d1-a7a8-0000f803abfc | IID_IDirectPlayLobby3A |
| k_DPSPGUID_TCPIP 0x47a128 | 36e95ee0-8577-11cf-960c-0080c7534e82 | DPSPGUID_TCPIP |
| k_DPAID_ServiceProvider 0x47a0f8 | 07d916c0-e0af-11cf-9c4e-00a0c905425e | DPAID_ServiceProvider |
| k_DPAID_INet 0x47a0e8 | c4a54da0-e0af-11cf-9c4e-00a0c905425e | DPAID_INet |
| k_DPAID_INetPort 0x47a0d8 | e4524541-8ea5-11d1-8a96-006097b01411 | DPAID_INetPort |
| k_DPlayApplicationGuid 0x477e38 | **4de1b25b-baf0-42f6-aac5-71405827e671** | application GUID (`guidApplication`, DPFrame+8) |

Framework object `g_NetFramework` (0x49a950) (0x280 bytes, ctor `cpDPFrame::cpDPFrame` (0x40dc40)), created when the main menu MULTIPLAYER button
is pressed. `cpDPFrame::checkLobbyLaunch` (0x40e080) first asks `IDirectPlayLobby3::GetConnectionSettings` whether the game was **lobby
launched** (GameSpy Arcade / any DirectPlay lobby: "Lobbied Session", "Launching Lobby[ as Host]"); then race type
3 is set directly (cpDPFrame::checkLobbyLaunch+0x208 0x40e288). Otherwise "Not Lobbied" and the setup screens run.

| step | function | DirectPlay call |
|---|---|---|
| connect | `cpDPFrame::connect (0x40eb70)(net, "Internet TCP/IP", address)` | `CoCreateInstance(CLSID_DirectPlay, IID_IDirectPlay4A)`, enumerates connections, builds a DPADDRESS (`cpDPFrame::buildDPAddress` (0x40e6e0): SP + INet host string), `InitializeConnection` (vtbl +0x98) |
| enumerate | `cpDPFrame::enumSessions` (0x40ef00) | `EnumSessions(desc{guidApplication}, timeout 0 = SP default, cb cpDPFrame::enumSessionsCallback 0x40ee40, flags 0x81 = AVAILABLE \| RETURNSTATUS)`; blocking. Record = guidInstance + name (+0x10) + dwUser1 (+0x110) |
| host | `cpDPFrame::hostSession (0x40e9e0)(net, name, 1)` | `Open(desc, DPOPEN_CREATE)`; desc: `dwFlags 0x44` = MIGRATEHOST \| KEEPALIVE, `dwMaxPlayers 2`, `lpszSessionName "%s's Game"` (s_SessionNameFmt @0x48873c), **`dwUser1 = 3`** (race type multiplayer) |
| join | `cpDPFrame::joinSession (0x40e870)(net, index)` | `Open(desc{guidInstance}, DPOPEN_JOIN)`; race type := session dwUser1 |
| player | `cpDPSession::createPlayer` (0x412cb0) | `CreatePlayer(DPNAME{short = player name}, event, NULL, 0, flags)`: host `0x100` (DPPLAYER_SERVERPLAYER), client 0 |
| receive | thread `Net_ReceiveThreadProc` (0x412d80) | waits on the player event, `Receive(DPRECEIVE_ALL, buf 0x800)` until empty, copies each message into a mutex (`"GameSyncMutex"`) protected queue (`Net_QueueReceivedMessage` (0x410b70)) |
| dispatch | `Net_PollMessages` (0x410fe0) | main thread drains the queue once per frame (lobby postCursor and race frame end) |
| send | `Net_SendMessage` (0x411a70) | `SendEx(from = own id, to = 0 (all) or player, DPSEND_GUARANTEED, buf, 20 + size, prio 0, timeout 0)` |
| shutdown | `Net_Shutdown` (0x412e80) | stops the thread, releases objects |

System messages (`Net_HandleSystemMessage` (0x410e50), `idFrom == 0`):

| DPSYS | value | handling |
|---|---|---|
| HOST | 0x101 | host migration: if not in a race clear "racing"; host flag := 1; clear both ready flags; send lobby state |
| CREATEPLAYERORGROUP | 3 | re-enumerate players (`cpDPSession::enumeratePlayers` (0x412a20)), send lobby state; host with more than one remote: send **Kick (6)** to the new player and `DestroyPlayer` it |
| DESTROYPLAYERORGROUP | 5 | in a race: remote car marked gone (`Mp_OnRemoteCarDestroyed` (0x424950)); remove from the player map, re-enumerate |
| SESSIONLOST etc. | — | not handled |

Player map: `g_LobbyPeerManager` (0x4a01c8) (0x82c bytes) hash `+0x810` dpid → record; record layout in `screens/multiplayer.md`
(+4 name, +0x104/+0x108 loaded flags, +0x120 ready, +0x124 is host, +0x128 lane, +0x12c car record, +0x21c bet
tier, +0x21e rep).

## 3. Game messages [VERIFIED]

Every message is `{u32 idFrom, u32 idTo, u32 (local pointer, garbage on the wire), u32 size, u32 type}` (20 bytes)
followed by `size` payload bytes (`Net_SendMessage` (0x411a70)). Dispatch `Net_DispatchGameMessage` (0x410f30) on `type`; unknown → assert
"Unknown Game Message".

| type | name | sender (when) | payload | receiver |
|---|---|---|---|---|
| 0 | lobby state | `Mp_SendLobbyState` (0x411540): every lobby click, every 5 s in the lobby (`[0x4796d0]=5.0`), garage/profile Back, on DPSYS 3/0x101 | 0x128 bytes, below | `Mp_OnLobbyStateMsg` (0x411110): copies into the remote record, mirrors ready → racer-2 ready; a message from the host also sets track, race type 3, GameSpy flag and "racing". In a race with "racing" = 0 the remote car is reset (`0x42bd20`) |
| 1 | chat | `Mp_SendChat` (0x410a70) (Enter in the lobby), `Mp_SendChatAsSpeaker` (0x410ae0) (speaker "Judge") | `char name[32]; char text[64]` (strncpy) | `Mp_OnChatMsg` (0x410b50) → add chat line |
| 2 | car state | `Mp_SendCarState` (0x423a10) each race frame (timer `t -= dt·30`, reset 0.1 → effectively every frame) | 0x108 bytes, below | `Mp_OnCarState` (0x423e40) → remote car snapshot queue (+0x460) |
| 3 | start race | `Mp_SendStartRace` (0x4103f0) host RACE!! | 0x68: `u32 ids[8]` (own id, then remotes), `u32 0`, `u32 order[17]` (1..n) — unused by the receiver | `Mp_OnStartRace` (0x4106d0): clear ready, set up own + remote car, lanes (client lane 1 / host lane 0), level name, `g_RaceStartRequested (0x4a0354) = 1` (load race) |
| 4 | loaded | `Mp_SendLoaded` (0x410210) once, first race frame (race+0x674) | 10 bytes (unused) | `Mp_OnLoaded` (0x410250): remote record +0x108 = 1 |
| 5 | finish time | `Mp_SendFinishTime` (0x424760) on local finish (ET) or disqualification (**100.0**) | `double et` | `Mp_OnFinishTime` (0x424900): race+0x2d0 = et; clears "last won" if the remote was faster |
| 6 | kick | `Mp_SendKick` (0x410390) host to a third player | 10 bytes (unused) | `Mp_ShutdownAndReturnToMenu` (0x4103d0): shut network, main menu |

### Lobby state (type 0, 0x128 bytes)

| off | type | field |
|---|---|---|
| 0x00 | char[32] | player name |
| 0x20 | u32 | ready (racer 1 of the sender) |
| 0x24 | u16 | track 0..5 |
| 0x28 | u32 | is host |
| 0x2c | u32 | Notify GameSpy |
| 0x30 | u16 | peers racing (lobby `g_LobbyPeersRacing` (0x49e980)) |
| 0x34 | 0xF0 | car record (`Car_BuildRaceCarRecord` (0x408b20), physics.md §2): +0 quarter time, +8 **MSVC6 `std::string` object** (CMX name), +0x18.. paint floats, +0x30 char[160], +0xd0 u16 nitro level, +0xd4..+0xec seven mods |
| 0x124 | u16 | bet tier (`Profile_UpdateRespectLevel` (0x4605c0)) |
| 0x126 | u16 | rep (`Profile_GetTotalRespect` (0x463b60)) |

Quirk [VERIFIED code, consequence INFERENCE]: the car record embeds a `std::string` by value, so the sender's heap
pointer travels over the wire and the receiver does `string::assign(remoteObject)` — it copies `len` bytes from
that foreign address in its own process. Both machines run the same exe with similar heap layouts, so this
usually reads *some* string (possibly the receiver's own car name); it may also crash.

### Car state (type 2, 0x108 bytes, static buffer g_MpCarStateBuffer 0x4a08e0)

| off | content |
|---|---|
| 0x00 | body world position (3 float) |
| 0x0c | body world rotation (3×3 float) |
| 0x30 | 4 wheel world positions |
| 0x60 | 4 wheel world rotations (3×3) |
| 0xf0 | \|speed\| (jeep +0x4c) |
| 0xf4 | nitro fired this frame (race+0x134, set by the nitro key) → remote plays its nitro sound (+0x308) and effect |
| 0xf8 | second one-shot → remote sound +0x30c; never set by the sender [INFERENCE: static zero] |
| 0x100 | double sender game clock (race+0x250) |

Remote car (`cpJeepNet`): not simulated. Each frame it consumes the queue keeping the previous and newest snapshot,
interpolates between them on the sender clock (gaps < 0.01 s snap), and places body and wheels. Without snapshots
for 2700 frame units (= 90 s) it is marked dead (+0x7e0).

## 4. Race flow (type 3) [VERIFIED]

1. Host lobby RACE!! (remote present and remote ready; local ready not required) → type 3, both load the level.
2. First race frame: each side sends **Loaded (4)**.
3. `Race_UpdateMpCountdownSync` (0x4244c0) (every frame): until every remote record has +0x108 (or +0x104) set, the countdown race+0x290
   does not run (the extra delay g_MpTreeStartDelay `0x4a0a38` is 0). So each machine starts its own christmas tree when it receives
   the peer's Loaded — the start skew equals the one-way latency; there is no agreed start time.
4. Per frame: send car state (3).
5. Finish (ev 1): ET = race clock − green time; send type 5; won if remote ET < 0 (not finished) or local < remote.
   DQ (ev 4, jump start / lane): send **100.0**, state 4. The 30 s timeout (ev 2) is ignored in type 3.
6. Race over when both ETs > 0 (`Race_UpdateMpCountdownSync` (0x4244c0)); "racing" cleared; results `Race_ProcessResults` (0x423160) case 3 (race.md §6),
   then back to the lobby 0x19, which shows the winner banner and pays the bet to the winner only.

Host vs client: host lane SPAWNPOINT01 (race+0x11c = 0), client SPAWNPOINT02; the lane rule's distance is negated
on the client (race.md §7).

## 5. Disconnects and timeouts

- DirectPlay KEEPALIVE detects a dead peer (SP timeout, typically tens of seconds [INFERENCE]) → DPSYS 5 → the
  remote panel empties; the remaining player stays in the lobby. If the host left, MIGRATEHOST makes the client
  host (DPSYS 0x101). During a race the remote car freezes; the race can only end if the remote ET arrives, so a
  peer that drops mid-race leaves the local race waiting until Skip/leave [INFERENCE from the over condition].
- No reconnect, no version check beyond the application GUID.

- **No race timeout, no car check.** In type 3 the 30 s timeout (ev 2) is ignored and the race only ends when both
  ETs are known (`Race_UpdateMpCountdownSync` (0x4244c0)); there is no Escape/abort during the race (Escape only skips the flyover,
  race.md §3). The lobby never calls the raceable check cpCarStats::isRaceable (0x406130) (its callers are at cpCarStats::getHorsePower+0x1f 0x40646f, Race_ProcessResults+0x5f5 0x423755,
  Race_ProcessResults+0x6ac 0x42380c, 0x4349d5, Garage_OnClick+0x99b 0x43dcfb, Garage_OnClick+0xa6c 0x43ddcc, Garage_OnClick+0xa9a 0x43ddfa, LastMinute_Enter+0xe7 0x440097, Career_ApplyStreetRaceResult+0x125 0x453255, none in the lobby 0x443xxx–0x445xxx). An
  unraceable car (hp 0) still creeps forward and finishes eventually, or gets DQ'd. A player who stops completely
  holds both machines in the race until one of them quits the game, which drops the peer. The port keeps this:
  `RaceLink::over()` also ends the race after the local finish if the peer is lost.

## 6. Interoperating with original Windows clients — feasibility

DirectPlay 4's wire protocol is publicly specified by Microsoft: **[MC-DPL4CS]** "DirectPlay 4 Protocol: Core and
Service Providers" and **[MC-DPL4R]** "DirectPlay 4 Protocol: Reliable". TCP/IP SP: session enumeration on
UDP/TCP **47624** (broadcast for LAN), then per-player TCP/UDP streams on dynamic ports (TCP 2300–2400, UDP
2350–2400) with the server connecting *back* to the client — NAT-hostile even in 2003.

| option | effort | notes |
|---|---|---|
| native protocol (implemented) | done (~900 LOC) | clean, NAT-friendly (client → host only), versioned |
| DP4 wire compatibility | high: EnumSessions/SessionReply, RequestPlayerId/AddForwardRequest/SuperEnumPlayersReply, CreatePlayer/DeletePlayer/Ping system messages, DPSP header + "play" signature, guaranteed delivery over the SP streams, the 20-byte game header, little-endian MSVC structs (0x128 / 0x108), plus emulating the std::string pointer quirk and world-space matrices from our 1D physics | estimated 2–4 k LOC + Windows/Wine test rig; mixed races would still differ (original physics/timing) |
| Wine `dplayx` | — | Wine's dplayx network SP is largely unimplemented, so original-vs-original under Wine is not a reference either [INFERENCE: not tested here] |

Decision: native protocol only. Cross-play with the 2003 exe is not worth the effort for a 2-player LAN feature.

## 7. GameSpy query & reporting [VERIFIED]

`GameSpy_StartQueryReport` (0x417190) (host Next/Enter with "Notify GameSpy" on and TCP/IP; logs "GAMESPY: Notified."):
`qr_init(NULL, ip NULL, baseport 0, gamename "moutlawne", secret "ydxboe", basic GameSpy_BasicCallback 0x417120, info 0x417100,
rules GameSpy_RulesCallback 0x4170e0, players GameSpy_PlayersCallback 0x4170c0, userdata g_GameSpyUserData 0x4a03d8)` (arguments verified in the disassembly at 0x4171e2..0x417249).
`baseport 0` → the SDK binds an **ephemeral UDP port** (getsockname) as the query port and announces it with
`\heartbeat\<port>\gamename\moutlawne` to `master.gamespy.com` UDP **27900** (0x6cfc). Responses:

| query | reply |
|---|---|
| `\basic\` | `\gamename\hotrod\gamever\1.0\location\US` |
| `\info\` | `\hostname\<session name>\mapname\<Test Track/Track 01..04/Bonus Track>\gametype\Standard\numplayers\<n>\maxplayers\2\gamemode\openplaying` |
| `\rules\` | empty |
| `\players\` | `\player_0\<local name>` + one per remote |

`moutlawne` is Midnight Outlaw Nitro's gamename (its key is `4o2uPk`), `ydxboe` is "Streetracer"'s key, while
`\basic\` claims `hotrod` (registered key `Tg4so9`). A master validating the `\secure\` challenge with the
gamename's key would reject these heartbeats, so the server list probably never showed Hot Rod games
[INFERENCE]. GameSpy shut down in 2014; OpenSpy lists neither title as tested.

Assessment: a GameSpy-compatible responder would only matter for OpenSpy listing, would need the bug-compatible
or corrected gamename, and the listed hosts would still be unreachable for original clients (DirectPlay, §6).
Not implemented. The "Notify GameSpy" toggle stays a stored setting (lobby logo only).

## 8. The port: native LAN protocol (`src/net`)

Semantics follow §2–§5; encoding is explicit little-endian, pointer-free.

- **Discovery** (`LanBrowser`): UDP datagram `"HRSQ" u32 version` to `255.255.255.255:47630` (Get sessions) or to a
  typed host (Join internet). A broadcast query is also sent to every interface's own broadcast address and to
  127.0.0.1 (the limited broadcast only leaves through the default route), replies from one host on several
  interfaces are listed once. Only joinable sessions (1 of 2 players) of the same version answer
  `"HRSR" version, tcp port, players, max, track, name` — like `DPENUMSESSIONS_AVAILABLE` with the app GUID.
- **Session** (`NetSession`): TCP 47630, frames `u16 length, u8 type, body`; `TCP_NODELAY`. Client sends
  `Hello{"HRSD", version, name}`; host answers `Welcome{host name, "%s's Game"}` or `Reject{Full|Version|BadHello}`
  (a third player → Full, original: Kick → main menu). Dead peers are detected by TCP keep-alive (idle 5 s,
  5 probes 2 s apart), so screens that do not poll (garage/profile during a session) never drop the peer;
  `Bye` on orderly leave. Host leaves → the client re-hosts on the same port (`BecameHost`, MIGRATEHOST).
- **Game messages** 0–6 keep the original ids and meaning (`net/protocol.h`): LobbyState (all 0x128 fields; the car
  record as CMX/paint/decal/rims/mods/quarter time/nitro), Chat (32/64-char limits), CarState (the port's 1-D
  physics state: distance, lateral, heading, pitch, speed, rpm, tach, steer, wheel spins, gear, flags, physics
  event bits incl. nitro-fired, sender clock), StartRace, Loaded, FinishTime (100.0 = DQ), Kick.
- **Race glue** (`net/mp_race.h`): `RemoteCar` (snapshot interpolation on the sender clock, 0.05 s render delay, no
  extrapolation, dead after 90 s), `MpRaceSync` (Loaded gate, ET exchange, over), result rules (`localWinsAtFinish`,
  `mpTally`, `lobbyWinner`, `mpBet`, `mpTimeText`).
- Screens 0x16–0x19 live in `src/net_ui` (`hr_net_ui`, spec `screens/multiplayer.md`); the session survives
  lobby → race → lobby in `net_ui::sharedState()`, the race gets it as `RaceSetup::net` (`net::RaceLink`).
- Tests: `tests/unit/net_session.cpp` runs discovery, join, full-session reject, lobby/chat, and a scripted race
  between two in-process sessions over 127.0.0.1; both sides agree on both ETs and the result.
  `tests/selftest/net_lobby.json` (UI hosts) and `net_join.json` (UI joins via internet IP and LAN search) play
  against a scripted peer thread in the same process (`net_peer_*` ops) through lobby, chat, ready, a full race
  and the results shown back in the lobby, on both backends.

## 9. UNKNOWN

- Exact DirectPlay TCP/IP SP keep-alive timeout (dplayx internals, not in HotRod.exe).
- Where `qr_process_queries` is pumped and the heartbeat interval (QR1 SDK default 5 min [INFERENCE]).
- What sets the remote record +0x104 (alternative countdown gate flag).
- Field meanings of the car record +0x04 and +0x28/+0x2c, and the sender of car-state +0xf8.
