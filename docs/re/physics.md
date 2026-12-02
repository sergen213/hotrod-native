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

### Per-car inputs

The only car-specific input to the physics is the model: `cpVehiclePhysics` (HotRod.exe 0x4688xx, caller of
`cpPhyJeep::setup_vehicle` 0x1000ded0) reads the TIRE_FRONT_LEFT/FRONT_RIGHT/BACK_LEFT/BACK_RIGHT node
locations of the car's CMX and passes them as the four wheel positions (props+0x4c..0x78). Mass, inertia,
radius, friction and torque come from `fill_in_vehicle_properties` and the mods and are the same for every
body. `cfg/cars/CarNN.ini` holds only CAR_YEAR, CAR_MODEL, CAR_CMX and CAR_PIC (data.md §2.2). So two bodies
with the same parts differ only through IVP's response to the wheel positions, which the point-mass port
ignores (equal ETs by design). Measured: cheat cars C and D and the stock CAR5 body with the same 180 hp parts,
timed shifts, 60 fps, run 23.30 / 23.22 / 23.30 (WineRef `body60`), within one shift frame of each other.

### How the target ET reaches an AI car

There is no governor, dial-in or derate. The racer's TIME (street) or the drawn bracket time (drag:
`target + 0.1 − (rand()%50)·0.01`) sets all seven mods to getModValue(T) (race.md §10), the free-rev table
from carstats.ini (§3), and m_time = T − (rand()%6)·0.1, which picks the shift rule: tach > 78 for
m_time ≥ 10, else 1st at once and tach > clamp(95 − (10 − m_time)·30, 65, 95); nitro from 3rd (m_time ≥ 10)
or in 5th (race.md §13). Every T ≤ 9.1 gives the same car (mods 1, threshold 65), so the King (8.8) and the
sub-10 brackets run the same ET (port 8.85; original Rocco, T 8.9, 8.73).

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

* Part files are `cfg/{engine,chassis,body}/P_*.ini`, loaded by `cpParts` cpParts::load 0x45c0f0 from tokenizer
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
* hp = Σhp·(1+0.1·car[+0x80]) — 0x406450. Returns 0 unless `cpCarStats::isRaceable` (0x406130) (engine-complete check)
  passes.
* gearLo = Σgl — 0x406560
* gearHi = Σgh — 0x406630
* wTrac = Σwtrac·(1+0.1·car[+0x78]) — 0x406700
* sTrac = Σstrac·(1+0.1·car[+0x88]) — 0x406810
* clutch = Σclutch — 0x406b30

`car+0x78/0x80/0x88` are the last-minute tweak sliders (**RESOLVED**, race.md §12): +0x78 Tire Pressure
(→ wTrac), +0x80 Fuel Mixture (→ hp), +0x88 Shocks (→ sTrac), each in [0,1], so each adds at most +10 %.
They also raise part-blow odds (race.md §11). Port: `physics::modsFromParts(parts, Tweaks{tire, mix, shock})`.

### AI / opponent cars

* `Race_SetCarRecordTimeAndMods (0x418fb0)(record, t)` sets the record time `+0` to t and **all seven mods** to
  `getModValue(t)` (0x419170).
* That function linearly interpolates this table (time s → mod). Below 9.1 it returns 1; at 21.95 or
  above it returns 0:

```
21.95→0.0  20.16→0.1  18.06→0.2  16.31→0.3  14.49→0.4  13.53→0.5
12.65→0.6  11.84→0.7  10.99→0.8  10.42→0.9  10.0→0.95  9.1→1.0
```

This table is effectively the developers' measured ET curve. We use it as the validation target (§9).

### Car record (0xF0 bytes)

* The record is copied into the vehicle at +0x1c0 by Car_ApplyPaintRecord (0x46ae20).
* +0x00 = "quarter time" (float), read by the race for grabCarStats (`g_PlayerCarQuarterTime` (0x4a06d8) player,
  `g_OpponentTargetTime` (0x4a05e8) opponent). AI records hold their target time. **For the player it is not a time
  (RESOLVED):** `Car_BuildRaceCarRecord` (0x408b20) (asm 0x408c7c/0x408cb2/0x408ef6) stores `cpCarStats::getGarageHorsepower` (0x406360) = **700·hp + 180**,
  the garage horsepower ("180 hp" for a stock car), so grabCarStats always clamps it to 17 and the player
  gets the CLASS_A accel row. Port: `physics::playerRecordTime(hp)`.
* Stock lot cars (`Car_BuildRandomParts` (0x407cc0) level 1: part 0 of every Needed slot) have identical mods for every car
  model (Car*.ini carry no stats): maxSpd 0.05 (plugs), sTrac 0.05 (rotors), clutch 0.1 (transmission),
  all others 0 (`physics::kStockMods`). There is no rand() in cpVehiclePhysics or cpAiVehicle.
* +0xd4…+0xec = mods, in the order maxSpd, hp, gearLo, gearHi, wTrac, sTrac, clutch.
* `cpVehiclePhysics::create` (0x4683a0) (physics create) adds them into the vehicle mods with clamp [0,1] (`cpVehiclePhysics::addModsClamped` (0x4688d0)).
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

* With cheat flag `g_CheatFlag` (0x4bcf94), all mods start at 1.0.
* Values are printed between `MODS` markers to stdout.

## 3. carstats.ini (free-rev "RPM" only)

* Loaded by `cpVehicleStats::load` (0x46c460). There are five rows (CLASS_A, B, C, D, S). Class times are hardcoded:
  17, 15, 13, 10, 7.
* Per row, columns 1, 3, 5, 7, 9, 11 go to `accel[0..5]`, and columns 2, 4, 6, 8, 10 go to
  `speed[1..5]` (speed[0] = 0).
* `grabCarStats(t)` (0x46c630) clamps t to [7,17] and linearly interpolates the two rows that bracket
  t.
