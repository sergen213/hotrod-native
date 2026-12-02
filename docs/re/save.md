# Save files: PlayerProfileNN.cfg, ProfileMaster.cfg, HiScores.cfg, SETTINGS.CFG

Source: `HotRod.exe` (Ghidra project `ghidra/HotRod`, dumps in `analysis/decomp/HotRod`); class source
`cpPlayerProfile.cpp`. All addresses are VAs in HotRod.exe. Machine-checkable layout:
`tests/data/re/save_layout.json` (same field names/offsets as the tables below).

All four files are **raw binary memory dumps** written with `WriteFile`: little-endian, x86 MSVC6 natural
alignment, no magic, no version, no checksum, no compression. Nothing is std::string-serialised: every string is a
fixed-size `char` array copied from the object (or, for part IDs, `strcpy`'d into a stack buffer).

## Location and lifetime

- All four names are passed to `CreateFileA` without a directory → **process current directory** (the install dir
  when started from its shortcut). HotRod.exe imports no `SetCurrentDirectory`, `GetModuleFileName`, registry,
  `SHGetFolderPath`, `DeleteFile` or `remove` (checked `imports.tsv`); only `_mkdir` (covers dir) and `FindFirstFileA`.
- Open flags: read = `GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, FILE_ATTRIBUTE_READONLY`; write =
  `GENERIC_WRITE, FILE_SHARE_READ, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL`. No error checks on Read/WriteFile.
- Startup `Game_Main` (0x46de10): `SETTINGS.CFG` (cpGameOptions::load (0x416570)) → `HiScores.cfg` (HiScores_Load (0x426280)) → `ProfileMaster.cfg`
  (Profile_LoadMaster (0x45fd80)) → `PlayerProfile<current>.cfg` (Profile_Load (0x45e970)).
- Exit (`Game_Shutdown` (0x46db80) and `Race_LoadRace` (0x46d380)): ProfileMaster.cfg (Profile_SaveMaster (0x45fe20)),
  SETTINGS.CFG (cpGameOptions::save (0x416520)), HiScores.cfg (HiScores_Save (0x426520)). **The profile itself is not saved at exit**; it is saved
  only by explicit calls to Profile_Save (0x45f630) (Save Profile buttons in the profile screen 0x44bcd6.., stats screen, etc.).
- Every reader, when its file is missing, first calls the writer and reopens. Quirk: `Profile_LoadMaster` (0x45fd80)
  (ProfileMaster missing) calls the *profile* writer Profile_Save (0x45f630), not Profile_SaveMaster (0x45fe20), so a fresh install gets an
  (empty) `PlayerProfile00.cfg` and ProfileMaster.cfg stays missing until exit; the read then fails silently and the
  zero-initialised count/index are kept.

## Profile slots

| Rule | Where |
|---|---|
| Name `PlayerProfile%02u.cfg` (read/write), `%02d` (list) | s_PlayerProfileCfgFmt 0x48f6a4 / s_FmtProfileListIndex 0x48f6e4 |
| Index > 99 → prints `Too many profiles!` and does nothing | Profile_Load (0x45e970), Profile_Save (0x45f630), Profile_DiffersFromFile (0x45fc70) |
| New profile refused when count ≥ 8 | Profile_Create (0x45e530) |
| Profile list shows at most 8 (count clamped to 8) | Profile_BuildList (0x45fe80) |
| Load does nothing when count ≤ 0 | Profile_Load (0x45e970) (`this+0xb18`) |

**Create** (`Profile_Create (0x45e530)(name)`, called by ProfileMenu_CommitName (0x44c400)): fills the header defaults listed below, clears the car /
shelf / event lists, runs the weekly refresh (`Career_WeeklyRefresh` (0x462930): 6 lot cars + 15 shopper parts) and the event generator
(`Career_GenerateEvent` (0x4623a0)), sets `currentProfile = count`, `count++`, `penaltyTier = 1`, builds `coversDir` and `_mkdir`s it.
ProfileMenu_CommitName (0x44c400) then sets `money = 5000`, `earnedRespect = 0`, and handles cheat names (`MOISDNE`: $200000, respect 80,
every car; `SheBeast`, `Reptomicus`: bonus cars — see game.md/economy.md).

**Covers dir**: `"covers\\" + _strupr(name)`; while `FindFirstFileA` finds it, retry with `"covers\\" + NAME + "_%i"`
(i = 0,1,…). Magazine covers are written as `"%s\\COVER%i.JPG"` (s_FmtCoverJpg 0x489768) inside it (Magazine_LoadCoverBackdrop (0x438560)).

**Delete** (`ProfileMenu_RemoveProfile` (0x44cf30)): no file is deleted. For every slot k after the removed one: load k, set index k-1,
save (shifts files down by one). Then `count--`, `currentProfile = count` (i.e. the old last index − 1),
ProfileMaster.cfg written. The old last file stays on disk, orphaned; the covers dir stays too.

**Dirty check** (`Profile_DiffersFromFile` (0x45fc70), "save before leaving?"): returns 0 (clean) only if the file exists and its
money, earnedRespect, bestET, raceWins, raceLosses equal memory.

**List** (`Profile_BuildList` (0x45fe80)): for the current slot uses memory, for the others reads only the 0x21c header:
name, earnedRespect (file 0x30), money (0x2c), calendarHours (0x110).

## PlayerProfileNN.cfg

Reader `Profile_Load (0x45e970)(this=g_Profile 0x4a0c30, index)`, writer `Profile_Save (0x45f630)(this)` (writes slot `this+0xb1c`).
Sequence (no padding between items):

| # | Item | Size | Object storage |
|---|---|---|---|
| 1 | ProfileHeader | 0x21c | `gPlayerProfile+0x8 .. +0x223` |
| 2 | u32 carCount, then carCount × CarRecord | 4 + var | vector `+0x228/+0x22c/+0x230`, 0x160-byte car objects |
| 3 | u32 shelfPartCount, then × PartRecord | 4 + n·0x5c | vector `+0x23c/+0x240/+0x244`, 0xf0-byte parts |
| 4 | u32 eventCount, then × EventRecord | 4 + n·0x1c | vector `+0x250/+0x254/+0x258` |
| 5 | 6 × CarRecord (used-car lot) | var | 6 cars at `+0x260` stride 0x160 |
| 6 | 15 × PartRecord (Auto Shopper parts) | 15·0x5c | vector `+0xaa8/+0xaac` (container `+0xaa0`) |
| 7 | u32[6] usedLotBought | 0x18 | `+0xab8`; set to 1 at 0x0044e3c4 when bought |
| 8 | u32[15] shopperPartBought | 0x3c | `+0xad0`; set to 1 at 0x0044f7d2 |
| 9 | u16[6] usedLotImage | 0xc | `+0xb0c`; `rand()%17` per lot car (Career_WeeklyRefresh (0x462930)), menu image index (0x0044d553) |

Writer pads item 6 to exactly 15 with default-constructed parts (`Part_Construct` (0x45dc20), ID `"NONE"`) if fewer exist.
Reader then clamps `penaltyTier` to ≤ `respectLevel` and sets `currentProfile = index`. Only `+0xb18/+0xb1c`
(count/current) live in ProfileMaster.cfg; nothing else of the 0xb20-byte object is persisted.

### ProfileHeader (0x21c bytes; file offset = object offset − 8)

| File off | Obj off | Type | Name | Meaning / users | New-profile value (Profile_Create (0x45e530)) |
|---|---|---|---|---|---|
| 0x000 | 0x008 | char[40] | playerName | `strncpy(…,0x28)`; zero padded | name |
| 0x028 | 0x030 | i32 | respectLevel | 0..4 from total respect: <20, <35, <55, <70, else (Profile_UpdateRespectLevel (0x4605c0)) | 1 |
| 0x02c | 0x034 | i32 | money | $ (Profile_AddMoney (0x463e70) adds; race code edits `g_ProfileMoney` (0x4a0c64) directly) | 10000, overwritten to **5000** by ProfileMenu_CommitName (0x44c400) |
| 0x030 | 0x038 | i32 | earnedRespect | race respect (Profile_AddRespect (0x463e90) adds); total = this + current car's part respect (Profile_GetTotalRespect (0x463b60) → cpCarStats::getPartRespect (0x4062d0)) | 0 |
| 0x034 | 0x03c | f32 | bestET | best ET seconds, kept minimal (Profile_RecordBestET (0x460130); asserts t > 6.0) | 100.0 (0x42c80000) |
| 0x038 | 0x040 | i32[50] | racerWins | wins vs street racer i (`*(u16*)(race+0x398)`), read Profile_GetRacerWins (0x460110); ≥10 → racer uses second bet column | 0 |
| 0x100 | 0x108 | i32 | raceWins | street race wins (Career_ApplyStreetRaceResult 0x00453130) | 0 |
| 0x104 | 0x10c | i32 | raceLosses | street race losses (Career_ApplyStreetRaceResult 0x00453130) | 0 |
| 0x108 | 0x110 | i32 | penaltyTier | selects money penalty in race result case 3: 1→−90, 2→−150, 3→−300, 4→−900, else −40 (Career_ApplyStreetRaceResult 0x00453130). No writer other than create/load-clamp found | 1 |
| 0x10c | 0x114 | i32 | currentCar | index into owned cars, −1 none (Career_GetCurrentCar (0x463ad0) = curCar(); add-car Career_AddCar (0x460620) sets count−1) | −1 |
| 0x110 | 0x118 | u32 | calendarHours | game hours; week = h/36, hour-of-week h%36 → day/hour by Calendar_SplitHours (0x462000) (8 h day 0, 4 h days 1–5, 8 h day 6). Advanced by Career_AdvanceClock (0x4628c0) (runs weekly refresh + event generation on week change) | 0 |
| 0x114 | 0x11c | i32[3] | eventPlaceCounts | sanctioned events finished 1st/2nd/3rd (`inc [place*4+g_ProfileClockHours 0x4a0d48]` at 0x0043a912) | 0 |
| 0x120 | 0x128 | i32 | lifetimeEarnings | sum of positive deltas passed to Profile_AddMoney (0x463e70) | 0 |
| 0x124 | 0x12c | char[40] | coversDir | e.g. `covers\TESTER`; copied with full-length `strcpy`, bytes after NUL are stale | see above |
| 0x14c | 0x154 | i32 | magazineCovers | covers earned, capped at 10 (Race_UpdateScene 0x0041cca0) | 0 |
| 0x150 | 0x158 | u32 | respectMilestone | highest total-respect milestone announced: >20→1, >40→2, >60→3, >80→4 (Profile_AddRespect (0x463e90)); race map unlocks `milestone+1` areas (Map_Enter (0x441c10)) | 0 |
| 0x154 | 0x15c | i32[50] | voiceTipPlayed | per-screen “tip already played” flags; indices 0 main menu (MainMenu_Update (0x440560)), 9 race map, 10 profile, 11 racers, 12 garage, 13 last-minute tweaks, 15 calendar, 16 paint shop, 17 parts store, 19 shopper parts page (globals g_Profile_VoiceTipPlayed 0x4a0d8c + 4·i); others unused. Persisted with the profile, so a reloaded profile does not replay its tips (Wine audio capture, FIDELITY.md) | 0 |

Every header byte is covered; no padding.

### CarRecord (0x130 + 4 + n·0x5c bytes)

Reader Save_ReadCarBlock (0x461610), writer Save_WriteCarBlock (0x4612d0). `CarBlock` = raw bytes of the car object `+0x08..+0x137` (0x130),
then `u32 partCount`, then `partCount × PartRecord` (installed parts, car vector `+0x140/+0x144/+0x148`).
Not persisted: vtable `+0x0`, `+0x4`, sub-object `+0x138` (PartList_Construct (0x45bf90)), the 5 dwords `+0x14c..+0x15c`
(`+0x14c = 1` from ctor). On load parts are re-added with Car_AddPart (0x407190), which **replaces an existing part in the same
slot** (asserts `removePart(p->s_ID, temp)`), so two parts of one slot in a file collapse into the last one.

CarBlock (record offset = car object offset − 8). Car ctor = cpCarStats::cpCarStats (0x405f70) (+ cpCarStats::resetStats (0x406070)):

| Rec off | Obj off | Type | Name | Meaning / users |
|---|---|---|---|---|
| 0x00 | 0x08 | u32 | unknown08 | gGenCarInfo index of the car (weekly lot refresh Career_WeeklyRefresh (0x462930) writes `car+8 = rand()%nCars`); ctor 0, cheat cars keep 0 |
| 0x04 | 0x0c | char[40] | carIni | car definition key, compared with carlist entry string `+0x30` (Car_GetModelIndex (0x4080f0)), e.g. `CarS.ini` |
| 0x2c | 0x34 | char[20] | carName | player's car name, `strncpy(…,0x14)` (Car_SetName (0x408250)); ctor `Default Car Name` |
| 0x40 | 0x48 | u32 | unknown48 | hours worked on the car: `+= trunc(PART_INSTALL)` per install (Garage_InstallOrUninstallPart (0x43e5a0)); the garage ticker (Garage_Frame 0x0043c130) counts up to it |
| 0x44 | 0x4c | u32 | unknown4c | UNKNOWN; zeroed by ctor, no use found |
| 0x48 | 0x50 | f64 | bestET | minimum kept by Car_RecordBestET (0x408020); values < 6.0 become 90.0 |
| 0x50 | 0x58 | f64 | bestMPH | maximum kept by Car_RecordBestMph (0x4080d0) |
| 0x58 | 0x60 | f32[3] | paintRGB | r, g, b 0..1 (paint shop PaintShop_Buy (0x448870); ctor `rand()%11 * 0.1`) |
| 0x64 | 0x6c | u16 | paintType | 0 none, 1 `B_Paint_00` stock gloss, 2 `B_Paint_01` custom, 3 `B_Paint_02` deluxe; Tour needs > 1 (Map_OnClick (0x4416a0)) |
| 0x66 | 0x6e | 2 bytes | pad6e | never written by code found |
| 0x68 | 0x70 | u32 | keepTweaks | last-minute “keep tweaks” toggle (LastMinute_OnClick+0x133 0x0043fec3); 0 → tweak screen starts from defaults |
| 0x6c | 0x74 | 4 bytes | pad74 | never written by code found |
| 0x70 | 0x78 | f64 | tweak0 | last-minute tweak (LastMinute_Enter (0x43ffb0) load / LastMinute_StartRace (0x440280) store); screen default 0.0 |
| 0x78 | 0x80 | f64 | tweak1 | screen default 0.5 |
| 0x80 | 0x88 | f64 | tweak2 | only with `C_Shocks_02` installed; screen default 0.0 |
| 0x88 | 0x90 | u32 | decalEnabled | 0 = no decal (paint shop `+0x3d8`) |
| 0x8c | 0x94 | char[160] | decalName | `sprintf` of `NONE` or the decal class name; real buffer length UNKNOWN (bounded by next field); tail bytes stale |
| 0x12c | 0x134 | i32 | baseValue | ctor `rand()%2001`; car value = baseValue + Σ part ACV (`part+0x48`, Car_GetLotPrice (0x406c40)) |

Ctor quirk (verified at runtime): the name-clear loop zeroes object `+0x0c..+0x5b` *after* cpCarStats::resetStats (0x406070), so a fresh
car has bestET = 0.0 (not cpCarStats::resetStats (0x406070)'s 100.0) and bestMPH = 0.0; the first ET then becomes 90.0 via the < 6.0 rule.
Cheat/bonus cars set bestET = 100.0 explicitly (ProfileMenu_CommitName (0x44c400)).

### PartRecord (0x5c bytes)

Reader Save_ReadPartRecord (0x461b10), writer Save_WritePartRecord (0x461a30). Part objects are 0xf0 bytes (default ctor Part_Construct (0x45dc20),
catalogue loader cpParts::load (0x45c0f0) into g_PartsDb `0x4a0c18`).

| Off | Type | Name | Meaning |
|---|---|---|---|
| 0x00 | char[80] | partId | part object `+0x08` std::string (catalogue ID, e.g. `C_Shocks_02`). Writer `strcpy`s it into an **uninitialised stack buffer**: bytes after the NUL are garbage; no length check (ID ≥ 80 chars would overflow). Reader looks the ID up with Parts_FindById (0x45cc60) and copies every other part field from the catalogue; an unknown ID returns NULL and the original crashes |
| 0x50 | u32 | durability | current durability, part `+0x3c` (max = catalogue `+0x40` PART_DURA) |
| 0x54 | 8 bytes | unknown68 | part `+0x68..+0x6f`; 0 in catalogue parts (cpParts::load (0x45c0f0)); only ever copied — meaning UNKNOWN |

Default parts padded in by the writer have uninitialised `durability`/`unknown68` too.

### EventRecord (0x1c bytes)

Created by Career_GenerateEvent (0x4623a0): one new event per call while the last scheduled week ≤ current week + 10 (called at profile
creation and once per elapsed week by Career_AdvanceClock (0x4628c0)); looked up by week with Career_FindEventForWeek (0x4620f0).

| Off | Type | Name | Meaning |
|---|---|---|---|
| 0x00 | u32 | week | event week. With L = last scheduled week (or current week if none): if `L%48` ∈ 13..19 → Tour at `L − L%48 + 20`, else `L + 1 + rand()%3` |
| 0x04 | u16 | eventType | 0 = “Hot Rod American Drag Race Tour”, 1..13 = `rand()%13+1`, name table Career_GetEventTitle (0x463b90) (>13 → 0) |
| 0x06 | 2 bytes | pad06 | uninitialised stack at creation |
| 0x08 | u32 | unknown08 | always 100 at creation; no reader found — UNKNOWN |
| 0x0c | u32 | registered | 1 after paying the fee (0x00450a82 bracket events, 0x00451630 Tour) |
| 0x10 | u32 | unknown10 | 0 at creation; no access found — UNKNOWN |
| 0x14 | u32 | bracket | registered bracket (fee/prize table Career_GetBracketFeePrize (0x463d00)); Tour stores 4 |
| 0x18 | u16 | result | finishing place from Career_GetDragPlacement (0x4193f0) (0 = not raced); 1..3 bump `eventPlaceCounts` (0x0043a90c) |
| 0x1a | 2 bytes | pad1a | uninitialised stack at creation |

Reader copies all 0x1c bytes, so pads round-trip unchanged.

### Byte-exact round-trip rules

The original's own load→save reproduces a file exactly **except the bytes after the NUL in every `partId`**
(fresh stack garbage each write). A C++ reader/writer that must round-trip original files byte-for-byte has to keep:

1. the full 80 raw bytes of each PartRecord `partId` (not just the string);
2. CarBlock as 0x130 raw bytes (pads `0x66`, `0x6c`, decal and name tails);
3. EventRecord pads, header `coversDir` tail.
Everything else is plain values. Field order inside the file is fixed; counts are u32; no alignment between items.

## ProfileMaster.cfg (8 bytes)

| Off | Type | Meaning |
|---|---|---|
| 0 | i32 | profileCount (`gPlayerProfile+0xb18`) |
| 4 | i32 | currentProfile (`+0xb1c`); on load clamped to `[0, count−1]` (Profile_LoadMaster (0x45fd80)) |

Written by Profile_SaveMaster (0x45fe20) (exit, delete).

## HiScores.cfg (4 + n·0x60 bytes)

Object g_HiScores `0x4a0a70` (vector begin `+8`, end `+0xc`). Reader HiScores_Load (0x426280), writer HiScores_Save (0x426520), insert HiScores_Insert (0x4265d0).

| Off | Type | Meaning |
|---|---|---|
| 0 | i32 | count |
| 4 + i·0x60 | record | — |

Record: `char[80]` profile name (`strncpy(…,0x50)`, zero padded) · `f64` time (finish − start seconds) · `u32` 0 ·
4 bytes uninitialised stack. Insert (at race finish, decomp line 25551, when race type `g_RaceType (0x4a04e8) != 5`):
before the first entry with a greater time (ties go after), then truncated to 10 entries. Loaded at startup,
written only at exit.

## SETTINGS.CFG (0x180 bytes)

Raw dump of game options g_GameOptions `0x4a01d0 + 4 .. +0x183` (reader cpGameOptions::load (0x416570), writer cpGameOptions::save (0x416520); also written when the options screen toggles `g_NotifyGameSpy` (0x4a07ec), call at 0x004456d2). 48 entries of `{u32 numChoices, u32 value}`; accessor cpGameOptions::get (0x416690)(i) returns value,
cpGameOptions::cycle (0x4166a0) cycles it modulo numChoices, cpGameOptions::define (0x416700)(i, value, numChoices) sets both. numChoices is persisted
too, so a file overrides the built-in ranges. After loading, if option 5 value == 0xff (first run), values of
options 4, 5, 6 are set to 0 and cpGameOptions::applyDetailPreset (0x416610) applies preset option 4 to options 7, 9, 10.

Defaults (ctor cpGameOptions::cpGameOptions (0x416260) + key reset cpGameOptions::resetKeyBindings (0x4163b0)), as `index: value/numChoices`; unlisted = 0/0:

`1:1/3 2:0/4 3:5/10 4:0/3 5:255/6 6:0/1 7:1/2 8:0/2 9:0/2 10:1/2 11:0/2 12:0/2 13:1/2 14:6/12 15:1/2 16:6/12
17:0/2 46:0/2 47:0/2`

Indices 18–45 have numChoices 1 and hold DirectInput scan codes (key bindings, reset by cpGameOptions::resetKeyBindings (0x4163b0)):
`18:0x11(W) 19:0x1e(A) 20:0x20(D) 21:0x1f(S) 22:0x39(Space) 23:0x3c(F2) 24:0x19(P) 25:0x32(M) 26:0x3b(F1)
27:0x12(E) 28:0x10(Q) 29:0x2e(C) 30:0x22(G) 31:0x30(B) 32:0x0f(Tab) 33:0x01(Esc) 34:0x58(F12) 35:0x3d(F3)
36:0x12(E) 37:0x1b(]) 38:0x1f(S) 39:0x16(U) 40–43:0 44:0x12(E) 45:0x16(U)`.
Meaning of each option/binding: UNKNOWN here (owned by the options/input docs).

## Verification

Runtime-verified with the original code (not a menu playthrough): a copy of HotRod.exe was patched so WinMain
(WinMain 0x46f940) calls `LoadLibraryA("inject.dll")` after CRT init (statics constructed); the DLL fills `gPlayerProfile`
with known values (2 owned cars, installed/shelf parts, 2 events, 6 lot cars via the real car ctor), then calls
the game's Profile_Save (0x45f630), Profile_SaveMaster (0x45fe20), cpGameOptions::cpGameOptions (0x416260)+cpGameOptions::save (0x416520) and HiScores_Insert (0x4265d0)+HiScores_Save (0x426520). Run headless
under Wine in a private prefix (no window). Results:

- `PlayerProfile00.cfg` = 4732 bytes; a parser driven only by `save_layout.json` consumed exactly 4732 bytes and
  decoded every planted value at the documented offset (header, car block fields, part durability and
  `unknown68`, event fields incl. pads, bought flags, image indices).
- Reading it back with the game's Profile_Load (0x45e970) and rewriting as slot 01: identical except `partId` tails
  (0x35e.., 0x51c.., 30 ranges in the shopper parts) — confirms the round-trip rules above.
- A 2-parts-in-one-slot car came back with 1 part (Car_AddPart (0x407190) slot replacement).
- `ProfileMaster.cfg` = `01 00 00 00 00 00 00 00`; `HiScores.cfg` = 100 bytes (record +0x58 = 0, +0x5c = stack
  garbage); `SETTINGS.CFG` = 384 bytes matching the defaults table.
- Fresh lot cars decode bestET = 0.0, bestMPH = 0.0 (ctor quirk).

Not verified at runtime: a profile produced by actually playing (menu-driven), real heap contents of pad bytes.

## UNKNOWN (with the code that touches them)

- CarBlock `unknown4c`, decal buffer length.
- PartRecord `unknown68` (part `+0x68..+0x6f`, copied in Save_WritePartRecord (0x461a30)/Save_ReadPartRecord (0x461b10)/Career_WeeklyRefresh (0x462930)).
- EventRecord `unknown08` (=100) and `unknown10` (=0), written only by Career_GenerateEvent (0x4623a0).
- `penaltyTier` real semantics (only create/clamp/read in Career_ApplyStreetRaceResult 0x00453130).
- `voiceTipPlayed` indices other than 0, 9, 13, 17.
- SETTINGS option meanings.
