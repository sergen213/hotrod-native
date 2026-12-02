# Vehicle physics (drag race)

Sources: `analysis/decomp/HotRod` (HotRod.exe, image base 0x400000), `analysis/decomp/CinePhysics`
(CinePhysics.dll, base 0x10000000), disassembly via `objdump -M intel`. Constants were read from the PE
with `tools/physref/peconst.py <binary> <hexaddr>...`. Reference model: `tools/physref/physref.py`.
Status tags: **VERIFIED** = read directly from code/data; **APPROX** = our substitute for IVP internals;
**UNKNOWN** = not resolved, needs a Wine reference measurement (list at the end).

## 1. What CinePhysics really is

* CinePhysics.dll is Canopy's thin `cpPhy*` wrapper around a **statically linked Ipion Virtual Physics
  (IVP)** SDK — the engine Havok bought in 2000, later used in Source's vphysics. That is where the
  "Havok" claim comes from. The evidence:
  * IVP class names in the strings: `IVP_SurfaceBuilder_Ledge_Soup`, `IVP_SurfaceBuilder_Pointsoup`,
    `active_IVP_FLOAT`.
  * IVP's German debug messages (`Mehr als 27 Kinder`).
  * The bundled qhull, and IVP environment creation with the license key `tubesoft_ritter` /
    0x546382c9 (`cpPhyEnvironment::postLoad` 0x10007910).
* Gravity is set to (0, 9.81, 0), using IVP's y-down convention (`postLoad`; the default `Gravity`
  param is -9.81). Simulation goes through `cpPhyEnvironment::simulate_until(t)` 0x100078e0, which
  calls IVP's time manager.
* The car is a `cpPhyJeep`. It is the IVP "jeep" sample: an `IVP_Car_System` built over real wheel
  bodies, constructed in `cpPhyJeep::setup_vehicle` 0x1000ded0, the ctor 0x1000d580, and
  `fill_in_vehicle_properties` 0x1000dc60.
* `cpPhyHarley` and `cpPhyGolem` are unused by HotRod (no imports).

### HotRod.exe uses the jeep only as an actuator

* HotRod.exe imports exactly these: `setup_vehicle`, `update_actions`, `setMaxSpd`, `nudge`,
  `activate_hand_brake`, `recheck_hand_brake`, `getCarBodyOrientation`, `getWheelOrientation`.
* All drag-racing behaviour (gears, "RPM", shifting, launch, nitro, speed growth) is game-side
  arcade logic in `cpVehiclePhysics` (HotRod.exe 0x467df0–0x46c100).
* That logic drives the jeep through three things:
  1. `jeep+0x54` maxSpd. This is a **hard velocity clamp**: `update_actions` rescales the body and
     wheel linear velocity to maxSpd whenever |v| ≥ maxSpd.
  2. `jeep+0x58`, a constant wheel torque applied while the throttle is non-zero.
  3. A launch "peel" timer that ramps the wheel material friction.
* The car's speed is therefore min(speed cap, traction-limited speed). See §6.

**Recommendation for the port:** do **not** add Jolt or any generic rigid-body engine for the car.
* On a straight strip the measurable outcome (ET, MPH, launch behaviour) is fully set by the
  HotRod-side cap logic plus a traction limit.
* A custom 1-D longitudinal model, plus a cosmetic suspension/pitch, reproduces it exactly where it
  matters and stays deterministic.
* Collisions on the strip are limited to two parallel lanes and the `VOID` off-track trigger, so
  simple AABB/plane tests suffice.
* If a later wave needs freeroam bumping, Jolt's `VehicleConstraint` would be the choice, but no game
  mode found so far needs it.

## 2. Part stats → 7 "mods"

### Part files

* Part files are `cfg/{engine,chassis,body}/P_*.ini`, loaded by `cpParts` 0x45c0f0 from tokenizer
  lines 16–22.
* Each part carries seven floats, kept in the part record at +0x74…+0x8c:

| key | field | meaning in physics |
|---|---|---|
| `PART_SPD` | s_maxSpd | gear top speeds, torque |
| `PART_HP` | s_hp | gear top speeds, cap growth rate, launch nudge |
| `PART_GL` | s_gearLo | cap growth rate in gears 1–3 |
| `PART_GH` | s_gearHi | cap growth rate in gears 4–5 |
| `PART_WTRAC` | s_wTraction | launch wheelspin duration, nudge |
| `PART_STRAC` | s_sTraction | launch wheelspin duration, nudge |
| `PART_CLUTCH` | s_clutch | shift time |