* `Car_LoadAccelTable` (0x4698b0) then **overwrites the speed table** with the hardcoded gear base speeds
  `{10000, 3, 7, 10, 14, 20}` at this+0x168…0x17c. The carstats speeds are therefore dead data.
* `accel[gear+1]` (neutral uses accel[0]) is used only by the free-rev tach `this+0x98` (§5). It does
  not affect motion.

## 4. Gears and top speeds

* `this+0x14c` is the gear: -1 = neutral, 0…4 = 1st…5th. The car starts in neutral (ctor cpVehiclePhysics::cpVehiclePhysics 0x467df0).
* Gear top speed, `Car_GetGearTopSpeed` (0x469810):
  `gearMax(g) = 3·hp + (0.65·maxSpd + 0.75)·{3,7,10,14,20}[g]`. Neutral gives 10000.
  Units are world units/s.
* World scale:
  * The drag strip is 157.087 units from spawn z to the finish clip plane (TRACK_DRAG_01, per
    LevelRE). TRACK_01 is 157.480 units.
  * Displayed "mph" = 3.33·1.8·|v| = **5.994·|v|** (§8).
* Shift up, `cpVehiclePhysics::shiftUp` (0x469160):
  * Not allowed when gear > 3.
  * If gear ≥ 0, the shift timer is extended: `this+0xa0 += (2 − clutch)·k`, with k = 0.125 if the
    old gear is 3 (4th→5th), else 0.25.
  * The tach `Car_UpdateTach` (0x4695e0) is called once (for every car: it advances the smoothed tach).
  * For the **player only** (`this+0x18`==1), `ftol(tach%) ≤ 74` (`cmp 0x4a`) is a bad shift and adds a
    further +0.25 s. AI shifts are always good.
  * Then gear += 1. If the new gear is 0, the free-rev rpm is halved. Rpm is clamped to [0,100].
* Shift down, `cpVehiclePhysics::shiftDown` (0x469340): refused in neutral; gear −1, then `rpm = |v|·100/base[g]` (100 when the new
  gear is neutral), clamped to [0,100].
* While `this+0xa0 > 0` (shifting), throttle input is converted into a release (Car_ReleaseThrottle (0x4694d0)), so no
  drive torque is applied. The speed cap is frozen (§6).
* `cpVehiclePhysics::updateShiftTimer` (0x468f10) counts `0xa0` down by dt each frame.
* There is no automatic transmission inside the vehicle. Auto-shift exists only as the AI driver (§7).
  Manual is the player keys (§7).

## 5. Tachometer ("RPM")

There are two different gauges.

### Free-rev rpm `this+0x98`

This is the value shown before the race, while `game+0x298 == 0`, and in neutral.

* Throttle, `cpVehiclePhysics::throttle (0x4693d0)(this, amount)`:
  * If shifting (`0xa0 > 0`), call release instead.
  * Set `0xa8 = (gear ≥ 0)` and `0x380 = 1`.
  * `rpm += accel[gear+1]·dt·amount`, plus nitro boost `dt·this+0x198` while nitro is active.
  * Clamp to [0,100]. Reaching 100 sets rpm to **98** (limiter bounce).
* Release, `Car_ReleaseThrottle` (0x4694d0):
  * Set `0xa8 = 0` and `0x380 = 0`.
  * `rpm -= 60·dt`; if it goes negative, set rpm to 0.01.
  * If not shifting:
    * In neutral, rpm below 8 is set to 10.5 (idle).
    * In gear, rpm is floored at |v|·100/base[g].
    * Clamp to [0,100].

### In-race tach `Car_UpdateTach` (0x4695e0)

Used while racing and gear ≥ 0 (otherwise it returns the free-rev rpm). It returns `this+0x2e0·100`.
`+0x2e0` is a float, so each smoothing step is rounded to float (the port does the same); the AI's
`tach > threshold` test is exact at 65 and depends on it.

1. Band:
   * lo = 0 for 1st, gearMax(0) for 2nd, gearMax(g−2) otherwise.
   * hi = gearMax(g).
2. Target = clamp(|max(v,lo) − lo| / (hi − lo), 0, 1).
3. `0x2e0` starts at −1.0 (vehicle ctor, Car_UpdateTach+0x1b1 0x469791); the first call sets it to the target. Each call then
   moves it toward the target by **+0.25·dt** or **−0.5·dt**.
   * While the throttle flag `0x380` is set, drops between −0.03 and 0 are cancelled.
4. Clamp to [0,1]; then floor at 0.1.

**The step is per call, not per frame.** Call sites per frame (VERIFIED, vtables at vt_PlayerVehicle 0x479824 player /
0x476d28 AI):

| caller | player | AI |
|---|---|---|
| shift-up `cpVehiclePhysics::shiftUp` (0x469160) (every upshift from gear ≥ 0) | 1 | 1 |
| vtable+0x2c inside the update: player = engine sound `cpJeep::updateEngineSound` (0x42aee0); AI = empty `cpAiVehicle::engineSoundNop` (0x402270) | 1 (2 in 5th) | 0 |
| AI brain `cpAiVehicle::brain` (0x401dc0) shift test | — | 1 |
| bog test in the update (gear ≥ 2, gear > speed index) | 2 (tach ≥ 30 or < 20) or 3 | 0 |
| HUD `Hud_Update` (0x426dc0) (once per rendered frame) | 1 | 0 |

