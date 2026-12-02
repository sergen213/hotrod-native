# Economy: money, prices, selling, repairs, used cars, install time

Source: `HotRod.exe` (Ghidra project `ghidra/HotRod`, dumps in `analysis/decomp/HotRod`).
All addresses are VAs in HotRod.exe. Formulas come from disassembly (Ghidra's decompiler
drops x87 math), so they are exact unless marked UNKNOWN.

Conventions:

- `trunc(x)` means MSVC `_ftol` (0x471bb6), which truncates toward zero.
- All money is a signed 32-bit int at `profile+0x34` (global `DAT_004a0c64`; the profile
  object is at 0x4a0c30). There is no money floor. Purchases check `money >= price` first.
  Other deductions (bets, event fees) can drive money negative only if the UI check is bypassed.
- `rand()` is MSVCRT `rand()`: LCG `s = s*214013 + 2531011; return (s>>16)&0x7fff`,
  seeded once with `srand(time(NULL))` in main `FUN_0046de10`. See [RNG](#rng-consumption-order).

Machine-checkable values: `tests/data/re/economy.json`.

## Starting money

| Item | Value | Where |
|---|---|---|
| New profile money | **$5,000** | `FUN_0044c400` @0x44c483 `mov [0x4a0c64],0x1388` |
| Cheat profile "MOISDNE" | $200,000, earned respect 80, one of every car except CarS/CarR named "Cheat Car %c" | `FUN_0044c400` (strncmp on the profile name) |
| Cheat names "SheBeast" / "Reptomicus" / "Invader" / "Brain" | Gives car CarS.ini "She-mobile" / CarR.ini "Reptomicar" / CarI.ini "Invadester" / CarB.ini "Super Brain" | `FUN_0044c400` |

The exact amounts and checks for the four car cheats are documented with the profile in
`docs/re/save.md` (SaveRE).

## Part prices

The part record (0xf0 bytes, ctor `FUN_0045dc20`) holds:

| Offset | Field |
|---|---|
| +0x3c | cur durability (u32) |
| +0x40 | max durability (= PART_DURA) |
| +0x44 | cost (PART_COST) |
| +0x48 | ACV (PART_ACV) |
| +0x58 | respect (double) |
| +0x60 | install hours (double) |

| Price | Formula | Function |
|---|---|---|
| **New part** (Parts store, `FUN_0044a3f0`) | `cost` (`part+0x44`) | 0x44a565/0x44a728 load `[esi+0x44]` → `FUN_00460f40(price, part)` |
| **Used part** (Parts Galore lot, `FUN_0044ed90`) | `max(5, trunc(cost * 0.55))`; durability does not matter | `FUN_0045e080`: `fild cost; fmul 0.55 (0x479ee8); if <5.0 (0x4796d0) → 5.0; ftol` |
| **Sell a shelf part** (garage "sell parts", `FUN_0043ed20`) | `cur >= max` → `cost` (full price); otherwise `max(5, trunc(cost * 0.75 * cur / max))` | `FUN_0045dfd0` (0.75 = 0x479788, 5.0 = 0x4796d0) |
| **Installed part value** (adds to car value) | `cur >= max` → `ACV`; otherwise `trunc(ACV * cur / max)`. No floor. | `FUN_0045e0c0` |

Buying, `FUN_00460f40(price, part)`:

1. If `money < price` or `price < 0`, fail and return 0.
2. `money -= price` (0x460fcc).
3. Push a copy of the part onto the garage shelf vector at `profile+0x234` (data `DAT_004a0e6c`).

The new-part path copies the part DB record. Its cur durability is whatever the DB holds,
and the loader sets the DB copy to cur = max. The used-part path copies the lot part, which
keeps its random cur durability.

Selling a shelf part (`FUN_0043ed20`): shelf index = `row + page*14` (`[edi+0x3e2]` page,
`[edi+0x3dc]` row, rows 0..13). It needs a confirm click (`+0x404` toggle). Then
`money += FUN_0045dfd0(part)` (0x43edc5) and the part is erased (`FUN_0045d780`).

> Consequence (verified): a never-used part sells back for 100% of its price.

Worked examples (from `_orig/rod/cfg`, also in the fixture):

- E_BLOCK_00 "Small Block V-8 289": cost 2500, ACV 625, dura 10000.
  - New $2500. Used $1375.
  - Sell at full dura $2500. Sell at cur 5000 → `trunc(2500*0.75*0.5)` = $937.
  - Installed value at cur 5000 → `trunc(625*0.5)` = $312.
- E_OIL_00: cost 22.
  - Used `trunc(12.1)` = $12.
  - Sell at cur 1 of 10 → `trunc(22*0.75*0.1)` = 1 → clamped to **$5**.

## Car values

The car record (0x160 bytes, `cpCarStats`, ctor `FUN_00405f70`) has a base value at
`car+0x134`. It is set only by `FUN_00406070` to `rand() % 2001` ($0..$2000).

| Value | Formula | Function |
|---|---|---|
| Car value (garage sell, "Car Value: " debug print) | `base + Σ installedPartValue(p)` (per-part truncation as above) | `FUN_00406c00` |
| Used-car lot asking price | `base + Σ p.ACV` (full ACV, durability ignored) | `FUN_00406c40` |

Selling a car, `FUN_00460c40`: `money += FUN_00406c00(curCar)` (0x460cdc). The car is erased
from the owned list (`profile+0x228`). If the current-car index (`+0x114`) is now ≥ count, it
is decremented. The garage sell button (`FUN_0043edf0`) uses a two-click confirm (`+0x408`).

`FUN_00460de0` is the same erase without any money. It is used when the car is lost in a
pink-slip race.

Buying a lot car, `FUN_004609d0(price, car)` is called from `FUN_0044d9f0` @0x44e3b9:

1. Fail if `money < price` or `price < 0`.
2. `money -= price`.
3. Push the car onto the owned list.

The caller first sets the car's name (`FUN_00408250`, from the "name your car" popup
`shopper_cars_namecar_popup.JPG`) and sets `car+0x50 = 100.0` ("no best time yet", see below).
After buying, it sets lot sold flag `profile+0xab8[i] = 1`.

