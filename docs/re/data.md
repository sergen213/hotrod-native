# Data files: every cfg key, who reads it, what it means

Scope:

- `_orig/rod/cfg/**` (inside `resource.rod`)
- `_orig/game/configs/**`
- the on-disk directories the exe scans

Addresses are HotRod.exe VAs unless noted. A machine-readable inventory of every file and
key with its status is in `tests/data/re/data_keys.json`.

## 1. How files are found

### 1.1 VFS order (dx.dll `srBinIFStream::open` 0x10005f90)

1. The path is uppercased and `\` becomes `/`.
2. Look it up in the in-memory cache.
3. If the zip is open (`openZipFile` 0x10005b50, zzip on `resource.rod`, the name from
   gameoptions DATAFILE): try the exact path inside the zip, then `addPath dir + "/" + name`
   for each addPath dir, in order.
4. Disk `mopen` relative to the cwd.

The zip therefore always wins over loose files. Lookups are case-insensitive: the zip holds
mixed-case names (`menu/SHOPPER_CARS/shopper_cars_car_A.jpg`) and the code asks for
lower/mixed case.

addPath order, set in main `Game_Main` (0x46de10): `cfg, sounds, ogg, images, pkg, cmx, levels`.
So `cfg/X.ini` and plain `X.ini` (e.g. `Specularity.ini` at s_SpecularityIni 0x489bc8, `Slots_Engine.ini`)
resolve to the same zip entry `cfg/X.ini`.

### 1.2 Real Windows APIs that bypass the VFS (disk only)

| Code | What | Notes |
|---|---|---|
| `Data_LoadCarInis` (0x405990) | `FindFirstFileA("cfg\\cars\\*.ini")` + load `"cfg\\cars\\" + name` | Car list. The zip's `cfg/cars/` holds only a CVS dir, so the installed `<game>\cfg\cars\CarNN.ini` are what count. |
| `Paint_ScanDecalDirRecursive` (0x408350) ← `Paint_ScanPaintshopDecals` (0x409050) | Recursive `FindFirstFileA("Paintshop\\*.*")` | Builds the per-car decal map (global hashmap g_PaintshopDecalMap 0x490670): key = subdir name `_strupr`'ed (= car CMX), values = the `.tga` files found (ext string s_TgaExt 0x488424). Order = FindNextFile order (NTFS: name order). |
| gameoptions | `cfg/gameoptions.ini` is tokenized before the zip opens | The disk copy is the one used. |
| Profiles, settings, hiscores | Written and read in cwd | See save.md. |
| Covers | Screenshot to `%s\COVER%i.JPG` | game.md |

### 1.3 Installed layout (InstallShield `_orig/iso/data1.hdr`) vs `_orig/game`

The unshield dump in `_orig/game` names directories after InstallShield **components**. The
real installed paths differ:

| `_orig/game` dir (component) | Real install path | Matters because |
|---|---|---|
| `configs/` | `<TARGETDIR>\cfg\` | gameoptions.ini and `cars\*.ini` are read from disk `cfg\` |
| `Candycoats/` | `<TARGETDIR>\Images\` | Candy-coat env maps (`images\CandyCoat_*`, s_CandyCoatImagePrefix 0x48a19c), found through addPath `images` on disk |
| `Paint_Shop/` ("Paint Shop") | `<TARGETDIR>\paintshop\` | Decal scan uses the literal `Paintshop` (s_PaintshopDir 0x488538) |
| `covers/` | `<TARGETDIR>\` (so `menu\magazine\magazine_NN.tga`) | Magazine frames for covers are not in the zip |
| `ogg/`, `modding/`, `videos/`, `web/`, `Manual/` | same name | |

`_orig/game` has since been re-linked to the real layout (`cfg/`, `Images/`, `paintshop/`,
`menu/magazine/`), so the paths in this doc that say `configs/` now live under `_orig/game/cfg/`.

### 1.4 Tokenizer (dx.dll `cpTokenizer`)

| Entry | Address |
|---|---|
| `load` | 0x10002020 |
| `tokenize` | 0x10002530 |
| `token` | 0x10002210 |
| `intTokenVal` | 0x100022a0 (`sscanf %d`) |
| `floatTokenVal` | 0x10002420 |
| `hexTokenVal` | via 0x476b2c |

Rules:

- Lines split on CR/LF. Tokens are split with `strtok` on the delimiter set.
- HotRod uses `"\t"` (s_Tab (0x488304)) everywhere except gameoptions/Tires-name lookups, which
  use `" \t"` (s_IniDelimSpaceTab (0x48f448)) with the lowercase flag.
- Consecutive delimiters collapse. Tokenizing a line stops at a token that starts with `//`.
- Lines with zero tokens are dropped. So **code addresses lines by position, never by key
  name**: the key column (`PART_COST`, `NAME` …) is documentation only.