So the AI tach rises at 0.25/s per frame (one call), the player's at ≥ 0.5/s. physref and the port model
exactly these calls in this order (the HUD read is folded into the end of the player's update).

## 6. Speed cap, acceleration, launch (per frame, `Car_Update` (0x469930))

Order of operations each frame:

1. `0x88 = dt`. Player lane rule (race.md §7). Node/trigger update.
2. vtable+0x34: finish/timeout check (Race_PlayerFinishCheck `0x42b2c0` player, Race_AiFinishCheck `0x401b80` AI).
3. `468f10`: shift timer; `0xb8 = −0.75` if (0xa8 and gear ≥ 0), else 0.
4. `468e40`: steering decay when no steer key this frame (`steer −= sign·5·dt`, snapped to 0 below 0.2);
   while steering `0xb8 *= min(1, 1.7 − 0.4·|steer|)` (no effect: only the sign of 0xb8 is used).
5. `468ef0`, vtable+0x2c (player engine sound, §5), `46a610` nitro, `46acc0` peel timer,
   `46bdf0` breakdown (handbrake every frame once broken), `4690e0` contact flags.
6. `468a80` at the very end clears `0xa8` (throttle), `0xd8` (handbrake), `0xac` (steering): the driver must
   call throttle or release every frame (both drivers do).

The drivers run **before** the update in the same frame (player input `Race_UpdatePlayerInput` (0x4214f0) from the game loop;
AI brain inside `cpAiVehicle::update` (0x401340)), so the throttle flag read by 468f10 is the current frame's.

```
thr      = (0xd8 handbrake or 0xa8==0) ? 0 : this+0xb8        (Car_UpdateThrottleValue (0x469880))
gm       = gearMax(gear)
rate     = (gear<3 ? gearLo : gearHi)*0.1 + 0.3 + hp ; if nitro(0x184): rate *= 2.1
idx      = first k in 0..4 with |v| <= gearMax(k) (5 if none)
if player and gear>=2 and gear>idx:                        # "bog": short-shifted
    if tach() >= 20: if tach() < 30: rate *= tach()*f32(1/120)
    else:                         rate *= tach()*f32(0.004)
cap(0x180):  gear<0          -> 10000
             thr<0           -> cap += (gm-cap)*rate*dt
             else if 0xa0<=0 -> cap -= dt                    (coasting)
             clamp cap to [0, gm]
jeep.setMaxSpd(cap); jeep.gear = max(gear,0)
jeep+0x58 (wheel torque) = thr!=0 ? 12-(1-maxSpd)*10 : 0
jeep.update_actions(dt*100, thr, steer*-0.25, 0, 0x134)
```

Note the cap also coasts down before green: a player who selects 1st while holding the brake sees the cap
fall from gearMax(0) at 1 unit/s until green (faithful quirk; it recovers after launch).

### What `update_actions` does

`cpPhyJeep::update_actions` is 0x1000d240; see the disassembly (the decompilation of this function
and of `do_engine` is broken).

1. `jeep+0x5c = p1·0.01` (dt).
2. `jeep+0x4c = −get_body_speed(z)`. This is the signed forward speed the game reads everywhere as
   |v| (tach, bog test, AI, speedo). It is read **before** the clamp, so it includes the PSI overshoot
   (cap + a·PSI while accelerating); the port keeps it as `VehicleSim::speed()` (`vObs_`, physref
   `v_obs`), separate from the clamped integration speed.
3. Velocity clamp to maxSpd (body plus all four wheel bodies).
4. Steering: IVP car-system vtable+0x4c with **p3** = `steer·−0.25` rad (max 0.625). props+0x1d8 = π/4
   is only read by `calc_steering_angle`, which HotRod.exe does not import.
5. Peel ramp (below).
6. `do_engine`: the same torque `jeep+0x58` goes to **all four wheels** whenever throttle ≠ 0. The
   brake path, which uses props `+0xd4/+0xd8/+0x7c`, is never used, because brake is always passed
   as 0.

The IVP integration itself happens in the **next** frame's `cpPhyEnvironment::simulate_until(+0x2c0)`
(game loop, before input and updates); `+0x2c0` accumulates the same frame dt.

### Launch / burnout (peel)

* `Car_Launch` (0x46a7d0) sets peel on (`0x1a0`), zeroes `0x1a8`, and sets
  `jeep+0x44 = (3 − 2·wTrac − sTrac)·100`, `jeep+0x48 = 0`.
* Inside `update_actions`, while `0x44 > 0`:
  * `0x48 += dt·100`;
  * f = 0x48/0x44 · 0.5;
  * **wheel friction = (f < 0.2 ? 0 : f)** on both wheel materials (front and rear); props+0x1ec = 0.
* When `0x48 ≥ 0x44`, both are set to **1.5**, `props+0x1ec = 0.5`, and `0x44 = 0`.
* So for the first 40 % of T = 3 − 2w − s seconds the tyres have zero grip (pure wheelspin), then grip
  ramps from 0.2 to 0.5, then jumps to 1.5.
* Initial material friction is front 1.5 (props+0x160) and rear 1.8 (props+0x164). The body is
  friction 1.0, elasticity 0.2. Material ctor `cpPhyMaterial::cpPhyMaterial (0x10026460)(friction, elasticity)`.
* `Physics_UpdatePeelOut` (0x46acc0) clears `0x1a0` after 2.5 s. It spawns tyre smoke every 0.6 s.
* **Launch nudge = wheelie (RESOLVED).** At the tail of Car_Update 0x469930 (asm 0x46a1a7..0x46a2c5), with the body
  rotation matrix M (row-major, `getCarBodyOrientation` at `[esp+0xa0]`):
  * L = 0.4·(0.75·hp + 0.25·wTrac + 0.25·sTrac).
  * Condition: L > 0, peel on, `0x1a8 < 1.5`, **M[1][2] ≤ L** (the body pitch, not the speed), gear < 2.
  * `jeep.nudge(f·(M01, M21, −M11), point (0,0,0.5))` with f = (L − |M12|)/L · dt · 15: an impulse along
    the car's up axis applied 0.5 ahead of the centre, self-limited by the pitch it creates. It lifts the
    nose at launch; it does **not** push the car forward. The old physref added it to the forward speed;
    that is removed. Port: cosmetic `VehicleSim::pitch()` (APPROX pitch dynamics: inertia of a 1.55×0.5
    box of mass 1, stiffness 72, damping 4).

### Traction (APPROX)

* IVP is replaced by a point mass. Total mass is 1.8: body 1.0 (props+0x7c) plus 4 wheel balls of
  0.2 (props+0xd4/0xd8).
* Wheel radius 0.1225 (props+0xd0). Extra gravity 0.3·g on the body (ctor: `props+0x7c·g·props+0xc4`).
* Wheel torque ≥ 2 on r = 0.1225 always exceeds grip. The car is therefore traction-limited at
  a = μ·μ_ground·(m + 0.3·m_body)·g/m ≈ 1.17·μ·g, then clamped by the cap. The memlog confirms the size:
  overshoot per PSI = 0.26 → a ≈ 17.2 u/s² after the peel (model 17.17).
* **Wheels spin at the IVP anomaly limit (measured).** The memlog of the four wheel cores (rot_speed at
  core+0x94) reads −93.31 rad/s on every frame with torque on, for the stock car and for an upgraded car alike.
  That is IVP's angular-velocity anomaly handling: the core update (0x1003d857) compares |ω| with
  `max_angular_velocity_per_psi`·(1/PSI) = (π/2)·66 = 103.67 rad/s (IVP_Anomaly_Limits ctor 0x1003a530:
  max_velocity 2000, max_angular_velocity_per_psi π/2) and the default handler 0x1003a670 rescales ω to
  0.9× that = 93.31. The wheel inverse inertia about the axle is ≈ 4165 (front) / 2777 (rear), so the torque
  spins a wheel past the limit within one PSI. The car speed is therefore independent of wheel spin; the
  point mass is the right abstraction. With torque off (shifts) the wheels fall to rolling speed v/r.

### Launch wheelie (measured; mechanism UNKNOWN)

The launch nudge (below) runs while the peel flag is set, `0x1a8` (seconds since launch, `Physics_UpdatePeelOut` (0x46acc0), double)
is below 1.5, and gear < 2 (asm 0x46a1a7..0x46a2c5). In that window the original's car gets only part of its
traction, and the share depends on the nudge pitch limit L = 0.4·(0.75hp + 0.25w + 0.25s):

| car (WineRef `ai60`) | L | phase | measured | full traction | share |
|---|---|---|---|---|---|
| Rocco (mods 1, no peel) | 0.50 | 0.40–1.50 s, friction 1.65 | 7.2 u/s² | 18.9 | 0.38 |
| sub-12 qualifier (mods 0.79, peel 0.64 s) | 0.39 | peel ramp 0.32–0.63 s, friction 0.2–0.5 | 1.25 | ~4.0 | 0.31 |
| same | 0.39 | 0.65–1.48 s, friction 1.5 | 5.6–6.6 | 17.2 | 0.33–0.38 |
| Speedy, stock CAR5 | ~0.01 | ramp inside the window | as modelled without it | | ~1 |

Port (`VehicleSim::psiStep`, physref `wheelie_factor`, marked `shortcut: measured`): traction × max(0.38,
1 − 0.62·L/0.1). The 0.1 is fitted on H.P. (L 0.064: 19.58 without the factor, 19.68 with it, original 19.72).
That the loss comes from the nose lifting (front wheels off) is [INFERENCE].

### Coasting above the wheel speed (measured; mechanism UNKNOWN)

With the torque off (shift timer, released throttle) the original's car brakes at about the traction rate while
its speed is above **10.44**: Rocco 13.03 → 10.44 in 0.2 s (then flat until the torque returns), 21.43 → 19.35
in the 0.125 s 4th→5th shift (`ai60/fast_rocco1`). Below it the shift costs only the ~0.33 u/s wheel spin-down
(stock car, every shift below 10.4). The wheels cannot follow the car above ~11.4 u/s (the anomaly clamp,
§Traction), which fits [INFERENCE]. Port: `psiStep` brakes at aMax down to kCoastFloor when the torque is off,
marked `shortcut: measured`.

### Wheel-spin speed limit (measured; mechanism UNKNOWN)

The clamped wheel surface speed is ω·r = 93.31 · 0.1225 = **11.43** units/s. Slow cars in the original
accelerate past it at full traction, but a little later fall back to a torque-dependent level and stay there
while the torque is on:

| car (60 fps, WineRef) | jeep torque/wheel | falls at (jeep+0x4c) | settles at | source |
|---|---|---|---|---|
| player stock CAR5 (maxSpd 0.05) | 2.50 | 13.33 (t 21.5 s, 5th) | 11.43–11.5, damped ±0.6 | `timed60`, `wheels60` |
| AI Speedy (21.60, modValue 0.020) | 2.20 | 13.10 (t 18.0 s, 5th) | 11.43 | `ai60/speedy1` |
| AI H.P. (19.60, modValue 0.127) | 3.27 | 14.65 (t 15.4 s, 5th), slow decline | 13.50 | `ai60/hp1` |
| Quick Race modded car (maxSpd ≈ 0.49) | ≈ 6.9 | none (22.7 at the finish) | — | `quick60/run1` |

The fall is sharp for the stock car (13.33 → 10.69 in 0.3 s, peak −37 u/s², vertical and lateral body
velocity ±0.04) and happens at the same speed in runs whose position differs, so it is not a track feature
(the road mesh is flat). The 11.43 level is the IVP clamp exactly (binary-backed); the trigger and the
torque dependence are only measured. Port (`VehicleSim::speedLimit`, physref `speed_limit`, marked
`shortcut: measured`): limit = 11.43 + 2.69·max(0, torque − 2.5); once the speed after a PSI reaches
limit + 1.6 the car relaxes to the limit at the traction rate and stays there until the torque is cut
(shift, release). Player and AI use the same code. With it: stock timed run 23.37 (original 23.30), Speedy 22.87
(22.88), H.P. 19.58 (19.72); cars with torque ≥ ~6 never reach it within a race.
* Before the first launch all four driven wheels use the mean of front/rear friction (1.65).
* Hand brake (`activate_hand_brake`, locked wheels): decelerate at the same traction limit to 0.
* Coasting (no torque): speed is held; only the cap (−1 unit/s²) pulls it down. Measured: when the torque
  is cut for a shift the original's speed falls ~0.33 within ~6 frames (to ~cap − 0.08: the spinning wheels
  are pulled down to rolling speed) and then only ~0.02 u/s². Not modelled (≈0.01 s of ET per race).