## Paint shop

`FUN_00448870` buys, `FUN_00448830` gives the cost and `FUN_00448850` gives the hours.

The cost and hours are the part DB values of `B_Paint_00/01/02` and `B_Decal_00`
(`+0x44` cost, `+0x60` install hours):

| gloss (`car+0x6c`) | Part | Name | Cost | Hours |
|---|---|---|---|---|
| 1 | B_Paint_00 | Stock Gloss paint | $100 | 8 |
| 2 | B_Paint_01 | Custom paint | $1000 | 48 |
| 3 | B_Paint_02 | Deluxe Custom paint | $3000 | 96 |
| + decal | B_Decal_00 | Decal | +$300 | +24 |

Gloss 0 means the factory/lot finish (`FUN_00406070` sets 0).

Flow:

1. If `money < cost`, fail (no partial charge).
2. Otherwise `money -= cost`.
3. `FUN_004628c0(hours)` advances time.
4. Colour is set via `FUN_004484c0(hue = 360 - slider*360, sat, val)`. This is HSV→RGB into `car+0x60/64/68`.
5. `car+0x6c = gloss` and `car+0x90 = decal flag`. `car+0x94` = the decal name (or "NONE").
6. The paint part, and the decal part if any, are installed on the car. Their ACV
   (100 / 900 / 2500, decal 250) then counts toward car value.

## Street race money (racers screen)

The racer record array is `DAT_004a1770`, 0x80 bytes each:

| Offset | Field |
|---|---|
| +0x10 | float TIME |
| +0x18 | BET |
| +0x1c | LOWBET |

Racer index = `location*10 + slot`. Per-racer beaten counter: `profile+0x40+4*idx`
(`FUN_00460110`). `stake = counter > 9 ? LOWBET : BET`.