The other fields (`PART_DURA`, `PART_PERF`, cost and so on) are not read by the physics.

### Player car (cpCarStats getters)

Each getter sums its field over the installed-part vector (`car+0x140..0x144`, stride 0xF0) and
clamps the result to [0,1]:

* maxSpd = Σspd — 0x406380
* hp = Σhp·(1+0.1·car[+0x80]) — 0x406450. Returns 0 unless `FUN_00406130` (engine-complete check)
  passes.
* gearLo = Σgl — 0x406560
* gearHi = Σgh — 0x406630
* wTrac = Σwtrac·(1+0.1·car[+0x78]) — 0x406700
* sTrac = Σstrac·(1+0.1·car[+0x88]) — 0x406810
* clutch = Σclutch — 0x406b30

`car+0x78/0x80/0x88` are doubles whose meaning is **UNKNOWN** (likely garage tuning or upgrade
levels; GameRE scope).

### AI / opponent cars

* `FUN_00418fb0(record, t)` sets the record time `+0` to t and **all seven mods** to
  `getModValue(t)` (FUN_00419170).
* That function linearly interpolates this table (time s → mod). Below 9.1 it returns 1; at 21.95 or
  above it returns 0:

```
21.95→0.0  20.16→0.1  18.06→0.2  16.31→0.3  14.49→0.4  13.53→0.5
12.65→0.6  11.84→0.7  10.99→0.8  10.42→0.9  10.0→0.95  9.1→1.0
```

This table is effectively the developers' measured ET curve. We use it as the validation target (§9).

### Car record (0xF0 bytes)

* The record is copied into the vehicle at +0x1c0 by FUN_0046ae20.
* +0x00 = quarter time (float). For the player this is `DAT_004a06d8` (gGameStats 0x4a04e0 + 0x1f8);
  for the opponent it is `DAT_004a05e8`.
* +0xd4…+0xec = mods, in the order maxSpd, hp, gearLo, gearHi, wTrac, sTrac, clutch.
* `FUN_004683a0` (physics create) adds them into the vehicle mods with clamp [0,1] (`FUN_004688d0`).
  The vehicle fields are:

| offset | mod |
|---|---|
| +0x384 | hp |
| +0x388 | wTrac |
| +0x38c | sTrac |
| +0x390 | clutch |
| +0x394 | gearLo |
| +0x398 | gearHi |
| +0x39c | maxSpd |

* With cheat flag `DAT_004bcf94`, all mods start at 1.0.
* Values are printed between `MODS` markers to stdout.

## 3. carstats.ini (free-rev "RPM" only)

* Loaded by `FUN_0046c460`. There are five rows (CLASS_A, B, C, D, S). Class times are hardcoded:
  17, 15, 13, 10, 7.
* Per row, columns 1, 3, 5, 7, 9, 11 go to `accel[0..5]`, and columns 2, 4, 6, 8, 10 go to
  `speed[1..5]` (speed[0] = 0).
* `grabCarStats(t)` (0x46c630) clamps t to [7,17] and linearly interpolates the two rows that bracket
  t.
* `FUN_004698b0` then **overwrites the speed table** with the hardcoded gear base speeds
  `{10000, 3, 7, 10, 14, 20}` at this+0x168…0x17c. The carstats speeds are therefore dead data.
* `accel[gear+1]` (neutral uses accel[0]) is used only by the free-rev tach `this+0x98` (§5). It does
  not affect motion.

## 4. Gears and top speeds

* `this+0x14c` is the gear: -1 = neutral, 0…4 = 1st…5th. The car starts in neutral (ctor 0x467df0).
* Gear top speed, `FUN_00469810`:
  `gearMax(g) = 3·hp + (0.65·maxSpd + 0.75)·{3,7,10,14,20}[g]`. Neutral gives 10000.
  Units are world units/s.
* World scale:
  * The drag strip is 157.087 units from spawn z to the finish clip plane (TRACK_DRAG_01, per
    LevelRE). TRACK_01 is 157.480 units.
  * Displayed "mph" = 3.33·1.8·|v| = **5.994·|v|** (§8).
* Shift up, `FUN_00469160`:
  * Not allowed when gear > 3.
  * If gear ≥ 0, the shift timer is extended: `this+0xa0 += (2 − clutch)·k`, with k = 0.125 if the
    old gear is 3 (4th→5th), else 0.25.
  * For the **player only** (`this+0x18`==1), a shift with tach% ≤ 74 is a bad shift and adds a
    further +0.25 s. AI shifts are always good.
  * Then gear += 1. If the new gear is 0, the free-rev rpm is halved. Rpm is clamped to [0,100].