* Ground material friction and IVP's friction combination rule are **UNKNOWN**; 1.0 and a product
  are assumed (the level physics objects carry elasticity 0.1, levels.md).
* Other jeep properties (suspension springs 0x174/0x178 = 100, 0x188…, stabiliser and so on) are
  listed in `fill_in_vehicle_properties`. They are cosmetic on a flat strip.

### Steering and lateral motion

* Keys 0x13/0x14 call `cpVehiclePhysics::steer (0x468d60)(±x)` with `0xc0 = 2.5`; only the **sign** of x is used:
  an opposite steer value is zeroed, then `steer += sign·dt·0.5·(2.5 − |steer|)`, clamp ±2.5, `0xac = 1`.
  (The growing key-hold values at g_SteerKeyRampLeft 0x4896e0/e8 only feed the sign.) The analog (joystick) path `Input_ReadAnalogSteering` (0x420fe0)
  also calls it with a signed value.
* The AI never steers. Steering applies the IVP wheel angle `steer·−0.25` rad.
* Port (APPROX): kinematic bicycle, wheelbase 1.2 (props+0xa4), yaw rate limited by the traction limit.
  Heading is not self-centring, as with IVP: a tap of steer leaves the car on a diagonal until
  counter-steered. Positive steer (left key) moves the car to +lateral (left).