| Event | Money effect | Where |
|---|---|---|
| Race start (normal) | `money -= stake`; `DAT_004a07d8 = 0` | `FUN_004550c0` (decomp line ~54771: `DAT_004a0c64 -= iVar5`) |
| Race start (pink-slip popup confirmed, menu `+0x388 == 0` and popup answer 1) | no stake deducted; `DAT_004a07d8 = 1` | `FUN_004550c0` (first branch) |
| Either start, if the chosen racer is the part-bet racer (`menu+0x3a4 == selection`) | wagered part copied from `menu+0x3b0..` into `DAT_004a04f8`, `DAT_004a04f4 = 1`; else `DAT_004a04f4 = 0` | `FUN_004550c0` |
| Win, no part wagered (`DAT_004a04f4 == 0`) | If `DAT_004a07d8 == 0`: `money += stake` (stake refund). Then always `FUN_00463e70(stake)`: `money += stake; totalWinnings(+0x128) += stake`. Cash race net **+stake**. | `FUN_00453130` case 1 |
| Win, part wagered (`DAT_004a04f4 != 0`) | If `DAT_004a07d8 == 0`: `money += stake` (refund only). The wagered part (part record at `DAT_004a04f8`) is copied to the shelf via `FUN_004606b0`. `DAT_004a04f4` resets to 0. | `FUN_00453130` |
| Win with `DAT_004a07d8 != 0` (pink slip) | No refund (none was taken); `FUN_00463e70(stake)` still pays +stake unless a part was wagered. **No car is granted**: the add-car routine `FUN_00460620` is only called by the cheat-profile builder and the profile loader. Counters/respect as a normal win. | `FUN_00453130` |
| Loss (outcome 2 or 5) | The stake stays lost (net **−stake**). `+0x10c` losses++ | `FUN_00453130` |
| Loss, pink slip | The current car is removed (`FUN_00460de0`). Stats screen shows "lost car" | `FUN_00453130` |
| Collision / foul (outcome 3) | `money += stake + penalty`. The stake is refunded and the penalty (negative) applies. Penalty by `profile+0x110` (0..4, see open questions): 1→−90, 2→−150, 3→−300, 4→−900, else (0)→−40. Display "$%d Damage (Cur: $%d)" | `FUN_00453130` @0x45358b |

Win bookkeeping (case 1):

- `profile+0x108` (wins) += 1.
- Counter `+0x40[idx]` += 1.
- First win against that racer (counter was 0): earned respect `+2` via `FUN_00463e90(2)`.
- Later wins: `FUN_00463e90(0)`, which re-checks the tier only.

The race outcome code comes from `*(DAT_004bd0ac+0x32c)`. Its producer is the race state
machine; see `docs/re/race.md` (RaceRE).

### Part bets offered by racers

Each time the racers screen is built (`FUN_00454030`/0x454d60):

1. One of the 6 shown racers, `rand() % 6`, offers a part.
2. The part is `FUN_0045cfb0(partsDB, 2*stake)` and is shown as "%s - Part(%s)".

`FUN_0045cfb0(limit)` (limit = 0 → 0xa2c2a):

1. `p = parts[rand() % nParts]`.
2. Re-pick with `rand() % nParts` while the slot is in {BODY_00, BODY_04, BODY_05, BODY_06,
   ENGINE_00, ENGINE_03, ENGINE_17}, or while `limit > 800 && p.cost <= 199`.
3. `q = (p.cost*3) >> 2`. `m = p.max`. If `limit < q`: `m = max(2, p.max*limit / q)` (integer).
4. `p.cur = rand() % (m-1) + 1`. `p.max` is unchanged, so the part's sell value is about ≤ `limit`.

## Drag events (calendar / shopper)

The prize/fee table is `FUN_00463d00(bracket, col)`. Bracket clamps to 0..4. `col` < 0 → 0;
`col` > 3 → returns 0.

| bracket | label (`FUN_00433350` jump table 0x4341a0) | fee (col 0) | 1st | 2nd | 3rd |
|---|---|---|---|---|---|
| 0 | "20-22 sec." | 50 | 300 | 150 | 100 |
| 1 | "15-20 sec." | 100 | 600 | 300 | 200 |
| 2 | "12-15 sec." | 200 | 1500 | 750 | 500 |
| 3 | "sub 12 sec." | 300 | 2550 | 1275 | 850 |
| 4 | "sub 10 sec." (Hot Rod Tour) | 500 | 5000 | 2275 | 1250 |

- **Register for a regular event** (`FUN_00450250` check, commit at 0x450a4c):
  - Affordability check: `fee = table(bracket,0)`. If the event's week == current week and
    current day > 5 (Saturday), the check uses `2*fee`. If `money < that`, show the
    "no money" popup.
  - Commit deducts only `table(bracket,0)`, not doubled (0x450a5a..0x450a6d). This is
    as-implemented: late registration needs double the cash on hand but costs the normal fee.
  - Sets `event+0x0c = 1` (registered) and `event+0x14 = bracket`. The player picks one of
    brackets 0..3.
- **Register for the Hot Rod Tour** (`FUN_00451160`/0x4512b0, commit 0x4515ff):
  - Same fee rule with bracket 4 (500, or 1000 on race day).
  - Extra requirement: current car `gloss (car+0x6c) >= 2`, i.e. Custom or Deluxe Custom
    paint. Otherwise flag `+0x398` (the "need custom paint" popup).
  - Commit sets `event+0x14 = 4`.