- A line holding only a key (`PART_DESC2`, `PART_MISC`) still counts as a line; its value
  token is absent (code checks `tokenCount < 2` → "").
- Values with spaces (`Small Block V-8 289`) survive only because the delimiter is tab-only.
  Trailing spaces are kept.

## 2. Files actually read

### 2.1 `cfg/gameoptions.ini`

The disk file wins (`_orig/game/configs/gameoptions.ini`, identical to the zip copy). It is
read by the main/startup code, delimiter `" \t"`, lower-cased. Lines by position:

| Line | Key | Use |
|---|---|---|
| 0 | FULL_SCREEN | 1 = fullscreen |
| 1 | DATAFILE | Archive file name (`resource.rod`) |
| 2 | RES_WIDTH | **Not read.** Resolution comes from SETTINGS.CFG option 5 (save.md): 0=800x600x16, 1=1024x768x16, 2=800x600x32, 3=1024x768x32 |
| 3 | RES_HEIGHT | Not read |
| 4 | RES_DEPTH | Not read |
| 5 | TRACK_NAMES | Not read (multiplayer/GameSpy track names are hard-coded strings "Track 01"… 0x489380) |
| 6 | CONTROLLER | If `0 <= v < 5` → `g_OptControllerType` (0x4a01e8) (input device index); -1 = default |
| 7 | FORCE_MENUEXIT | → `g_RaceGame (0x4bd0ac)[9]` (debug: force menu exit; UNKNOWN effect) |

### 2.2 `cfg/cars/CarNN.ini`

Read by `Data_LoadCarInis` (0x405990) into `gGenCarInfo` (vector at 0x490648, 0x50-byte records of
5 std::string). Files: Car01..Car20 (CMX CarA_01..CarT_01), CarB (BRAIN), CarI (ALIEN),
CarR (REPTO), CarS (SHEBEAST).

| Line | Key | Record | Use |
|---|---|---|---|
| 0 | CAR_YEAR | +0x00 | All files say `00`. Display only (UNKNOWN where shown) |
| 1 | CAR_MODEL | +0x10 | All files say `Hatchback`. Display only |
| 2 | CAR_CMX | +0x20 | `sprintf("%s")+_strupr`. Model file and **identity**: the special-car exclusion compares this to SHEBEAST/REPTO/BRAIN/ALIEN. Also the decal-map key |
| — | (filename) | +0x30 | Stored ini name. The car record stores it at `car+0x0c` and it is saved |
| 3 | CAR_PIC | +0x40 | Shopper picture (`menu\shopper_cars\shopper_cars_car_X.jpg`; specials reuse car_A) |

**Index order = FindFirstFile order.** On NTFS that is case-insensitive name order: Car01,
Car02, …, Car20, CarB, CarI, CarR, CarS (indices 0..23). `gencar` indices are saved and used
by racers (CAR field), so a port must sort names the same way (ASCII case-insensitive) and
not trust readdir order.