* Lane rule (player only): race.md §7. The sign of the plane normal relative to the other lane is
  **UNKNOWN**; the port treats + lateral as the plane's positive side.

### Opponent contact (`Physics_CarCornersHitBox` (0x46b7e0) / `Physics_PointInCarBox` (0x46b690))

* Player update tail, when an AI exists: the 4 corners of one car (±0.9·0.5 lateral, ±1.55·0.5 along the
  heading, in x/z) are tested against the other car's box (|lateral| ≤ 0.45 k_CarHalfWidth [0x47a008], |forward| ≤ 0.775
  k_CarHalfLength [0x47a000]), both ways. On a new contact `Race_OnPlayerHitOpponent` (0x46bd70): AI `+0x2d8 = 1` (the AI brain then releases,
  brakes and drops to neutral for good) and, after green, `Race_EndRace (0x423080)(race, 3)` (DQ, damage bill).
  Port: `physics::carsTouch(a, b)`.

## 7. Drivers

### Player (`Race_UpdatePlayerInput` (0x4214f0))

Key ids are indices into the binding table at g_GameOptions 0x4a01d0 (race.md §5). Order inside one frame:

1. Accelerate (0x12): held → `throttle(+0x220)`; first such frame in gear with Brake up → launch peel
   (`0x1b0 = 1`; extra smoke when hp ≥ 0.9f). Released (or finished) → `release`.
2. Shift up (0x1b, edge): `cpVehiclePhysics::shiftUp` (0x469160); before green without Brake → jump start (`Race_EndRace (0x423080)(4)`).
3. Shift down (0x1c, edge): after green only.
4. Brake (0x16): up, not finished, and (green or in gear) → brake lights off; before green in gear → jump
   start. Otherwise hand brake (and gear = −1 once finished).
5. Steer left/right (0x13/0x14). 6. Boost (0x1f, edge): after green, has nitro, not active, burn < 2.0.

Port: `physics::playerInput(car, PlayerKeys, started)` (sets `EvJumpStart`).

### AI (`cpAiVehicle` cpAiVehicle::brain (0x401dc0))

* Finished, race over or hit by the player: release, hand brake, gear = −1.
* Otherwise throttle(1.0) every frame. Before green: hand brake, return. The AI waits **in neutral**
  revving against the limiter.
* At green: the first frame with gear ≥ 0 launches if the free-rev rpm > 20; `launched = 1` either way.
* `m_time ≥ 10`: nitro when gear > 1 (and race type 5 or location > 1); shift up when tach > **78**. From
  neutral this "tach" is the free-rev rpm (≈ 98), so the AI selects 1st on the green frame and launches on
  the next.
* `m_time < 10` ("sooper car"): shift up if gear < 1; nitro in 5th; shift up when
  tach > clamp(ftol(95 − (10 − m_time)·30), 65, 95) (**RESOLVED**, 0x402190..0x4021d6, m_time float32;
  9.5 → 80, 9.0 → 65, 9.9 → 91).

Port: `physics::aiDrive(car, started, raceOver, nitroAllowed)`, `physics::aiShiftThreshold(t)`.

### Nitro (`Car_UpdateNitro` (0x46a610))

* Active (`0x184`) for 2.0 s. Cap rate ×2.1. Free-rev rpm += dt·`0x198`.
* `this+400 = (car record nitro level short != 0)`: has nitrous.
* At the end the double burn time `0x188` is set to 2.0 (the "0x18c = 0x40000000" store is its high
  dword), so it is **one shot per race** until the race reset (`Car_ResetNitro` (0x46a560)).
* `0x198` (rpm rate): player = nitro level × 10 (`cpJeep::init` (0x4293d0)), AI = 10 or (location − 1)·10
  (`cpAiVehicle::assemble` (0x401370)) (race.md §11).

## 8. Timing, ET and MPH