- **Payout** (`FUN_004397c0` @0x43a8f0):
  - `place = FUN_004193f0(gamestats)`. If `place > 0`:
    - `event+0x18 = place`.
    - If `place <= 3`: `profile+0x118+4*place` += 1 (1st/2nd/3rd trophy counters at
      +0x11c/+0x120/+0x124).
    - `FUN_00463e70(table(bracket, place))` adds money and total winnings.
  - The shown value is `+0x38c = table(bracket,place)`.
  - Then `FUN_0043a980` advances time by **8 h**.
- Qualification (stages, DQ for running outside the bracket): see `docs/re/race.md`.

## Time costs (all via `FUN_004628c0(hours)`)

| Action | Hours | Where |
|---|---|---|
| Install a part from the shelf onto the car (garage) | `trunc(part.install)` (PART_INSTALL) | `FUN_0043e5a0` @0x43e674 |
| Paint | 8 / 48 / 96, +24 with decal | `FUN_00448870` |
| Each street race started from the map (race types other than 6/7) | **2** | `FUN_00440280` @0x44036c |
| Drag event (after results) | **8** | `FUN_0043a980` |
| Calendar "skip" | to hour 28 (Saturday) of a scheduled event's week | `FUN_00435030` (see game.md) |

Buying parts or cars costs no time.

## Wear ("repairs")

There is no paid repair service. A worn part is fixed by buying a new or used replacement
and installing it (install time applies). A broken part (`cur == 0`) in a Needed slot makes
the car non-raceable (`FUN_00406130`; garage shows `garage_broken.tga` /
`garage_no_durable.tga`).

Wear is applied during races by `cpCarStats::heartBeat` `FUN_00408850(t)`, called from
`FUN_0041d3a0` @0x41d8c6. Race types affected: not equal to `edi`, and (≤2 or >5).

The exact gating flags in `FUN_0041d3a0` are UNKNOWN; see race.md.

1. Wear runs only when `car+0x50 <= 90.0`. `car+0x50` is the car's best ET (f64):
   - Lot cars: `FUN_00406070` sets it to 100.0.
   - Bought cars: the buy path sets it to 100.0 again (0x44e38d).
   - Cars made only by the constructor: 0.0 (save.md).

   `FUN_00408020` keeps the minimum, and values < 6.0 become 90.0. So a bought car that has
   never set a time takes no wear.
2. `acc += dt`. While `acc >= 1.0`, reset `acc = 0` (once per second), then for each slot in
   slot-table order:
   - **Body slots**: no wear.
   - **ENGINE_00/01/02**: chance divisor `d = 100 - trunc(car[+0x80]*60.0)`,
     amount `a = 1 - trunc(car[+0x80]*(-5.0))`.
   - **CHASSIS_03 (tires)**: `d = 100 - trunc(car[+0x78]*30.0) + trunc(car[+0x88]*(-30.0))`,
     `a = 1`.
   - **Other engine/chassis slots**: `d = 100`, `a = 1`.
   - If `rand() % d == 1`: look up the installed part of that slot. A Needed slot with no
     part asserts "Cannot be missing a part!". Then
     `FUN_0045e170(part, (rand()&1) + a)` subtracts that much durability; reaching 0 sets
     cur = 0 and returns 1 ("Car just broke down!", 0x41d8f9).
   - Wear stops at the **first** slot that rolls a hit (the function returns after one hit).

`car+0x78/+0x80/+0x88` are the last-minute tweak sliders (Tire Pressure / Fuel Mixture /
Shocks, race.md §12), doubles reset to 0 by `FUN_00406070`. Each adds up to +10 % to a stat
(`Σ part.x * (tweak*0.1 + 1)`, clamped 0..1) and, as above, raises the per-second blow-up odds.

Handling label (garage, `FUN_00406920`): `r = 0.5*(wheelTrac + suspTrac)`.
`r > 0.9` "Excellent", `> 0.7` "Good", `> 0.3` "Fair", else "Poor".

## Used-car lot ("Rocco's") and used-parts lot ("Parts Galore")

Both are regenerated by the weekly refresh `FUN_00462930`. It is called once whenever
`FUN_004628c0` crosses at least one week boundary, and is not repeated per week.

