# Vehicle roster

## Facts that shape the roster

- The game has **no licensed or named models**. Every car ini (`cfg/cars/*.ini`, data.md
  §2.2) says `CAR_YEAR 00` and `CAR_MODEL Hatchback`. The player names each car on purchase
  (`shopper_cars_namecar_popup.JPG` → `Car_SetName` (0x408250), default "Default Car Name" s_DefaultCarName 0x488324).
- The Car Guide PDF (`modding/Car_Guide.pdf`) only lists "Car_A … Car_T" with pictures.
- Cars have **no class or list price of their own**:
  - Lot price = `rand()%2001` + Σ ACV of the stock parts (economy.md).
  - Performance comes entirely from installed parts.
  - Racer "class" belongs to the racer (Racers.ini), not the body.
- Body letters A..T are cosmetic (model, decal set).

## Bodies (gGenCarInfo index order = NTFS name order of `cfg\cars\*.ini`)

| idx | ini | CMX (identity) | Shopper pic | Decals in `paintshop/<CMX>/` (.tga) | Used by racers # (CAR field) |
|---|---|---|---|---|---|
| 0 | Car01 | CarA_01 | car_A | 9 | 1, 26 |
| 1 | Car02 | CarB_01 | car_B | 9 | 7, 42, 50 |
| 2 | Car03 | CarC_01 | car_C | 9 | 11, 18 |
| 3 | Car04 | CarD_01 | car_D | 9 | 15, 19, 39, 49 |
| 4 | Car05 | CarE_01 | car_E | 9 | 20, 21 |
| 5 | Car06 | CarF_01 | car_F | 6 | 22, 45 |
| 6 | Car07 | CarG_01 | car_G | 6 | 13, 23, 33 |
| 7 | Car08 | CarH_01 | car_H | 10 | 12, 24 |
| 8 | Car09 | CarI_01 | car_I | 13 | 10, 25 |
| 9 | Car10 | CarJ_01 | car_J | 6 | 17 |
| 10 | Car11 | CarK_01 | car_K | 8 | 9, 27, 34, 44, 48 |
| 11 | Car12 | CarL_01 | car_L | 12 | 28, 40 |
| 12 | Car13 | CarM_01 | car_M | 6 | 5, 29 |
| 13 | Car14 | CarN_01 | car_N | 9 | 30, 31, 41 |
| 14 | Car15 | CarO_01 | car_O | 9 | 6, 32 |
| 15 | Car16 | CarP_01 | car_P | 10 | 14, 35, 43 |
| 16 | Car17 | CarQ_01 | car_Q | 9 | 4, 36, 46 |
| 17 | Car18 | CarR_01 | car_R | 6 | 2, 37, 47 |
| 18 | Car19 | CarS_01 | car_S | 6 | 3, 16, 38 |
| 19 | Car20 | CarT_01 | car_T | 6 | 8 |
| 20 | CarB | BRAIN | car_A (reused) | 6 | — |
| 21 | CarI | ALIEN | car_A | 8 | — |
| 22 | CarR | REPTO | car_A | 12 | — |
| 23 | CarS | SHEBEAST | car_A | 9 | — |

Notes:

- The decal count is the number of `.tga` files in the dir. `_GUI.jpg` thumbnails are not
  counted (the scan keeps `.tga` only, data.md §1.2). A racer `DECAL n` is an index into this
  list in FindNextFile order. Filenames mix case, so sort case-insensitively.
- Pictures: `menu\shopper_cars\shopper_cars_car_<L>.jpg` (143×77). The lot blurb is a
  **random** `shopper_cars_desc_01..17.jpg` (`rand()%17`, economy.md), unrelated to the body.
  The texts are baked into the JPGs; see strings.md.
- Paint templates: `modding/Car_Texture_Templates/Car_A..T.psd`.

## Special ("bonus") bodies

BRAIN, ALIEN, REPTO and SHEBEAST are never offered normally:

- **Quick Race**: excluded by name (`Race_BuildRandomCar` (0x418a40)).
- **Lot**: excluded only while the player owns no car (economy.md); as-implemented they can
  appear once the player has a car.
- **Cheat profile names** (`ProfileMenu_CommitName` (0x44c400)):

| Profile name | Car ini | Car name |
|---|---|---|
| "SheBeast" | CarS.ini | "She-mobile" |
| "Reptomicus" | CarR.ini | "Reptomicar" |
| "Invader" | CarI.ini | "Invadester" |
| "Brain" | CarB.ini | "Super Brain" |

Profile "MOISDNE" gets every car except CarS/CarR, named "Cheat Car %c" (or "%c%c").
Details: save.md / economy.md.

## Cougar / Nomad bonus content

**Not present in this release.**

- No file, string or directory containing "cougar" or "nomad" (case-insensitive) exists in:
  - `_orig/game` (all binaries, cfg, paintshop, Images)
  - `_orig/install`
  - `_orig/iso` (incl. `extras/`)
  - `resource.rod`
- The exe enumerates cars purely from `cfg\cars\*.ini`, so such a car could be added as
  data. A reimplementation should keep that enumeration open-ended rather than hard-code
  24 bodies.

Whether a patch or separate download once shipped them is UNKNOWN; not verifiable from the
user's assets.

## Test coverage

`tests/selftest/roster_all_{gl,vk}.json` (op `roster_sweep`, `src/career_ui/garage_register.cpp`) walk every
`gGenCarInfo` body in discovery order, so the four specials and any added `cfg/cars/*.ini` are included. Each body
becomes a MOISDNE-style stock car (`constructCar` + `buildRandomParts(1)`, same rng seed for every body):

- Garage screen render, stock and with the most expensive part in every slot plus a deluxe paint job with the first
  decal. The race assembly (shadow, brake lights, disk brakes, flames) is checked for missing models/textures, every
  paint-shop decal must decode, every mesh needs triangles and the body bounds must be 1..5 units. Any log
  warning/error fails the car.
- A live Test Track race with the timed60 driver (`race_drive` policy `timed`: 1st at green, upshifts at
  3.0/8.6/13.1/18.6 s): it must finish with finite physics state every frame, match the headless golden and land in
  23.1–23.5 s. All 24 bodies run 23.350 s, matching the original's body_runs (23.22–23.35 s, reference_runs.json).
- A drag strip race (TRACK_DRAG_01) through the real event flow: race-day registration in the 20–22 s class, the
  dragstrip ladder's RACE button (qualify run beside an AI car on the christmas tree), same driver and checks, back on
  the ladder. No stock-car drag strip reference exists; the expected ET is the Test Track one minus the 0.393-unit
  shorter run (levels.md §6, ~0.034 s at ~11.4 units/s): every body runs 23.317 s (window 23.1–23.5 s). The car gets
  new parts first: with buildRandomParts' random durability the drag race's career wear (cpCarStats::heartBeat (0x408850)) blows a worn
  part mid-run once the car has a time.
- Screenshots: `roster/<backend>/<CMX>_{stock,top,race,drag}.png`. GL and Vulkan agree (PSNR > 53 dB).