* Frame dt (`Race_UpdateFrame` (0x41d3a0)): `game+600` = wall-clock delta.
  * Clamped to **0.1 s**.
  * ×0.2 in slow-motion (`game+0x30`).
  * ×`game+0x128` in replay.
* **The original is frame-coupled (RESOLVED).** All game logic integrates per rendered frame with the
  variable dt, and IVP `simulate_until(+0x2c0)` is fed the same accumulated frame time each frame. There
  is no frame limiter (no Sleep import; QueryPerformanceCounter/timeGetTime only) and cpD3D8 leaves the
  D3D8 present interval at its default (vsync), so the typical 2003 rate is the monitor refresh, 60 Hz.
  **IVP steps at a fixed PSI of 1/66 s (RESOLVED).** The environment ctor pushes the double
  0x3f8f07c1f07c1f08 (= 1/66) into `set_delta_PSI_time` (0x1001e4a0, called at 0x1001e01a; it stores PSI at
  env+0xc0 and 1/PSI at env+0xc8). `simulate_until` runs every PSI whose time has been reached, so at 60 fps
  a frame normally runs one PSI and every 10th frame runs two. The WineRef memlog shows exactly this: at
  60 fps the jeep speed overshoots the cap by a·PSI ≈ 0.26 (0.25 + the cap's own growth) on 9 frames and by
  twice that on every 10th; at ~1200 fps the speed changes only every ~15 ms.
* **Port:** fixed **60 Hz** game step (`physics::kSimDt`), independent of the render rate (the race layer
  runs it from `platform::FixedStepLoop`); inside `beginFrame` the point mass advances in IVP PSIs of 1/66 s
  (`physics::kPsi`) with the same accumulator as `simulate_until`. physref with PSI substeps: the same AI cars
  run 0.1–0.9 s quicker at 30 fps and 0.01–0.4 s slower at 120 fps than at 60 (the clamp-then-integrate
  overshoot, §10b).
* Race clock `game+0x278 += dt` each frame. ET = `game+0x278 − game+0x268` (green time).
  Green fires in the HUD tree before the physics step of the same frame (race.md §4); port `RaceClock`.
* The race ends when the car's contact list contains `FINISH` (string s_FINISH 0x4881f8). The trigger test
  `cpLevelEntity::calcTriggerCollision(pos, pos, clock·30, entity)` is a **point** test of the body centre
  (the third argument is the level time in 30 fps frames, not a radius), so ET is taken on the first frame
  the centre is past the finish clip plane. `VOID` means off track.
* Timeout 30 s after green (race.md §6).
* ET is recorded via `Car_RecordBestET` (0x408020) (best ET at record+0x50; the default is 90.0; asserts t > 6.0).
* There is **no 60 ft / 330 ft** computation anywhere. The game shows only ET and MPH.
* Speedometer (HUD `Hud_Update` (0x426dc0)): raw = |jeep+0x4c|·3.33; smoothing and `×1.8` per race.md §8.
  So trap MPH ≈ 5.994·max|v|.

## 9. Validation (physref)

Commands:
* `python3 tools/physref/physref.py` — AI cars generated from their time via getModValue (60 Hz).
* `python3 tools/physref/physref.py --golden tests/data/re/physics_golden.json` — per-tick traces of nine
  configs (four AI classes, stock CAR5 with the drive.py twin and with the timed twin on the Test Track, sooper AI with nitro, AI with nitro, scripted player with a missed shift, bog,
  nitro and steering) that `tests/unit/physics_golden.cpp` compares against the C++ port (1e-6).
* `python3 tools/physref/physref.py --selftest`.

| target t (table) | ET | trap |
|---|---|---|
| 21.95 (mods 0) | 23.42 | 78.2 |
| 18.06 (0.2) | 17.92 | 102.3 |
| 13.53 (0.5) | 13.63 | 139.7 |
| 10.99 (0.8) | 11.17 | 168.9 |
| 9.10 (1.0) | 8.98 | 188.3 |
| Class A 17 / B 15 / C 13 / D 10 | 16.70 / 14.97 / 13.10 / 10.10 | |

* Every getModValue checkpoint is within 0.35 s of its table time (fast ones within 0.2 s) except the slowest
  (21.95 → 23.42), which the wheel-spin speed limit slows as it does Speedy in the original
  (`PhysicsCalibration`: ±0.6 s, +1.6 s for the slowest). Before the launch-wheelie and coasting rules (§6) the
  fast end ran 0.8 s under the table (9.1 → 8.25).

### Comparison with Wine reference runs (WineRef, `tests/data/re/reference_runs.json` `fps_runs`)

Car01 stock (all part mods 0 → physref `--mods 0 0 0 0 0 0 0`), Test Track (157.480 units, same length
class as TRACK_DRAG_01), player shifting at 6000 rpm:

| | original (Wine) | physref (AI, 60 Hz) |
|---|---|---|
| ET, fps capped 60 | 24.00 (24.08) | 22.58 |
| ET, fps capped 30 | 25.01 / 24.41 | — |
| ET, uncapped ~1200 fps | 27.2–28.3 | — |
| top / trap speed | ~85 mph | 84.9 mph |
| upshift times after green (60 fps) | 3.50 / 9.80 / 14.53 / 20.33 | 4.23 / 8.48 / 11.73 / 15.98 (AI at tach 78 %) |

* Trap speed matches (confirms the cap formula, gear base speeds and the 5.994 mph factor).
* ET is ~1.4 s shorter in physref; part is the different shift script (WineRef shifts later in 3rd/4th),
  the rest is the APPROX traction/coast model. Re-run physref with the same shift times before tuning.
* The original is **frame-rate dependent**: 30 vs 60 fps lie within run-to-run spread (~0.6 s), but at
  ~1200 fps ET grows by ~3.5 s with the same top speed. Consistent with per-call tach steps / per-frame
  `cap -= dt` and IVP sub-stepping; the port should run its logic at a fixed 60 Hz.
* Tach rise in 1st gear (pixel-read, uncapped) ≈ 3440 rpm/s.

### Per-frame memory log (WineRef memlog, `analysis/reference/runs/{mem60,mem0}/memlog_race.csv`)

Same stock car (mods 0), player, t = 0 at 1st-gear engage (green). Checks against this doc:

* **Peel VERIFIED.** The car does not move until t ≈ 1.20 s (1.183 s uncapped) = 0.4·(3 − 2·0 − 0) s of
  zero grip; jeep+0x48 = 100·t at both frame rates. dz at 1.5/2.0/2.5/3.0 s = 0.105/0.860/2.070/3.291
  (use this to fit ground friction, §11.2).
* **Tach step VERIFIED for the player:** `0x2e0` is written twice per frame, +0.0041667 (= 0.25·dt) each,
  so 1st-gear tach rises 0.5/s at 60 fps (0.1 at green → 0.95 at 3.0 s).
* **Cap at green** = gearMax(0) already (2.3475): the cap grew during the pre-stage rev, as modelled.
* **Cap overshoot:** at 60 fps the speed exceeds cap 0x180 by ~0.25 (2.61 vs 2.363, 5.08 vs 4.83,
  7.17 vs 6.93, 10.31 vs 10.08); uncapped it sits on the cap (2.3474953). The clamp in `update_actions`
  runs once per frame and IVP then integrates a full frame of traction acceleration on top. Max speed is
  13.53 (60 fps) vs 11.10 (uncapped). The port must reproduce this: clamp, **then** integrate dt.
* Upshifts (60 fps) 3.00 / 8.65 / 13.10 / 18.60 s; finish (z = 157.48) at 23.29 s, HUD ET 23.60;
  uncapped 26.19 s / HUD 27.43. The HUD ET includes ~0.3 s (60 fps) to ~1.2 s (uncapped) before 1st-gear
  engage, i.e. the race clock starts at the green light, not at gear engagement.

## 10. Port API (`src/physics`, `hr_physics`)

* `physics/stats.h`: `Mods`, `modsFromParts`, `modValue` (getModValue (0x419170)), `parseCarStats`/`grabCarStats`.
* `physics/vehicle.h`: `VehicleSim` (`beginFrame(dt)` = IVP step, driver actions, `update(started,
  raceOver, laneLimits)` = Car_Update (0x469930); outputs speed, mph, distance, lateral, heading, gear, rpm, tach,
  cap, wheel spin, pitch, event bits), `aiDrive`, `playerInput`, `laneLimits`, `carsTouch`, `RaceClock`.
* `tests/unit/physics_test_util.h` holds the C++ twin of physref's `drag_run` (frame order reference).

## 10b. Comparison with the original (WineRef, `tests/data/re/reference_runs.json`)

`python3 tools/physref/physref.py --wineref`; C++ test `PhysicsReference.StockCarMatchesCappedWineRuns`.

**The harness is part of the measurement.** `drive.py` acts on 30 fps capture frames that reach it late:
every decision (shift into 1st at green, each upshift at needle 60 ≈ tach 85.7 %) is executed D seconds
after the game state it saw. D is visible in each run's `drive.json` as the delay between the first shift
and the needle dropping to the 1st-gear floor (7 = tach 10 %), and it varies per run: 0.33–1.1 s. During D
the car keeps revving (tach climbs to ~98 %), so each gear is held D longer: ET grows ~1.3 s per second of D
at 60 Hz (~2.9 s at 1200 Hz). Physref's `DrivePy` / the C++ test twin reproduce this.

| run | game fps | D (s) | measured ET | port (60 Hz) | model at the run's fps |
|---|---|---|---|---|---|
| fps60 | 60 | 0.61 | 24.00 | **24.57** | 24.57 |
| fps30 | 30 | 1.05 | 25.01 | **25.65** | 24.80 |
| fps30b | 30 | 0.78 | 24.41 | **24.98** | 24.13 |
| st02 | ~1200 | 0.33 | 25.41 | 23.82 | 24.88 |
| st03 | ~1200 | 1.05 | 27.42 | 25.65 | 26.80 |
| st05 | ~1200 | 0.75 | 27.63 | 24.92 | 25.97 |
| unc2 | ~1200 | 1.04 | 28.23 | 25.65 | 26.77 |

* The 60 Hz port is 0.57–0.64 s slower than the three capped drive.py runs; with exact (timed) inputs it is
  within 0.07 s (below), so the drive.py latency estimate is the larger error; the needle trace of fps60 overlays the port's within ~3 dial units (1st gear exactly: 1.18 s of
  zero-grip floor, then the 0.5/s two-call tach rise).