1. Zero lot sold flags `+0xab8[6]` and used-part sold flags `+0xad0[15]`.
2. For each lot car `i = 0..5` (cars at `profile+0x260 + i*0x160`):
   1. `+0xb0c[i] = rand() % 17`: which `shopper_cars_desc_NN.jpg` blurb is shown
      (sprite 7+v; purely cosmetic).
   2. `n` = number of car inis (asserts "There are no cars!" if 0). `g = rand() % n`.
   3. **Only if the player has no current car** (`FUN_00463ad0 == 0`) and `n >= 10`:
      - While `g` is SHEBEAST/REPTO/BRAIN/ALIEN: `g = rand() % n`.
      - Then for each earlier lot car `j < i`: if `g == lot[j].gencar`, `g = rand() % n`
        (one re-roll per clash, specials not re-checked).
      - As implemented, when the player owns a car neither filter runs, so special cars and
        duplicates can appear in the lot. Probably a bug; reproduce it.
   4. `car.gencar = g`. `car.ini = gencar[g].ini`.
   5. `FUN_00407cc0(car, 1)` builds the parts (below).
   6. `FUN_00406070(car)`: best ET 100, gloss 0, decal 0,
      `r,g,b = (rand()%11)*0.1` each (in that order), tuning 0, `base = rand() % 2001`.
3. Used parts: 5 rounds, each round adds one **Body** (cat 1), one **Chassis** (cat 2) and
   one **Engine** (cat 0) part, giving 15 parts at `profile+0xaa0` (vector data +0xaa8). Per part:
   1. `slot = FUN_0045ab80(cat)`: repeat `s = rand() % nSlots` until `s` is not
      BODY_00/BODY_04 and `slot[s].cat == cat` (one rand per try).
   2. `part = FUN_0045ce00(slot, N=0)`: `rand() % (#parts in slot)`.
   3. For each part already in the list with the same ID: re-pick slot+part once
      (2+ rands).
   4. `FUN_0045e150`: `cur = rand() % max + 1`.

`FUN_00407cc0(car, level)` builds a random car (level 1 = stock: first part of each slot).
It clears the parts, then walks the slot table in load order (Engine, Body, Chassis file
order):

- BODY_00 and BODY_04: skipped.
- Needed slot: `p = rand() % min(level, #parts)` among the first `level` parts, then
  `cur = rand() % max + 1`, then install.
- Not needed, body category: `if (rand() % 4 != 0)` install as above. One extra rand,
  plus 2 when installed.
- Not needed, other categories (ENGINE_03 turbo, ENGINE_17 N2O, CHASSIS_08/09): skipped,
  no rand.

Lot asking price = `base + Σ ACV` of those parts (`FUN_00406c40`). With level 1 every part is
index 0 of its slot. So the price is `rand()%2001` + Σ ACV(part 0 of each Needed slot)
+ ACV(part 0) for each optional body slot that won its 75% roll.

These numbers are computed from the cfg data in `tests/data/re/economy.json`
(`lot_price_min`, `lot_price_max`).

## RNG consumption order

Every `rand()` site in HotRod.exe:

| Function | Purpose |
|---|---|
| `FUN_00406070` | Car colour (3) + base value |
| `FUN_00407cc0` | Random car parts |
| `FUN_00408850` | Wear |
| `FUN_004184e0`, `FUN_00418670`, `FUN_00418a40` | Quick-race / AI car randomisation |
| `FUN_0041e830` | Race (see race.md) |
| `FUN_004293d0` | Race/audio (see race.md) |
| `FUN_00440a60` | Quick race setup |
| `FUN_00453b70` | Racers screen ctor, `+0x394 = rand()%10`, use UNKNOWN |
| `FUN_00454030` | 6-of-10 racer shuffle + part bet |
| `FUN_0045ab80`, `FUN_0045ce00`, `FUN_0045cfb0`, `FUN_0045e150` | Parts |
| `FUN_004623a0` | Event schedule |
| `FUN_00462930` | Weekly lots |

A bit-exact reimplementation must call one shared MSVC-compatible LCG in exactly this order.
The seed is `time(NULL)`, so the original itself is not reproducible across runs.
Determinism tests should seed explicitly.

## Open questions (UNKNOWN)

- `profile+0x110` ("penaltyTier", save.md): set to **1** at profile creation
  (`FUN_0045e530` @0x45e687) and clamped to ≤ respect level (`+0x30`) on load
  (`FUN_0045e970` @0x45f093). So a fresh career pays −$90 per collision, and −$40 after
  reloading at respect level 0. No other writer was found (SaveRE agrees); a higher tier is
  therefore unreachable in normal play as far as found.
- Exact producer of the race outcome code (`DAT_004bd0ac+0x32c` 1/2/3/5) and of
  `DAT_004a07d8` (pink slips) / `DAT_004a04f4` (part bet active): race.md and the racers popup
  (`racers_slips_popup.jpg`, `racers_part_popup.jpg`).
- Meaning of the racers-screen value `+0x394 = rand()%10` (`FUN_00453b70` @0x453c39).