`cfg/cars/CarX.ini` vs `configs/cars/CarNN.ini`: there is no `CarX.ini` in the zip
(`rod/cfg/cars` only contains `CVS/`), and the exe never reads cars from the zip. **The disk
`cfg\cars\` (installed from `configs\cars\`) wins by being the only source.**

### 2.3 `cfg/racers/Racers.ini` and `cfg/racers/RacerNN.ini`

`Racers_LoadDatabase` (0x465940) → racer DB g_RacerDb 0x4a1768. The record vector is at `g_RacerRecords` (0x4a1770), 0x80 bytes per
racer.

Index file `Racers.ini`, one line per racer, in order:

| Token | Meaning |
|---|---|
| 0 | `CLASS_E`/`D`/`C`/`B`/`A` → class index 0..4 |
| 1 | Racer ini name |

There are 50 lines, 10 per class in E, D, C, B, A order. So racer `i` is at location `i/10`.

RacerNN.ini by position (values = token 1):

| Line | Key | Record | Meaning |
|---|---|---|---|
| 0 | CLASS | — | Ignored (the class comes from Racers.ini) |
| 1 | NAME | string | Shown name |
| 2 | TIME | +0x10 f32 | Opponent ET target. All 7 perf modifiers = `getModValue (0x419170)(TIME)` (game.md). Also used by race.md AI |
| 3 | BET | +0x18 | Stake while the player's win count vs this racer ≤ 9 |
| 4 | LOWBET | +0x1c | Stake after 10+ wins |
| 5 | RESPECT | int (+0x20 [INFERENCE]) | Loaded. **No reader found** in the street-race, racers-menu or payout code. UNKNOWN use, possibly vestigial |
| 6 | CAR | +0x34 | Index into gGenCarInfo (§2.2 order) |
| 7 | TIRES | +0x38 | Index into Tires.ini (§2.6) |
| 8 | R | +0x3c f32 | Paint colour 0..1 |
| 9 | G | +0x40 f32 | |
| 10 | B | +0x44 f32 | |
| 11 | GLOSS | +0x48 u16 | 0..3 (same scale as the player paint) |
| 12 | DECAL | +0x4c flag (+idx) | `NONE` or empty → flag 0. Otherwise flag 1 and int index into that car's decal list (§1.2 Paintshop scan), stored as "TBD" + index |
| 13 | PHOTO | string | `menu\racers\Racers_pic_?_NN.jpg` |
| 14–20 | SPD HP GL GH WTRAC STRAC CLUTCH | — | **Ignored** (the PERFORMANCE DATA block; all 0.0 in data) |

The full table is in `tests/data/re/racers.json`.

### 2.4 `cfg/Slots_Engine.ini`, `Slots_Body.ini`, `Slots_Chassis.ini`

`Parts_LoadSlots` (0x45a3a0) → slot table at g_SlotTable 0x4a0bf8 (vector at `+8`/`+0xc`, 0x50 per slot). The files
are read Engine, Body, Chassis and appended in file order (37 slots). That order is the
iteration order for car building, wear and random picks (economy.md).

A line needs ≥ 4 tokens:

| Token | Key (comment header) | Record | Meaning |
|---|---|---|---|
| 0 | ID | +0x00 str | `ENGINE_00`…, `BODY_00`…, `CHASSIS_00`… Hard-coded IDs used by code: BODY_00 (paint), BODY_04 (decal), ENGINE_00/01/02 and CHASSIS_03 (wear), CHASSIS_04 (rims→tires), ENGINE_17 (N2O check in `Car_BuildRaceCarRecord` (0x408b20)), ENGINE_03, BODY_05/06 (junk-part exclusion) |
| 1 | Name | +0x10 str | Garage label |
| 2 | Needed | +0x24 int | 1 = the car is not raceable without a part with cur > 0 (`cpCarStats::isRaceable` (0x406130)); random cars always fill it |
| 3 | Ini | +0x28 str | Part list file (`Engine\E_Blocks.ini`…), relative to cfg |
| 4 | (int) | +0x38 u16 | **UNKNOWN**: garage UI value (likely sprite/hotspot id; see ui.md) |
| 5 | (int) | +0x3a u16 | **UNKNOWN**: garage UI value |
| 6 | (hex) | +0x3c u32 | **UNKNOWN**: hex colour-like value (top byte varies 0x4c..0xa8). Likely the HIT-map colour of the slot's hotspot (ui.md) |
| — | category | +0x20 u16 | Set from the file: Engine 0, Body 1, Chassis 2 |

### 2.5 `cfg/Slot_Desc.ini`

Read by `Parts_LoadSlots` (0x45a3a0) after the slots. Every line whose token 0 equals a slot ID appends
token 1 to that slot's description lines (vector<string> at slot +0x40). Order is kept; the
garage shows them as a multi-line blurb.

### 2.6 `cfg/Tires.ini`

8 lines, token 0 only: Stock_B, Hub_01, Hub_02, WW, Race_01, Race_02, Race_03, Race_04.

| Reader | Use |
|---|---|
| `Car_BuildRaceCarRecord` (0x408b20) (car → race setup) | Finds the line whose token 0 equals the CHASSIS_04 (Rims) part's PART_CMX (part +0xd0). The index is the wheel/tire model ("Could not find the Tire in Tires.ini" asserts). No rims → 0 |
| `Car_GetWheelModelName (0x46b4c0)(i)` | Returns the line-`i` name, lower-cased (delimiter `" \t"`), for loading the wheel model |

Racer TIRES and quick-race `rand()%8` are indices into this list.

### 2.7 Part lists (`cfg/engine/E_*.ini`, `cfg/body/B_*.ini`, `cfg/chassis/C_*.ini`)

Loaded by `cpParts::load` (0x45c0f0) (parts DB g_PartsDb 0x4a0c18) for each slot's Ini. A line needs ≥ 3 tokens:

| Token | Meaning |
|---|---|
| 0 | Part ID (unique key, case-sensitive; mixed case like `E_Block_03` exists) |
| 1 | List name (unused by the logic; UNKNOWN display) |
| 2 | Part ini file, in the same directory |

DB order = slot order × list order. "Level N" random picks take the first N parts of a slot
(economy.md).

### 2.8 Part inis (`P_*.ini`)

Must have > 15 lines ("Not enough lines in "). By position:

| Line | Key | Part rec | Meaning |
|---|---|---|---|
| 0 | PART_NAME | +0x18 str [INFERENCE] | Shown name |
| 1 | PART_TYPE | str | Engine/Body/Chassis (informational) |
| 2 | PART_SUBTYPE | str | Informational |
| 3 | PART_DURA | +0x40 max (+0x3c cur = max in the DB) | Durability points; wear subtracts 1–2 (+tweak) per hit |
| 4 | PART_COST | +0x44 | New price; base for used/sell prices |
| 5 | PART_ACV | +0x48 | Added car value |
| 6 | PART_PERF | +0x50 f64 | Generic performance rating. Not read by the race code reviewed (race.md uses lines 16–22) |
| 7 | PART_RSPCT | +0x58 f64 | Respect while installed (`cpCarStats::getPartRespect` (0x4062d0) sums, then int) |
| 8 | PART_INSTALL | +0x60 f64 | Install hours (truncated when charged) |
| 9 | PART_GRAPHIC | +0x90 str | Parts-store picture |
| 10–12 | PART_DESC1..3 | +0xa0/+0xb0/+0xc0 | Description lines ("" if no value) |
| 13 | PART_CMX | +0xd0 | Attached model, or rim/tire name for Tires.ini. One file has a second token (`Race_04 Car_WheelCustomB.cmx`) that is ignored |
| 14 | PART_NODE | +0xe0 | Car node to attach the CMX to (`NONE`) |
| 15 | PART_MISC | — | Read for the line count only; always empty. UNKNOWN storage |
| 16 | PART_SPD | float | Max speed contribution (race.md) |
| 17 | PART_HP | +0x78 | Horse power |
| 18 | PART_GL | float | Low gearing |
| 19 | PART_GH | float | High gearing |
| 20 | PART_WTRAC | +0x84 | Wheel traction (`cpCarStats::getWheelTraction` (0x406700)) |
| 21 | PART_STRAC | +0x88 | Suspension traction (`cpCarStats::getSuspensionTraction` (0x406810)) |
| 22 | PART_CLUTCH | float | Clutch speed |

Each perf value asserts `!_isnan(part.s_xxx)`. The exact float offsets of SPD/GL/GH/CLUTCH
are in race.md. Data counts: 37 slots, 107 parts (`tests/data/re/economy.json` worked
examples; `tests/data/re/data_keys.json`).

### 2.9 `cfg/carstats.ini`

`cpVehicleStats::load` (0x46c460) → gVehicleStats (0x4bcf98). Five data rows, by position (the key tokens
CLASS_A/B/C/D/S are ignored). Row r gets the hard-coded class ET {17,15,13,10,7}.

| Token | Meaning |
|---|---|
| 1, 3, 5, 7, 9, 11 | Gear0..Gear5 acceleration (used) |
| 2, 4, 6, 8, 10 | spd1..spd5. Loaded, then **overwritten** with constants {10000,3,7,10,14,20} at grab time; no effect |

Interpolation by ET and the rest: race.md.

### 2.10 `cfg/Specularity.ini` and `cfg/ambients.ini`

Rendering, per level. A line is selected by matching token 0 to the current level file name
(`Level_GetSpecularityRow` (0x424cf0) for Specularity; same pattern in `Level_LoadShowroom` (0x41f540) for ambients). Missing →
assert "Track entry does not exist in …".

| File | Tokens | Meaning |
|---|---|---|
| Specularity | 1–3 | Specular R, G, B (×1/255, 0x479760) |
| Specularity | 4 | Specular power |
| Specularity | 5 | Environment/candy-coat map (`IMAGES\\Candycoat_*.tga`; on disk under `Images\`) |
| ambients | 1–3 | Ambient R, G, B ×1/255 |

Readers: `Race_LoadRace` (0x46d380) (Specularity, sets "Specularity value", "Environment map") and
`Level_LoadShowroom` (0x41f540)/`Level_LoadRace` (0x41fdf0) (ambients, ShowRoom and race scenes). Entries: ShowRoom.LVL,
TRACK_01..04.LVL, TRACK_DRAG_01.LVL, TRACK_TEST_00.LVL, AUTOSALES.LVL (+ more lines; see the
file).

## 3. Files present but never read

Verified: their names appear in no string table of any shipped binary (HotRod.exe, Cine*.dll,
cpD3D8, cpmemory, dx, CAL3D), and no FindFirstFile pattern covers them.

| File | Content | Note |
|---|---|---|
| `cfg/Cars.ini` | CLASS_A..D: price, ET, respect | Design-time table (15000/17.0/0 …). Not loaded |
| `cfg/carlist.ini` | CAR_01..20 → CarX_01.CMX | Superseded by `cfg/cars/*.ini` |
| `cfg/Paint.ini` | CMX names (Car_Supra…) | Prototype leftover |
| `cfg/Racers.ini` (root) | Older racer table (CLASS_D Goober 21.0 …) | Superseded by `cfg/racers/` |
| `cfg/Cameras.ini` | TRACK_nn start/end/cop cams | Cameras come from level entities (LevelRE) |
| `cfg/Tracks.ini` | TRACK_nn → level files | Level names are hard-coded in the exe |
| `cfg/general.ini` | SATCHEL_CHARGE 15, JEEP_CLIP | Engine-demo leftover |
| `cfg/track1_probability.cfg` | Empty | |
| `cfg/gameoptions.ini` (zip copy) | Same as disk | Never reached: read before the zip opens |
| `cfg/**/CVS/*` | CVS metadata | |
| `cfg/body/B_Scoops.ini`, `B_Chrome.ini`, `P_Scoops{A,B,C}.ini`, `P_ChromeA.ini` | Hood scoop / chrome parts | Unreachable: slots BODY_05/BODY_06 are commented out in `Slots_Body.ini` (tests/data/re/data_keys.json lists them as "read") |
| `cfg/body/P_Decal{B,C}.ini`, `cfg/chassis/P_RimsI.ini` | Extra decal sets / rims | Unreachable: their lines in `B_Decal.ini` / `C_Rims.ini` are commented out |

## 4. Open questions

- Slot columns 4–6 (§2.4): meaning in the garage UI.
- RacerNN RESPECT reader.
- PART_MISC storage; PART_NAME vs list name, i.e. which one the parts store shows.
- CAR_YEAR/CAR_MODEL display sites (all placeholders, so harmless).
- FORCE_MENUEXIT effect.