* **Run-to-run spread** (same car 27.63 vs 28.25; two Car14 cars 25.41 vs 27.42): harness latency D, not
  the car. Stock cars are identical (§2) and the vehicle code has no randomness (breakdown rolls are off on
  the Test Track, race type 1).
* **Frame-rate dependence**, from the binary: everything in cpVehiclePhysics is dt-scaled (frame dt from
  QueryPerformanceCounter, accurate), except the structure *clamp then integrate*: `update_actions` clamps
  the velocity to the cap once per frame, then IVP accelerates the car (traction-limited, ≈17 u/s² after the
  peel) for the whole next frame and moves it with that velocity. The car therefore travels at about
  cap + a·dt, and the tach reads that speed: higher frame rates are slower. In the model this accounts for
  +1.7 s at 1200 vs 60 Hz; with each run's D the 1200 Hz model is within 0.3–1.4 s of the uncapped runs.
  The integration itself runs in fixed 1/66 s PSIs (§8), so the overshoot is a·PSI·(PSIs in the frame):
  at 30 fps a frame runs 2–3 PSIs and the overshoot doubles. The model at 30 Hz is still ~0.7 s faster
  than the 30 fps runs: the remaining frame-rate dependence is not fully explained (30 fps runs are only
  drive.py runs, whose latency D is the larger uncertainty). The port runs the game step at a fixed 60 Hz (`kSimDt`) with PSI substeps.
