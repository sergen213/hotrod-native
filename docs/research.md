# Hot Rod: American Street Drag — background research

Facts are labelled **[VERIFIED-LOCAL]** (checked in `_orig/` or `analysis/decomp/`; command/address given),
**[SOURCED]** (web source linked), or **[UNVERIFIED]** (claim seen but not confirmed, or inference).
Gaps are marked **UNKNOWN**.

## 1. Release and versions

| Fact | Status / source |
|---|---|
| Developer Canopy Games, publisher ValuSoft (a division of THQ Inc.), Windows, licensed from PRIMEDIA's *Hot Rod Magazine* | [SOURCED] [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Hot_Rod:_American_Street_Drag), [ValuSoft add-on page (archive)](https://web.archive.org/web/20031216015838/http://valusoft.com/products/hotrod-2.html), [2004 sequel press release](https://www.theautochannel.com/news/2004/09/27/236376.html) |
| US release date: Aug 20 2003 (GameSpy), Aug 30 (Kotaku), Aug 31 2003 (gamepressure, archive.org) — sources disagree, all August 2003 | [SOURCED] [GameSpy](http://pc.gamespy.com/pc/hot-rod-american-street-drag), [Kotaku](https://kotaku.com/games/hot-rod-american-street-drag), [gamepressure](https://www.gamepressure.com/games/hot-rod-american-street-drag/za180a), [archive.org ISO](https://archive.org/details/hot-rod_202104) |
| Our build: all binaries linked 2003-07-29/30 (HotRod.exe PE timestamp 2003-07-30 21:10:15 UTC); CD files dated 2003-07-30/31 → the user's copy is the gold-master v1.0 | [VERIFIED-LOCAL] PE header timestamps of `_orig/install/Program_Files/*`; `ls -la _orig/iso/extras` |
| Installer string table: `PRODUCT_VERSION=1.00.000`, `COMPANY_NAME=Canopy Games`, default dir `C:\Program Files\ValuSoft\Canopy Games\Hot Rod American Street Drag` | [VERIFIED-LOCAL] `_orig/install/_Support_English_String_Tables/value.shl`; manual p.1 |
| Source tree path on dev machine: `C:\dev\CinePlay23\HotRod\` (engine "CinePlay 2.3"), out dir `C:\dev\cineplay23\binHR` | [VERIFIED-LOCAL] `analysis/decomp/HotRod/strings.tsv` s_DevSourcePath 0x00488220, s_BuildOutDirPath 0x004885f4 |
| No official patch found. Trainer sites list only "v1.0" (Aug 2003 and Jun 2006 trainers) | [SOURCED, negative] [GameCopyWorld](https://gamecopyworld.com/games/pc_hot_rod.shtml) — absence of evidence, not proof |
| A demo existed ("Hot Rod: America Street Drag demo", ValuSoft) | [SOURCED] [CNET listing](https://download.cnet.com/hot-rod-america-street-drag-demo/3000-2115_4-10227182.html) (page not fetchable, title only). HotRod.exe contains a `cpDemoMaker.cpp` module (0x0048854c) — relation to the demo UNKNOWN |
| Budget/re-releases (e.g. later ValuSoft/Cosmi compilations) | UNKNOWN — none found. VideoGamer lists a "26 March 2006 (PC)" date ([link](https://www.videogamer.com/games/hot-rod-american-street-drag)) — [UNVERIFIED], could be a re-release or a database error |
| DRM: none on retail | [SOURCED] PCGamingWiki ("DRM-free"); GameCopyWorld lists protection "None" |

### CD contents (`_orig/iso`)
[VERIFIED-LOCAL]
- `Setup.ini`: InstallShield `[Startup] AppName=Hot Rod`, English only (`0x0009`), `UpdateURL=http://` (empty — no online update was configured).
- `autorun.inf`: `open=Setup.exe`, `icon=icon1.ico`.
- `extras/DX81eng.exe`, `extras/DX81NTeng.exe`: "DirectX cabpack for eng" — DirectX 8.1 redistributables (9x and NT/2000/XP variants).
- `extras/ar505enu.exe`: InstallShield PackageForTheWeb stub containing Acrobat Reader files (`\Reader\ACROFX32.DLL`, `ACROBAT.PDF`) — Adobe Acrobat Reader 5.0.5 English (version from filename convention, [UNVERIFIED]); for the PDF manual.
- `extras/ArcadeInstallHOTROD13c.EXE`: **GameSpy Arcade installer**, Wise Installation stub, version resource `CompanyName=Gamespy Industries, Inc.`, `FileDescription=GameSpy Arcade Install`. A Hot-Rod-branded bundle of GameSpy Arcade (the GameSpy matchmaking client); "13c" most likely = Arcade build 1.3c [UNVERIFIED]. Not needed by the game itself: HotRod.exe talks to GameSpy directly (§4). Payload is compressed; not unpacked.

`_orig/install/web/hotrod.html`: offline Hot Rod Magazine "Mission Statement" promo page (links www.hotrod.com) plus banner GIFs; no game data.

## 2. Engine: "Cine"/CinePlay, SurRender 3D, physics

| Claim | Verdict |
|---|---|
| PCGamingWiki: engine = **SurRender 3D** (Hybrid Graphics, Helsinki) | **Correct, verified.** `dx.dll` *is* the SurRender 3D runtime: strings `srInit() -- initializing SurRender` (0x1009ca38), `SurRender %s ` + `Build (` + `SVC 6.0` + `) (c) Hybrid Holding Ltd. 1994-1999` (0x1009cb3c…0x1009caf8), registry `hkcu:SOFTWARE/Hybrid` (0x100a310c); ~2000 exported `sr*` C++ classes (`srGERD`, `srCore`, `srScene`, `srNode`, …). [VERIFIED-LOCAL] `analysis/decomp/dx/strings.tsv`, `exports.tsv`. Source: [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Hot_Rod:_American_Street_Drag), Hybrid background: [Wikipedia](https://en.wikipedia.org/wiki/Hybrid_Graphics) (SurRender 3D 1996–2000; Hybrid acquired by Nvidia 2006) |
| Canopy's own layer: "Cine" DLLs (CineCore, Cine3D, CineBSP, CinePhysics, CineSound, Cineplay; classes `cp*`) built on top of SurRender (`sr*`) | [VERIFIED-LOCAL] imports in `analysis/decomp/*/imports.tsv`: every Cine*.dll imports `DX.DLL` and `sr*` classes |
| Direct3D 8 | `cpD3D8.dll` is a SurRender device-driver plugin (exports `srDDInitDevice`, `srDDGetDriverName`, `srDDGetDeviceCount`…) and the only module importing `D3D8.DLL`. SurRender 1999 predates D3D8, so Canopy wrote/adapted this D3D8 driver [INFERENCE from `cp` prefix]. [VERIFIED-LOCAL] |
| Cal3D used for skinned meshes (`CAL3D.dll`, `srCal3DMesh::initSurRenderModel`) | [VERIFIED-LOCAL] dx/strings.tsv 0x1009386e |
| Images via DevIL/ILU (2002-07 builds), zlib (`Cine_zlibdll.dll`), AVI video via `AVIFIL32`/`MSVFW32` (MPEG-4 codec installed from `_orig/install/MPEG4_Codec`) | [VERIFIED-LOCAL] imports |
| "Havok" | **Not Havok-branded.** `CinePhysics.dll` statically links **Ipion Virtual Physics** (string `ipion 99/07/10` at 0x1008ffec) plus qhull. Ipion was bought by Havok in 2000, which explains the claim. Details: `docs/re/physics.md`. [VERIFIED-LOCAL] |
| Code lineage: Canopy's previous drag game *Midnight Outlaw: Illegal Street Drag* (ValuSoft 2002, Nitro Edition 2003) | [SOURCED] [IGN ValuSoft list](https://www.ign.com/games/producer/valusoft), [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Midnight_Outlaw:_Illegal_Street_Drag). Leftovers in HotRod.exe: `cpHarleyGame.cpp`, `cpHarleyCam.cpp`, `cpJeep.cpp`, `cpPhyHarley` [VERIFIED-LOCAL] (Harley/Jeep names suggest shared code with other Canopy titles — which ones UNKNOWN) and the GameSpy gamename `moutlawne` (§4) |
| Canopy Games company history (location, founding, closure) | UNKNOWN — PCGamingWiki/GiantBomb company pages empty; MobyGames blocked (HTTP 403). The 2004 press release names the developer "Canopy Productions, Inc." |

## 3. System requirements and known issues

- Manual / PCGamingWiki: Win 98/ME/XP, PII-400 (PIII-600 rec.), 128 MB RAM, 375 MB disk, DirectX 8.1 3D card 16 MB (64 MB rec.), DX8.1 sound, 4× CD. [VERIFIED-LOCAL] `install/Manual/Hot Rod manual.pdf` lines 20–30; [SOURCED] PCGamingWiki.
- Resolution: `configs/gameoptions.ini` defaults `FULL_SCREEN 1`, `RES_WIDTH 800`, `RES_HEIGHT 600`, `RES_DEPTH 16`, five `TRACK_NAMES` (`TRACK_00..04.LVL`), `CONTROLLER -1` (0 none, 1 joystick, 2 gamepad, 3 wheel). [VERIFIED-LOCAL]. PCGamingWiki: "1024x768 maximum", no widescreen; Direct3D 8 on Win10+ needs a wrapper for vsync. [SOURCED]
- Specific community fixes (pink screen, wrong viewport, widescreen hacks, dgVoodoo/dxwrapper configs): **none found** for this title. One JustAnswer question describes "half the screen and weird green reds" on a modern PC ([link](https://www.justanswer.com/software/9ecv6-old-pc-game-not-running-correctly-fix-it.html), content blocked) — [UNVERIFIED]; consistent with a 16-bit/viewport problem but cause UNKNOWN. Runtime behaviour under Wine is the WineRef task's domain.
- 32-bit; PCGamingWiki suggests the generic LAA flag. [SOURCED]

## 4. Multiplayer: GameSpy + DirectPlay

[VERIFIED-LOCAL] unless noted:
- Two layers: **GameSpy query & reporting** for the server list, **DirectPlay 4 lobby** for the session itself.
  - `cpGameSpyQuery.cpp` (`GameSpy_StartQueryReport` (0x417190), "Starting up gamespy query and report") calls the GameSpy QR SDK init `qr_init` (0x46e3a0) with string `moutlawne` (s_GameSpySecretName 0x00489204) and a 6-byte key built on the stack `ydxboe`, then `qr_send_statechanged` (0x46e5d0).
  - Basic-info callback `GameSpy_BasicInfoCallback` (0x417270) replies `\gamename\hotrod\gamever\1.0\location\US` (gamename s_GameSpyGameName 0x004892c0 = `hotrod`, gamever s_GameSpyGameVer 0x004892c8 = `1.0`, location s_GameSpyLocation 0x004892cc = `US`).
  - Info callback `GameSpy_InfoCallback` (0x4172c0): `\hostname\`, `\mapname\` (Test Track / Track 01–04 / Bonus Track), `\gametype\Standard`, `\numplayers\`, `\maxplayers\2` (hard-coded 2 players), `\gamemode\` (`openplaying` initially).
  - Heartbeats: `\heartbeat\%d\gamename\%s` to `master.gamespy.com` UDP port **27900** (`0x6cfc`, decomp.c line ~74300).
  - Session: `CoCreateInstance(2FE8F810-B2A5-11D0-A787-0000F803ABFC, …, 2DB72491-652C-11D1-A7A8-0000F803ABFC)` (GUIDs read from HotRod.exe k_CLSID_DirectPlayLobby 0x0047a108/k_IID_IDirectPlayLobby3A 0x0047a118) = `CLSID_DirectPlayLobby` / `IID_IDirectPlayLobby3A` [identity from dplobby.h memory, UNVERIFIED online]; service provider string `Internet TCP/IP` (s_InternetTcpIp 0x00488664); modules `cpDPFrame/cpDPMessages/cpDPSession.cpp`. CineSound registers `SOFTWARE\Microsoft\DirectPlay\Applications\IWAAM` (0x10025424) — "IWAAM" UNKNOWN (likely leftover from another title).
- Registered GameSpy keys (OpenSpy's list): `hotrod` / secret `Tg4so9` ("Hot Rod, American Street Drag"), `hotrod2` / `AaP95r` (Garage to Glory), `moutlawne` / `4o2uPk` (Midnight Outlaw Nitro); `ydxboe` is the key listed for "Streetracer". [SOURCED] [openspy gslist_keys.h](https://github.com/openspy/wireshark-dissectors/blob/master/gslist_keys.h). So the shipped exe initialises QR with **Midnight Outlaw's gamename and a non-matching key** while answering queries as `hotrod` — likely a copy-paste bug, meaning internet listing may never have worked properly. [INFERENCE; the decompiled parameter mapping of `qr_init` (0x46e3a0) is partly garbled by Ghidra (unaff_ registers), confirm before relying on it.]
- GameSpy shut down 2014. OpenSpy's supported-games page is a JS app; no evidence that Hot Rod is supported or tested. [SOURCED, negative] [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Hot_Rod:_American_Street_Drag), [OpenSpy](https://openspy.net/supported-games). Manual: "Multiplayer will be facilitated via GameSpy for internet play… Host a game or Join a game." [VERIFIED-LOCAL] manual line 394.

## 5. Content, add-ons, mods

- 20 cars "hand-picked by the editors of Hot Rod magazine", 4 tracks, $5,000 start, Hot Rod Drag Race Tour, virtual magazine cover. [SOURCED] [archive.org description](https://archive.org/details/hot-rod_202104). Locally: `configs/cars/Car01..Car20.ini` (CMX `CarA_01`…`CarT_01`) plus 4 cheat cars `CarB/CarI/CarR/CarS.ini` (see `docs/re/economy.md`). [VERIFIED-LOCAL]
- **Official 2-car add-on**: ValuSoft download `HOTRODAD.EXE` — "1950's Delivery Wagon" and "1960's Coupe"; installer finds the game dir; cars are bought at "Rocco's used cars". [SOURCED] [ValuSoft page, Dec 2003 archive](https://web.archive.org/web/20031216015838/http://valusoft.com/products/hotrod-2.html); mirrored as "Add-On A" on [FilePlanet](https://fileplanet.download.it/p-4344/Hot-Rod-American-Street-Drag-Add-On-A). The identification as Chevrolet Nomad / Mercury Cougar is [UNVERIFIED] (the page never names makes; licensed car names are not used anywhere in the cfgs either). **The user's install does not contain these cars.** The exe enumerates cars by globbing `cfg\cars\*.ini` (0x00488314, used at Data_LoadCarInis+0x187 0x00405b17), so an add-on only needs to drop new ini/CMX/JPG files. [VERIFIED-LOCAL]
- Official modding docs on the disc: `modding/Car_Guide.pdf`, `modding/Decal_Modding.pdf` (custom decals from `Car_Texture_Templates/CAR_*.psd`, layers Background / Alpha To Use / Mask To Use / UV Template). [VERIFIED-LOCAL]
- Community mods: a Nexus Mods page exists for the game; mod #2 "Rework" was removed by staff. [SOURCED] [Nexus](https://www.nexusmods.com/hotrodamericanstreetdrag/mods/2). No other tools found.

## 6. Voice, series

- Menu/tip voice: **Dave McClelland**, "the voice of Hot Rod TV"; click his picture in menus for tips. [VERIFIED-LOCAL] manual lines 52–56. McClelland (1936/37–2022) was the long-time NHRA announcer. [SOURCED] [NHRA](https://www.nhra.com/news/2022/dave-mcclelland-famed-announcer-and-early-voice-nhra-passes-away), [MSHF](https://www.mshf.com/hall-of-fame/inductees/dave-mcclelland.html)
- Sequel: **Hot Rod: Garage to Glory** (2004, ValuSoft, developed by "Canopy Productions, Inc.", $19.99, 40 cars, grudge matches, "Pump Gas Drag" events). [SOURCED] [press release](https://www.theautochannel.com/news/2004/09/27/236376.html), [MobyGames](https://www.mobygames.com/game/14470/hot-rod-garage-to-glory). Not in scope for the port.

## 7. Implications for the port

1. **Do not emulate SurRender/Ipion APIs**; reimplement behaviour. But formats (`.cmx`, `.lvl`, `.pkg`, surfaces) are SurRender/Cine serialisations (`srBinStream`, `cpChunkIFStream`) — `dx.dll` exports give class/method names that document them (see `docs/re/cmx.md`).
2. **Physics fidelity** depends on Ipion semantics (`docs/re/physics.md`), not Havok.
3. **Rendering target**: D3D8-era, fixed function, 16-bit default 800×600, 4:3, max 1024×768 in the original. Port should render at native resolution but keep the 4:3 menu layout (menus are fixed-size JPG/TGA + `.REF/.HIT` maps) — letterbox/pillarbox menus; 3D view may widen (hor+) as an option, default matching the original FOV.
4. **Data-driven car list**: glob `cfg/cars/*.ini` like the exe, so the official 2-car add-on (and decal mods) drop in unchanged. Loading must also read loose files from the install dir (`configs/`, `Paint_Shop/`, `Candycoats/`, `covers/`) — the exe resolves both `resource.rod` and the install tree.
5. **Multiplayer**: original stack (GameSpy master + DirectPlay 4 lobby, max 2 players) is dead and the gamename/key look misconfigured. A faithful port can offer LAN/direct-IP 2-player races with its own protocol; GameSpy/OpenSpy compatibility is low value and unverifiable. Keep the menu flow (Host/Join, "Notify GameSpy" toggle → can map to "public listing" off).
6. **Version to match** is v1.0 (2003-07-30 build); no patches exist to account for.
7. **Video**: intro/cut videos need an MPEG-4 (DivX-era) AVI decoder → libavcodec (available).
8. Voice/music: Dave McClelland WAV tips in `resource.rod sounds/` and OGG music in `ogg/` must be used as-is from the user's install, never redistributed.

## Open questions (UNKNOWN)
- The QR base port (Ghidra's recovery of `qr_init` (0x46e3a0)'s arguments is garbled).
- Whether any patch, demo build or re-release changed gameplay data.
- Makes/models of the add-on cars; whether `HOTRODAD.EXE` is still obtainable.
- Content of `ArcadeInstallHOTROD13c.EXE` beyond the stub (compressed Wise payload; not extracted).
- Canopy Games' location/staff (MobyGames credits blocked to the fetcher).