* Shift down, `FUN_00469340`: gear −1, then `rpm = |v|·100/base[g]`. If that exceeds 100, rpm is set
  to 100; if negative, to 0.
* While `this+0xa0 > 0` (shifting), throttle input is converted into a release (FUN_004694d0), so no
  drive torque is applied. The speed cap is frozen (§6).
* `FUN_00468f10` counts `0xa0` down by dt each frame.
* There is no automatic transmission inside the vehicle. Auto-shift exists only as the AI driver (§7).
  Manual is the player keys (§7).

## 5. Tachometer ("RPM")

There are two different gauges.

### Free-rev rpm `this+0x98`

This is the value shown before the race, while `game+0x298 == 0`.

* Throttle, `FUN_004693d0(this, amount)`:
  * If shifting, call release instead.
  * Set `0xa8 = (gear ≥ 0)` and `0x380 = 1`.
  * `rpm += accel[gear+1]·dt·amount`, plus nitro boost `dt·this+0x198` while nitro is active.
  * Clamp to [0,100]. Reaching 100 sets rpm to **98** (limiter bounce).
* Release, `FUN_004694d0`:
  * Set `0xa8 = 0` and `0x380 = 0`.
  * `rpm -= 60·dt`; if it goes negative, set rpm to 0.01.
  * If not shifting:
    * In neutral, rpm below 8 is set to 10.5 (idle).
    * In gear, rpm is floored at |v|·100/base[g].
  * Clamp to [0,100].

### In-race tach `FUN_004695e0`

Used while racing and gear ≥ 0. It returns `this+0x2e0·100`.

1. Band:
   * lo = 0 for 1st, gearMax(0) for 2nd, gearMax(g−2) otherwise.
   * hi = gearMax(g).
2. Target = clamp(|max(v,lo) − lo| / (hi − lo), 0, 1).
3. First call: initialise to the target. After that, the value moves toward the target by
   **+0.25·dt** or **−0.5·dt per call**.
   * While the throttle flag `0x380` is set, drops between −0.03 and 0 are cancelled.
4. Clamp to [0,1]; then floor at 0.1.

**The step is per call, not per frame.** The function is called by:

* the AI driver: 1 call per frame;
* the engine-sound update `FUN_0042aee0`: 1–2 calls;
* the HUD `FUN_00426dc0`: player only;
* shift-up: 1 call;
* the bog test in the update (§6): 1–3 calls.

The effective rise rate is therefore **UNKNOWN** in practice (see §10). physref's `--tach-calls`
defaults to 1, which fits the developers' ET table best.

## 6. Speed cap, acceleration, launch (per frame, `FUN_00469930`)

Order of operations each frame:

1. vtable+0x34.
2. `468f10`: shift timer; `0xb8 = −0.75` if (0xa8 and gear ≥ 0), else 0.
3. 468e40 / 468ef0 (steering decay, hand-brake flags).
4. vtable+0x2c: controller (player keys or AI, §7).
5. `46a610`: nitro timer.
6. `46acc0`: peel timer.
7. Collision flags `4690e0`. `0x134` = some wheel without contact; `0xb4` = body hit.

Then:

```
thr      = (0xd8 handbrake or 0xa8==0) ? 0 : this+0xb8        (FUN_00469880)
gm       = gearMax(gear)
rate     = (gear<3 ? gearLo : gearHi)*0.1 + 0.3 + hp ; if nitro(0x184): rate *= 2.1
idx      = first k in 0..4 with gearMax(k) >= |v| (5 if none)
if player and gear>=2 and gear>idx and racing:            # "bog": short-shifted
    t% = tach(); if t%<20: rate *= t%*0.004  elif t%<30: rate *= t%/120
cap(0x180):  gear<0          -> 10000
             thr<0           -> cap += (gm-cap)*rate*dt
             else if 0xa0<=0 -> cap -= dt                    (coasting)
             clamp cap to [0, gm]
jeep.setMaxSpd(cap); jeep.gear = max(gear,0)
jeep+0x58 (wheel torque) = thr!=0 ? 12-(1-maxSpd)*10 : 0
jeep.update_actions(dt*100, thr, steer*-0.25, 0, 0x134)
```

### What `update_actions` does

`cpPhyJeep::update_actions` is 0x1000d240; see the disassembly (the decompilation of this function
and of `do_engine` is broken).