* The earlier gear-2–4 residual (needle ahead by ~3 dial units) was the drive.py latency model, not the car:
  with timed upshifts (below) the port's shift frames, cap and tach match the original exactly.

### Timed 60 fps runs with the original's live memory (WineRef `analysis/reference/runs/{timed60,wheels60}`)

wkey `timed` holds W, shifts into 1st on the green frame and taps E on the frame after the game clock
reached 3.0 / 8.6 / 13.1 / 18.6 s; memlog records gear, cap (+0x180), tach (+0x2e0), jeep+0x4c and the
wheel/body cores every frame. Seven runs are deterministic: **ET 23.30 s every time** (top 82.8–83.4 mph).
Physref `Timed` / C++ `test::Timed` twin it; `PhysicsReference.TimedStockCarTracksOriginalMemory`
(`tests/data/re/physics_timed60_ref.json`, 85 sampled frames to 21.4 s) checks it.

* Port vs original to 21.4 s: shift frames identical (3.0167/8.6167/13.1167/18.6167), gear identical,
  cap within 0.035, tach within 0.04, speed within 0.05 except the peel ramp (port up to 0.17 u/s ahead
  at 1.5–1.8 s; the port is ~0.13 units ahead after the launch and ~0.6 units at 17 s).
* At t ≈ 21.5 s the original's stock car falls back to the wheel-spin speed limit (§6). With the measured
  rule the port does the same 0.5 s earlier (it triggers on a 2-PSI frame) and ends at **23.37** vs 23.30
  (without the rule 22.97); trap 78.3 mph (original HUD 82.8–83.4; the HUD smoothing is not modelled here).
* The drive.py comparison above now reads +0.57/+0.64/+0.57 s (fps60/fps30/fps30b): with exact inputs the
  port is within 0.07 s, so the needle-drop estimate of D overstates the harness latency by ~0.4 s.

### AI opponents at 60 fps (WineRef `ai60`, `reference_runs.json` `ai_runs`; opponent ET from g_OpponentET 0x4a07cc)

| opponent (T) | original | port before the wheelie/coast rules | port |
|---|---|---|---|
| Speedy (21.60), Country Road | 22.883 (2 runs) | 22.87 | **22.883** |
| H.P. (19.60), Country Road | 19.717 | 19.58 | **19.683** |
| sub-12 qualifier (target 11.0; T ≈ 11.09 from its 6.1518 1st-gear cap) | 11.15 (z crossing) | 10.92 | **11.117** |
| Rocco (8.90), Lakefront | 8.733 (double shift) | 8.03 | **8.850** |
| King (8.80), Lakefront | 8.867 (single shift; 3.583/4.433/5.55) | 8.03 | **8.850** (3.567/4.433/5.600) |
| sub-12 stage 3 (target 9.0) | 8.700 (double shift) | ~8.0 | **8.850** |

C++ test `PhysicsReference.AiOpponentsMatchOriginal` reads all seven `ai_runs`: ±0.1 s (one frame plus PSI
phase), ±0.2 s for mods-1 cars. For those the sooper threshold is 65 and right after the 2nd→3rd shift the tach
reads 0.6583 − one 0.5/s step ≈ 0.6500, so frame-time jitter decides whether the AI shifts again in the next
frame (Rocco and stage 3 did, the King did not; the same car ran 8.867 vs 8.733). The port, at exactly 1/60 s
with a float tach, shifts once. Rocco's trace: launch 7.2 u/s² until 1.55 s, then full grip to the 2nd-gear cap;
speed 13.03 → 10.44 during the double shift and 21.43 → 19.35 during the 4th→5th shift; top 31.0. The earlier
uncapped references (cr01 Speedy 23.55, qr01 19.17) are ~1200 fps runs, not comparable with the 60 Hz port.
Car bodies have no effect (`body_runs`: CAR5 and cheat cars C/D with the same parts, 23.22–23.35).

## 11. Remaining unknowns, to measure with the Wine reference harness

Resolved here: tach calls per frame (§5), car+0x78/0x80/0x88 (§2), supercar AI threshold (§7), launch
nudge (§6), frame coupling (§8), nitro reload (§7), trigger test (§8), IVP PSI 1/66 s (§8), wheel spin at
the IVP anomaly limit (§6).

1. **Wheel-spin speed limit** (§6): only the 11.43 level is binary-backed; the trigger (+1.6) and the
   torque slope (2.69, fitted on H.P. alone) are measured. Needed: memlog of more AI racers (different
   maxSpd/torque) and of the body orientation and wheel contacts around the fall.
2. **Ground friction and IVP friction combination.** Measure the launch: time to 1 unit and to 10
   units for a stock car and for a car with wTrac = sTrac = 1 (no peel).
3. **Launch wheelie and coasting above the wheel speed** (§6): one fast racer measured (Rocco, mods 1). Whether
   the 7.2 u/s² depends on L or on the car body (wheel positions) and why the coast floor is 10.44 is open.
   The wheelie share's L dependence (0.1) is fitted on H.P. alone. Body has no measurable effect (`body60`).
4. Wheelbase / IVP lateral tyre model for steering (port uses a kinematic bicycle, wheelbase 1.2).
5. Wear/damage. No physics read of durability or damage was found: part blow-ups only stop the car
   (breakdown = hand brake every frame, `Physics_UpdateBrokenDown` (0x46bdf0)). Whether part damage lowers the summed mods
   (cpCarStats getters) is GameRE scope; verify a damaged car does not race slower.
6. Exact trap smoothing term at HUD `+0xb8/+0xc0` (HUD scope).
7. Lane-plane sign relative to the opponent lane (race.md §7).