1. `jeep+0x5c = p1·0.01` (dt).
2. `jeep+0x4c = −get_body_speed(z)`. This is the signed forward speed the game reads everywhere as
   |v|.
3. Velocity clamp to maxSpd (body plus all four wheel bodies).
4. Steering.
5. Peel ramp (below).
6. `do_engine`: the same torque `jeep+0x58` goes to **all four wheels** whenever throttle ≠ 0. The
   brake path, which uses props `+0xd4/+0xd8/+0x7c`, is never used, because brake is always passed
   as 0.

### Launch / burnout (peel)

* `FUN_0046a7d0` sets peel on (`0x1a0`), zeroes `0x1a8`, and sets
  `jeep+0x44 = (3 − 2·wTrac − sTrac)·100`, `jeep+0x48 = 0`.
* Inside `update_actions`, while `0x44 > 0`:
  * `0x48 += dt·100`;
  * f = 0x48/0x44 · 0.5;
  * **wheel friction = (f < 0.2 ? 0 : f)** on both wheel materials (front and rear).
* When `0x48 ≥ 0x44`, both are set to **1.5**, `props+0x1ec = 0.5`, and `0x44 = 0`.
* So for the first 40 % of T = 3 − 2w − s seconds the tyres have zero grip (pure wheelspin), then grip
  ramps from 0.2 to 0.5, then jumps to 1.5.
* Initial material friction is front 1.5 (props+0x160) and rear 1.8 (props+0x164). The body is
  friction 1.0, elasticity 0.2. Material ctor `FUN_10026460(friction, elasticity)`.
* `FUN_0046acc0` clears `0x1a0` after 2.5 s. It spawns tyre smoke every 0.6 s.
* Launch nudge, at the tail of 0x469930:
  * Condition: peel on, `0x1a8 < 1.5`, gear < 2, and |fwd speed| ≤ L, where
    L = 0.4·(0.75·hp + 0.25·wTrac + 0.25·sTrac).
  * Action: `jeep.nudge(impulse)` with magnitude (L − |v|)/L · dt · 15 along the body forward.
  * The decompiler aliases the compared value with orientation-matrix locals, so it is **UNCERTAIN**
    whether it compares |v|.

### Traction (APPROX)

* IVP is replaced by a point mass. Total mass is 1.8: body 1.0 (props+0x7c) plus 4 wheel balls of
  0.2 (props+0xd4/0xd8).
* Wheel radius 0.1225 (props+0xd0). Extra gravity 0.3·g on the body (ctor: `props+0x7c·g·props+0xc4`).
* Wheel torque ≥ 2 on r = 0.1225 always exceeds grip. The car is therefore traction-limited at
  a = μ·μ_ground·(m + 0.3·m_body)·g/m ≈ 1.17·μ·g, then clamped by the cap.
* Ground material friction and IVP's friction combination rule are **UNKNOWN**; 1.0 and a product
  are assumed.
* Other jeep properties (suspension springs 0x174/0x178 = 100, 0x188…, stabiliser and so on) are
  listed in `fill_in_vehicle_properties`. They are cosmetic on a flat strip.

## 7. Drivers

### Player (`FUN_004214f0`)

Key ids are indices into the binding table at 0x4a01d0. The default bindings are in UiRE's scope.

| Key | Action |
|---|---|
| 0x12 | Accelerate. Held: `throttle(this+0x220)`, where +0x220 is the analog amount, clamped [0,1]. Released: `release`. |
| 0x16 | Brake / hand brake (`FUN_00468f80`). |
| 0x1b | Shift up (allowed before the start too). |
| 0x1c | Shift down (only while racing). |
| other | Nitro (`FUN_0046a5a0`) is gated on: has nitro (`400`), not active, `0x188 < 2.0`, race started. |

Behaviour:

* Releasing 0x16 while in gear with `0x1b0 == 0` triggers the launch peel.
* If hp ≥ 0.9 there is extra launch smoke.
* Leaving the line before `game+0x298` (race started) calls `FUN_00423080(this,4)`. This is the
  false-start path (UNVERIFIED).

### AI (`cpAiVehicle` FUN_00401dc0)

* Before the start: throttle(1.0) plus hand brake. In gear 0 this revs against the limiter.
* At the start, if rpm > 20, launch peel.
* If the car time is ≥ 10 s:
  * nitro when gear > 1 and nitro is available (and game mode 5 or class > 1);
  * shift up when tach% > **78**.
* If the time is < 10 s ("sooper car"):
  * shift into 1st immediately;
  * shift up when tach% > clamp(ftol(x), 65, 95). The argument x is **UNKNOWN**; physref uses 78.

### Nitro (`FUN_0046a610`)

* Active (`0x184`) for 2.0 s (`0x188` ≥ 2 → off).
* Cap rate ×2.1. Free-rev rpm += dt·`0x198`.
* `this+400 = (car record +0xd0 short != 0)`: has nitrous.
* One shot per race. The value of the reload field `0x18c` = 2.0 is unused. `0x198` is never set
  (=0) in code seen so far.

## 8. Timing, ET and MPH

* Frame dt (`FUN_0041d3a0`): `game+600` = wall-clock delta.
  * Clamped to **0.1 s**.
  * ×0.2 in slow-motion (`game+0x30`).
  * ×`game+0x128` in a special mode (`DAT_004a04ec`).
* The game logic is variable-step. IVP internally steps at its own fixed PSI rate through
  `simulate_until`; that rate is **UNKNOWN** (IVP default is believed to be 1/66 s; not found as a
  constant).
* Race clock `game+0x278 += dt` each frame. ET = `game+0x278 − game+0x268` (start).
* The race ends when the car's contact list contains `FINISH` (string 0x4881f8; finish clip plane,
  §4). `VOID` means off track.
* ET is recorded via `FUN_00408020` (best ET at record+0x50; the default is 90.0; asserts t > 6.0).
* Bracket/DQ windows in mode 6 are at 0x4229d0 (race rules, GameRE).
* There is **no 60 ft / 330 ft** computation anywhere (no strings and no code). The game shows only ET
  and MPH.
* Speedometer (HUD `FUN_00426dc0`):
  * raw = |jeep+0x4c|·3.33;
  * the needle `+0xa0` approaches it at rate (diff)·dt·30, minimum step 0.1.
* MPH (0x427679): `mph = needle·1.8` (plus a small smoothing term at +0xb8).
  * The race's maximum is kept in `gGameStats+0x300` (FUN_00417a90).
  * After the race it is stored as best MPH at record+0x58 (`FUN_004080d0`).
  * So trap MPH ≈ 5.994·max|v|.

## 9. Validation (physref)

Command: `python3 tools/physref/physref.py`. Defaults: dt 1/60, AI driver, tach-calls 1. Each car is
generated from its time via getModValue. The JSON is in `tests/data/re/physics_ref.json`.

| target t (table) | physref ET | trap |
|---|---|---|
| 21.95 (mods 0) | 23.02 | 86.6 |
| 18.06 (0.2) | 17.30 | 108.7 |
| 13.53 (0.5) | 13.28 | 138.5 |
| 10.99 (0.8) | 10.87 | 167.4 |
| 9.10 (1.0) | 8.55 | 186.9 |
| Class A 17 / B 15 / C 13 / D 10 | 16.25 / 14.65 / 12.72 / 9.82 | |

* The fit to the developers' own calibration table is within about 1 s everywhere, and within 0.3 s
  for mods ≥ 0.5.
* With `--tach-calls 2` the model is about 0.5–1 s faster in the middle of the range.
* Self-check: `python3 tools/physref/physref.py --selftest`.

## 10. Remaining unknowns, to measure with the Wine reference harness

1. **Per-frame count of `FUN_004695e0` calls** (effective tach rise rate), for the player and for an
   AI car. Measure the time from launch to the first upshift for the AI at a known class.
2. **IVP internal PSI step**, and whether car motion is frame-rate dependent. Run the same AI race at
   30 and 60 fps and compare ET.
3. **Ground friction and IVP friction combination.** Measure the launch: time to 1 unit and to 10
   units for a stock car and for a car with wTrac = sTrac = 1 (no peel).
4. Coasting deceleration while shifting (body damping / rolling resistance in IVP).
5. Meaning of `car+0x78/0x80/0x88` (tuning multipliers) and the full player-car record build (which
   code calls the cpCarStats getters into record +0xd4).
6. The supercar AI shift threshold `ftol(x)` source (0x402200 area).
7. Wear/damage. No physics read of durability or damage was found. Engine damage (`Engine_Damage.wav`)
   and part durability are economy-side (GameRE). Verify that a damaged car does not race slower.
8. Exact trap smoothing term at HUD `+0xb8/+0xc0`.
9. Whether `0x1a0` (peel) is also set on a player launch without the brake (rolling start).
