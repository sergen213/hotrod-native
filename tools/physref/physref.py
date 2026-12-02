#!/usr/bin/env python3
"""Reference model of Hot Rod: American Street Drag drag-race vehicle physics.

Mirrors the decoded HotRod.exe cpVehiclePhysics (0x467df0..0x46c100), cpAiVehicle brain (cpAiVehicle::brain (0x401dc0))
and player input (Race_UpdatePlayerInput (0x4214f0)) logic, plus the cpPhyJeep hooks it drives. The IVP rigid-body step is
replaced by a traction-limited point mass (APPROX in docs/re/physics.md). The C++ port (src/physics) is
a line-by-line twin of this file; tests/unit/physics_golden.cpp compares both per tick.

Per frame order (Race_UpdateFrame (0x41d3a0)): race clock += dt, countdown/green, physics integrate (IVP simulate_until),
finish trigger, player input, player update (Car_Update (0x469930)), AI brain + update (cpAiVehicle::update (0x401340)).

usage:
  physref.py                       # every class + every getModValue checkpoint (AI cars)
  physref.py --time 13.0           # AI car generated for target time (Race_SetCarRecordTimeAndMods (0x418fb0))
  physref.py --mods MS HP GL GH WT ST CL [--time T]
  physref.py --parts P_BlockK.ini P_TiresE.ini ...   (player-built mods, driven by the AI brain)
  physref.py --golden tests/data/re/physics_golden.json   # per-tick traces for the C++ golden test
  physref.py --wineref             # stock CAR5 on the Test Track vs tests/data/re/reference_runs.json
  options: --dt 0.0166667  --trace  --json out.json  --selftest
"""
import argparse, json, math, os, struct

ROD = os.path.join(os.path.dirname(__file__), "../../_orig/rod")

# --- HotRod.exe constants ----------------------------------------------------------
GEAR_SPD = [3.0, 7.0, 10.0, 14.0, 20.0]          # Car_LoadAccelTable (0x4698b0) writes this+0x16c..0x17c
NEUTRAL_MAXSPD = 10000.0                          # Car_GetGearTopSpeed (0x469810), gear -1 (k_NeutralMaxSpeed (0x479fb8))
FINISH_DIST = 157.087                             # TRACK_DRAG_01 spawn z -> finish clip plane (LevelRE)
TEST_TRACK_DIST = 157.480                         # TRACK_TEST_00 (Test Track, WineRef reference runs)
STOCK_MODS = [0.05, 0.0, 0.0, 0.0, 0.0, 0.05, 0.1]  # level-1 lot car: part 0 of every Needed slot (Car_BuildRandomParts (0x407cc0))
MPH_PER_UNIT = 3.33 * 1.8                         # Hud_Update+0x6a2 0x427462 (k_SpeedoVelocityScale (0x4797e0)) * Hud_Update+0x8b9 0x427679 (k_SpeedoDisplayScale (0x4797d8))
MOD_TABLE = [(21.95, 0.0), (20.16, 0.1), (18.06, 0.2), (16.31, 0.3), (14.49, 0.4), (13.53, 0.5),
             (12.65, 0.6), (11.84, 0.7), (10.99, 0.8), (10.42, 0.9), (10.0, 0.95), (9.1, 1.0)]
CLASS_TIMES = {"CLASS_A": 17.0, "CLASS_B": 15.0, "CLASS_C": 13.0, "CLASS_D": 10.0}  # cfg/Cars.ini
CARSTATS_TIMES = (17.0, 15.0, 13.0, 10.0, 7.0)    # cpVehicleStats::load (0x46c460) 0x46c5d1..0x46c5ed
BOG_K20 = 0.004000000189989805                    # k_BogK20 [0x479fe0] f32 0.004
BOG_K30 = 0.008333333767950535                    # k_BogK30 [0x479fd8] f32 1/120
NITRO_TIME = 2.0                                  # k_NitroTime2 [0x477288]
PEEL_TIME = 2.5                                   # k_PeelTime [0x4797b8] Physics_UpdatePeelOut (0x46acc0)
STEER_MAX = 2.5                                   # this+0xc0 = 0x40200000
COUNTDOWN = 7.0                                   # Race_Reset (0x4238e0)
RACE_TIMEOUT = 30.0                               # k_RaceTimeout30 [0x477270]

# --- CinePhysics (cpPhyJeep::fill_in_vehicle_properties 0x1000dc60) --------------------
G = 9.81                      # cpPhyEnvironment::postLoad 0x10007910
# Wheel-spin speed limit. Wheels spin at IVP's anomaly clamp: |w| > (pi/2)/PSI (IVP_Anomaly_Limits 0x1003a530,
# check 0x1003d857) is rescaled to 0.9x (handler 0x1003a670) = 93.31 rad/s, i.e. a tyre surface speed of 11.43.
# shortcut: measured, mechanism unknown (docs/re/physics.md section 6): the car cannot hold speeds far above a
# torque-dependent limit; above limit + LIMIT_TRIGGER it falls back to the limit (WineRef timed60/wheels60/ai60).
LIMIT_SLOPE = 2.69            # measured: H.P. (torque 3.27) settles at 13.50, stock (2.5) and Speedy (2.2) at 11.43
LIMIT_TORQUE0 = 2.5
LIMIT_TRIGGER = 1.6           # measured: stock falls at 13.33, Speedy at 13.10, H.P. turns at 14.65
# Torque off (shift timer, throttle released) above the wheels' reach: the car brakes at the traction rate down to
# COAST_FLOOR. shortcut: measured, mechanism unknown (physics.md section 6 "Coasting above the wheel speed"):
# WineRef ai60/fast_rocco1 13.03 -> 10.44 (double shift), 21.43 -> 19.35 (0.125 s shift); stock shifts below it.
COAST_FLOOR = 10.44
# Launch wheelie: while the binary's nudge window is open (peel flag, 0x1a8 < 1.5 s after launch, gear < 2,
# Car_Update+0x877 0x46a1a7) the traction is scaled by a factor falling linearly with the nudge pitch L from 1 (L = 0) to
# WHEELIE_FACTOR (L >= WHEELIE_L_FULL). shortcut: measured, mechanism unknown (physics.md
# section 6 "Launch wheelie"): fast_rocco1 7.2 u/s^2 at friction 1.65, fast_drag_q11 ~1.25 in the peel ramp and
# ~6.3 after it, i.e. ~0.38 of the traction (WineRef ai60).
WHEELIE_FACTOR = 0.38
WHEELIE_L_FULL = 0.1            # fitted: H.P. (L 0.06), q11 (0.39), Rocco/King (0.5), Speedy/stock (~0.01)
PSI = 1.0 / 66.0              # IVP delta_PSI_time: double 0x3f8f07c1f07c1f08 pushed at 0x1001e00f (set_delta_PSI_time
                              # 0x1001e4a0); WineRef timed60 memlog: a 2-PSI frame every 10 frames at 60 fps
BODY_MASS = 1.0               # props+0x7c
WHEEL_MASS = 0.2              # props+0xd4/0xd8 (x4)
EXTRA_GRAVITY = 0.3           # props+0xc4
WHEEL_RADIUS = 0.1225         # props+0xd0
FRICTION_FRONT0 = 1.5         # props+0x160
FRICTION_REAR0 = 1.8          # props+0x164
FRICTION_LAUNCHED = 1.5       # update_actions: both axle materials after the peel ramp
GROUND_FRICTION = 1.0         # APPROX: level material friction unknown, product rule assumed
WHEELBASE = 1.2               # APPROX: props+0xa4; jeep wheel layout not decoded
HALF_WIDTH = 0.45             # Physics_PointInCarBox (0x46b690) k_CarHalfWidth [0x47a008] (Physics_CarCornersHitBox (0x46b7e0): 0.9 * 0.5)
HALF_LENGTH = 0.775           # Physics_PointInCarBox (0x46b690) k_CarHalfLength [0x47a000] (Physics_CarCornersHitBox (0x46b7e0): 1.55 * 0.5)
PITCH_INERTIA = BODY_MASS * (1.55 ** 2 + 0.5 ** 2) / 12.0   # APPROX box
PITCH_STIFFNESS = 72.0        # APPROX: 2 axles x spring 100 (props+0x174) x arm 0.6^2
PITCH_DAMPING = 4.0           # APPROX: ~half critical
TOTAL_MASS = BODY_MASS + 4 * WHEEL_MASS
G_EFF = (TOTAL_MASS + BODY_MASS * EXTRA_GRAVITY) * G / TOTAL_MASS


def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def clamp(x, lo, hi):
    return lo if x < lo else (hi if x > hi else x)


def mod_value(t):
    """0x419170 getModValue(time) -> mod level in [0,1]."""
    if t >= 21.95:
        return 0.0
    if t <= 9.1:
        return 1.0
    for i in range(1, len(MOD_TABLE)):
        t1, m1 = MOD_TABLE[i]
        if t1 < t:
            t0, m0 = MOD_TABLE[i - 1]
            return m1 - (m1 - m0) * ((t - t1) / (t0 - t1))
    return 1.0


def read_part(path):
    keys = {"PART_SPD": 0, "PART_HP": 1, "PART_GL": 2, "PART_GH": 3, "PART_WTRAC": 4, "PART_STRAC": 5, "PART_CLUTCH": 6}
    v = [0.0] * 7
    with open(path, encoding="latin-1") as f:
        for line in f:
            tok = line.split()
            if len(tok) >= 2 and tok[0] in keys:
                v[keys[tok[0]]] = float(tok[1])
    return v


def find_part(name):
    for sub in ("engine", "chassis", "body"):
        p = os.path.join(ROD, "cfg", sub, name)
        if os.path.exists(p):
            return p
    raise SystemExit(f"part not found: {name}")


def player_record_time(hp):
    """Car_BuildRaceCarRecord (0x408b20) stores cpCarStats::getGarageHorsepower (0x406360) = 700*hp + 180 (garage horsepower) at record +0, which the race reads as
    the player's 'quarter time' (g_PlayerCarQuarterTime 0x4a06d8) for grabCarStats -> always clamped to 17 (CLASS_A accel row)."""
    return 700.0 * hp + 180.0


def mods_from_parts(names, tweaks=(0.0, 0.0, 0.0), engine_complete=True):
    """cpCarStats getters 0x406380..0x406b30. tweaks = (tire car+0x78, mix car+0x80, shock car+0x88)."""
    s = [0.0] * 7
    for n in names:
        for i, x in enumerate(read_part(find_part(n))):
            s[i] += x
    s[1] = s[1] * (1 + 0.1 * tweaks[1]) if engine_complete else 0.0
    s[4] *= 1 + 0.1 * tweaks[0]
    s[5] *= 1 + 0.1 * tweaks[2]
    return [clamp(x, 0.0, 1.0) for x in s]


def load_carstats():
    """cfg/carstats.ini via cpVehicleStats::load (0x46c460): accel[6] per class row (Gear0..5)."""
    rows = []
    with open(os.path.join(ROD, "cfg", "carstats.ini"), encoding="latin-1") as f:
        for line in f:
            tok = line.split("//")[0].split()
            if len(tok) >= 12 and tok[0].startswith("CLASS_"):
                n = [float(x) for x in tok[1:12]]
                rows.append([n[0], n[2], n[4], n[6], n[8], n[10]])
    return rows


def grab_car_stats(rows, t):
    """0x46c630 grabCarStats: clamp t to [7,17], interpolate rows."""
    t = clamp(t, 7.0, 17.0)
    i = next((k for k in range(5) if CARSTATS_TIMES[k] <= t), 5)
    if i == 0:
        return list(rows[0])
    f = (CARSTATS_TIMES[i - 1] - t) / (CARSTATS_TIMES[i - 1] - CARSTATS_TIMES[i])
    return [x + (y - x) * f for x, y in zip(rows[i - 1], rows[i])]


class Vehicle:
    """cpVehicle state; field comments give the original offsets."""

    def __init__(self, mods, accel, quarter_time, player=False, has_nitro=False, nitro_rate=0.0):
        # the original stores mods / accel / m_time as float32 (C++ twin: float fields, double maths)
        self.ms, self.hp, self.gl, self.gh, self.wt, self.st, self.cl = [clamp(f32(m), 0.0, 1.0) for m in mods]
        self.accel = [f32(a) for a in accel]   # this+0x150
        self.time = quarter_time          # car record +0 (m_carData.m_time)
        self.player = player              # this+0x18
        self.has_nitro = has_nitro        # this+400
        self.nitro_rate = nitro_rate      # this+0x198
        self.dt = 0.0
        self.gear = -1                    # this+0x14c
        self.rpm = 0.0                    # this+0x98 (free-rev 0..100)
        self.tach = -1.0                  # this+0x2e0
        self.shift_t = 0.0                # this+0xa0
        self.thr_flag = 0                 # this+0xa8
        self.thr_flag2 = 0                # this+0x380
        self.thr = 0.0                    # this+0xb8
        self.steering = 0                 # this+0xac
        self.steer = 0.0                  # this+0xbc
        self.hb = 0                       # this+0xd8
        self.cap = 0.0                    # this+0x180
        self.nitro_on = 0                 # this+0x184
        self.nitro_t = 0.0                # this+0x188
        self.peel_on = 0                  # this+0x1a0
        self.peel_t = 0.0                 # this+0x1a8
        self.launched = 0                 # this+0x1b0
        self.finished = 0                 # this+0x2dc
        self.hit = 0                      # this+0x2d8
        self.broken = 0                   # this+0x2e4
        self.ev = set()
        # cpPhyJeep
        self.jeep_peel_T = 0.0            # jeep+0x44 / 100
        self.jeep_peel_t = 0.0            # jeep+0x48 / 100
        self.friction = 0.5 * (FRICTION_FRONT0 + FRICTION_REAR0)  # all four wheels driven
        self.torque_on = 0                # jeep+0x58 != 0
        self.jeep_hb = 0
        self.angle = 0.0                  # do_steering angle (rad)
        self.v = 0.0                      # IVP body forward speed
        self.v_obs = 0.0                  # jeep+0x4c: IVP speed read by update_actions before the clamp
        self.psi_acc = 0.0                # IVP time not yet simulated
        self.wheelie = False              # launch nudge window open (measured traction loss, see psi_step)
        self.limited = False              # fell back to the wheel-spin speed limit (measured, see psi_step)
        self.dist = 0.0                   # along the spawn forward axis
        self.lat = 0.0                    # left of the spawn line
        self.heading = 0.0                # yaw, + = left
        self.pitch = 0.0                  # nose up (rad), cosmetic
        self.pitch_rate = 0.0

    # --- cpPhyJeep / IVP substitute ---------------------------------------------
    def begin_frame(self, dt):
        """IVP simulate_until for one frame using the actuators set by the previous update_actions.
        IVP steps at a fixed PSI (1/66 s); a frame runs every PSI whose time has been reached."""
        self.dt = dt
        self.ev = set()
        self.psi_acc += dt
        while self.psi_acc >= PSI:
            self.psi_acc -= PSI
            self.psi_step(PSI)
        acc = -PITCH_STIFFNESS * self.pitch - PITCH_DAMPING * self.pitch_rate
        self.pitch_rate += acc / PITCH_INERTIA * dt
        self.pitch += self.pitch_rate * dt

    def speed_limit(self):
        torque = 12.0 - (1.0 - self.ms) * 10.0          # jeep+0x58 per wheel
        return 0.9 * (math.pi / 2.0) / PSI * WHEEL_RADIUS + LIMIT_SLOPE * max(0.0, torque - LIMIT_TORQUE0)

    def wheelie_factor(self):
        L = (self.hp * 0.75 + self.wt * 0.25 + self.st * 0.25) * 0.4
        return max(WHEELIE_FACTOR, 1.0 - (1.0 - WHEELIE_FACTOR) * L / WHEELIE_L_FULL)

    def psi_step(self, h):
        a_max = self.friction * GROUND_FRICTION * G_EFF
        a_drive = a_max * self.wheelie_factor() if self.wheelie else a_max
        if not self.torque_on:
            self.limited = False                         # wheels drop back to rolling speed
        if self.jeep_hb:
            self.v = max(0.0, self.v - a_max * h)
        elif self.torque_on and self.limited:
            lim = self.speed_limit()
            self.v = max(self.v - a_max * h, lim) if self.v > lim else min(self.v + a_drive * h, lim)
        elif self.torque_on:
            self.v += a_drive * h
            if self.v >= self.speed_limit() + LIMIT_TRIGGER:
                self.limited = True
        elif self.v > COAST_FLOOR:
            self.v = max(COAST_FLOOR, self.v - a_max * h)
        if self.angle != 0.0 and self.v > 0.0:
            yaw = self.v * math.tan(-self.angle) / WHEELBASE   # IVP angle = steer * -0.25; + steer = left
            lim = a_max / self.v
            yaw = clamp(yaw, -lim, lim)
            self.heading += yaw * h
        self.dist += self.v * math.cos(self.heading) * h
        self.lat += self.v * math.sin(self.heading) * h

    def gear_max(self, g):                # Car_GetGearTopSpeed (0x469810)
        if g == -1:
            return NEUTRAL_MAXSPD
        return self.hp * 3.0 + (self.ms * 0.65 + 0.75) * GEAR_SPD[g]

    def tach_call(self, started):         # Car_UpdateTach (0x4695e0), percent
        if self.gear < 0 or not started:
            return self.rpm
        g = self.gear
        lo = 0.0 if g == 0 else self.gear_max(0 if g == 1 else g - 2)
        hi = self.gear_max(g)
        target = clamp(abs((max(abs(self.v_obs), lo) - lo) / (hi - lo)), 0.0, 1.0)
        old = self.tach
        if self.tach < 0.0:
            self.tach = f32(target)
        if target > self.tach:                       # +0x2e0 is a float: every update is rounded
            self.tach = f32(self.tach + self.dt * 0.25)
        elif target < self.tach:
            self.tach = f32(self.tach - self.dt * 0.5)
        d = self.tach - old
        if self.thr_flag2 and -0.03 < d < 0.0:
            self.tach = old
        self.tach = clamp(self.tach, 0.0, 1.0)
        if self.tach < 0.1:
            self.tach = f32(0.1)
        return self.tach * 100.0

    def throttle(self, amount=1.0):       # cpVehiclePhysics::throttle (0x4693d0)
        if self.shift_t > 0.0:
            self.release()
            return
        self.thr_flag = 1 if self.gear >= 0 else 0
        self.thr_flag2 = 1
        self.rpm += self.accel[self.gear + 1] * self.dt * amount
        if self.nitro_on:
            self.rpm += self.dt * self.nitro_rate
        self.rpm = clamp(self.rpm, 0.0, 100.0)
        if self.rpm >= 100.0:
            self.rpm = 98.0

    def release(self):                    # Car_ReleaseThrottle (0x4694d0)
        self.thr_flag2 = 0
        self.thr_flag = 0
        self.rpm -= self.dt * 60.0
        if self.rpm < 0.0:
            self.rpm = 0.01
        if self.shift_t <= 0.0:
            if self.gear < 0:
                if self.rpm < 8.0:
                    self.rpm = 10.5
            else:
                self.rpm = max(self.rpm, abs(self.v_obs) * 100.0 / GEAR_SPD[self.gear])
            self.rpm = clamp(self.rpm, 0.0, 100.0)

    def shift_up(self, started):          # cpVehiclePhysics::shiftUp (0x469160)
        if self.gear > 3:
            return False
        if self.gear >= 0:
            good = True
            t = self.tach_call(started)
            if self.player:
                good = int(t) > 74        # ftol, cmp 0x4a
            k = 0.125 if self.gear == 3 else 0.25
            self.shift_t += (2.0 - self.cl) * k + (0.0 if good else 0.25)
            if not good:
                self.ev.add("missed")
        self.gear += 1
        if self.gear == 0:
            self.rpm *= 0.5
        self.rpm = clamp(self.rpm, 0.0, 100.0)
        self.ev.add("up")
        return True

    def shift_down(self):                 # cpVehiclePhysics::shiftDown (0x469340)
        if self.gear < 0:
            return False
        self.gear -= 1
        self.rpm = 100.0 if self.gear == -1 else abs(self.v_obs) * 100.0 / GEAR_SPD[self.gear]
        self.rpm = clamp(self.rpm, 0.0, 100.0)
        self.ev.add("down")
        return True

    def handbrake(self):                  # cpVehiclePhysics::handbrake (0x468f80)
        self.hb = 1

    def steer_input(self, direction):     # cpVehiclePhysics::steer (0x468d60) (only the sign of the input matters)
        self.steering = 1
        if direction > 0 and self.steer < 0.0:
            self.steer = 0.0
        sgn = 1.0
        if direction < 0:
            sgn = -1.0
            if self.steer > 0.0:
                self.steer = 0.0
        self.steer += sgn * self.dt * 0.5 * (STEER_MAX - abs(self.steer))
        self.steer = clamp(self.steer, -STEER_MAX, STEER_MAX)

    def launch(self):                     # Car_Launch (0x46a7d0) (peel)
        self.peel_t = 0.0
        self.peel_on = 1
        self.jeep_peel_t = 0.0
        self.jeep_peel_T = 3.0 - 2.0 * self.wt - self.st
        self.ev.add("launch")

    def nitro_available(self):
        return self.has_nitro and not self.nitro_on and self.nitro_t < NITRO_TIME

    def activate_nitro(self):             # Car_ActivateNitro (0x46a5a0)
        self.nitro_on = 1
        self.ev.add("nitro")

    def update(self, started, race_over, lane_limits=None):   # Car_Update (0x469930)
        dt = self.dt
        speed = abs(self.v_obs)
        if lane_limits and not race_over and self.player and not self.finished:
            pos, neg = lane_limits        # out-of-lane DQ 0x4699a8..0x469bcc
            if (self.lat > 0.0 and abs(self.lat) > pos) or (self.lat < 0.0 and abs(self.lat) > neg):
                self.handbrake()
                self.ev.add("lane")
        # cpVehiclePhysics::updateShiftTimer (0x468f10)
        if self.shift_t > 0.0:
            self.shift_t -= dt
            if self.shift_t < 0.0:
                self.shift_t = 0.0
        self.thr = -0.75 if (self.thr_flag and self.gear >= 0) else 0.0
        # cpVehiclePhysics::centerSteering (0x468e40)
        if self.steer != 0.0:
            if not self.steering:
                d = dt * 5.0
                self.steer = self.steer - d if self.steer >= 0.0 else self.steer + d
                if abs(self.steer) < 0.2:
                    self.steer = 0.0
            else:
                self.thr *= min(1.0, 1.0 - abs(self.steer) * 0.4 + 0.7)
        # vtable+0x2c: player engine sound cpJeep::updateEngineSound (0x42aee0) reads the tach (AI slot cpAiVehicle::engineSoundNop 0x402270 is empty)
        if self.player:
            self.tach_call(started)
            if self.gear > 3:
                self.tach_call(started)
        # Car_UpdateNitro (0x46a610) nitro burn
        if self.has_nitro and self.nitro_on:
            self.nitro_t += dt
            if self.nitro_t >= NITRO_TIME:
                self.nitro_on = 0
                self.nitro_t = NITRO_TIME     # one shot per race
                self.ev.add("nitro_off")
        # Physics_UpdatePeelOut (0x46acc0) peel timer
        if self.peel_on:
            self.peel_t += dt
            if self.peel_t >= PEEL_TIME:
                self.peel_on = 0
                self.peel_t = 0.0
        # Physics_UpdateBrokenDown (0x46bdf0) broken down: handbrake every frame
        if self.broken:
            self.handbrake()
        # Car_UpdateThrottleValue (0x469880)
        if self.hb or not self.thr_flag:
            self.thr = 0.0
        # speed cap
        gm = self.gear_max(self.gear)
        rate = (self.gl if self.gear < 3 else self.gh) * 0.1 + 0.3 + self.hp
        if self.nitro_on:
            rate *= 2.1
        if self.gear >= 0:
            idx = next((k for k in range(5) if speed <= self.gear_max(k)), 5)
            if self.gear >= 2 and self.player and self.gear > idx:
                if self.tach_call(started) >= 20.0:
                    if self.tach_call(started) < 30.0:
                        rate = self.tach_call(started) * BOG_K30 * rate
                        self.ev.add("bog")
                else:
                    rate = self.tach_call(started) * BOG_K20 * rate
                    self.ev.add("bog")
        if self.gear < 0:
            self.cap = NEUTRAL_MAXSPD
        elif self.thr < 0.0:
            self.cap += (gm - self.cap) * rate * dt
        elif self.shift_t <= 0.0:
            self.cap -= dt
        self.cap = min(gm, self.cap) if self.cap > 0.0 else 0.0
        self.torque_on = 1 if self.thr != 0.0 else 0
        # launch "nudge": upward impulse at +0.5 forward -> wheelie, limited by the pitch (cosmetic)
        L = (self.hp * 0.75 + self.wt * 0.25 + self.st * 0.25) * 0.4
        s = math.sin(self.pitch)
        self.wheelie = L > 0.0 and self.peel_on and self.peel_t < 1.5 and self.gear < 2
        if self.wheelie and s <= L:
            j = (L - abs(s)) / L * dt * 15.0
            self.pitch_rate += j * 0.5 / PITCH_INERTIA
        # cpPhyJeep::update_actions
        self.v_obs = self.v               # jeep+0x4c = -get_body_speed(z), before the clamp
        if abs(self.v) >= self.cap:
            self.v = self.cap
        self.angle = self.steer * -0.25
        if self.jeep_peel_T > 0.0:
            self.jeep_peel_t += dt
            if self.jeep_peel_t >= self.jeep_peel_T:
                self.jeep_peel_T = 0.0
                self.friction = FRICTION_LAUNCHED
                self.ev.add("grip")
            else:
                f = (self.jeep_peel_t / self.jeep_peel_T) * 0.5
                self.friction = 0.0 if f < 0.2 else f
        self.jeep_hb = self.hb
        # cpVehiclePhysics::resetFrameInputs (0x468a80)
        self.hb = 0
        self.thr_flag = 0
        self.steering = 0
        # HUD Hud_Update (0x426dc0) reads the player tach once per rendered frame
        if self.player:
            self.tach_call(started)


def ai_shift_threshold(t):
    """Sooper car: clamp(ftol(95 - (10 - m_time) * 30), 65, 95) (0x402190..0x4021d6), m_time is float32."""
    return clamp(int(95.0 - (10.0 - f32(t)) * 30.0), 65, 95)


def ai_drive(car, started, race_over, nitro_allowed):
    """cpAiVehicle brain cpAiVehicle::brain (0x401dc0) (live, not replay)."""
    if car.finished or race_over or car.hit:
        car.release()
        car.handbrake()
        car.gear = -1
        return
    car.throttle(1.0)
    if not started:
        car.handbrake()
        return
    if not car.launched and car.gear >= 0:
        if car.rpm > 20.0:
            car.launch()
        car.launched = 1
    if f32(car.time) >= 10.0:
        if car.gear > 1 and car.nitro_available() and nitro_allowed:
            car.activate_nitro()
        if car.tach_call(started) > 78.0:
            car.shift_up(started)
        return
    if car.gear < 1:
        car.shift_up(started)
    if car.gear > 3 and car.nitro_available() and nitro_allowed:
        car.activate_nitro()
    if car.tach_call(started) > ai_shift_threshold(car.time):
        car.shift_up(started)


class Keys:
    def __init__(self, **kw):
        self.accel = kw.get("accel", False)
        self.amount = kw.get("amount", 1.0)
        self.brake = kw.get("brake", False)
        self.up = kw.get("up", False)          # pressed this frame
        self.down = kw.get("down", False)
        self.left = kw.get("left", False)
        self.right = kw.get("right", False)
        self.nitro = kw.get("nitro", False)


def player_input(car, k, started):
    """Race_UpdatePlayerInput (0x4214f0) (live). Returns True on a jump start (Race_EndRace (0x423080)(race, 4))."""
    jump = False
    if not k.accel or car.finished:
        car.release()
    else:
        car.throttle(k.amount)
        if not car.launched and car.gear >= 0 and not k.brake:
            car.launch()                  # (+ big smoke when hp >= 0.9f)
            car.launched = 1
    if k.up and not car.finished:
        car.shift_up(started)
        if not started and not k.brake:
            jump = True
    if k.down and not car.finished and started:
        car.shift_down()
    if not k.brake and not car.finished and (started or car.gear != -1):
        if not started and car.gear >= 0:
            jump = True
    else:
        car.handbrake()
        if car.finished:
            car.gear = -1
    if k.left and not car.finished:
        car.steer_input(1)
    if k.right and not car.finished:
        car.steer_input(-1)
    if k.nitro and started and not car.finished and car.nitro_available():
        car.activate_nitro()
    return jump


class RaceClock:
    """Race_UpdateFrame (0x41d3a0) clocks + Hud_UpdateCountdownLights (0x427820) christmas tree + Race_OnGreenLight (0x422980) green."""

    def __init__(self):
        self.clock = 0.0                  # race+0x278
        self.countdown = COUNTDOWN        # race+0x290
        self.started = False              # race+0x298
        self.green_time = 0.0             # race+0x268

    def tick(self, dt, flyover_done=True):
        self.clock += dt
        e = 180.0 - 30.0 * self.countdown
        if e >= 120.0 and not self.started:
            self.started = True
            self.green_time = self.clock
        if flyover_done:
            self.countdown = max(0.0, self.countdown - dt)

    def et(self):
        return self.clock - self.green_time


class DrivePy:
    """tools/wine-reference/drive.py as seen by the game: every decision is executed `latency` s after the frame it
    was based on (capture pipeline delay, measured per run from the needle drop after the first shift). Holds W in
    neutral, shifts into 1st when green is seen (2 capture frames + latency), then shifts up when the HUD needle
    (tach% * 0.7, x100 rpm) crossed 60 upward (re-armed below 52), at most every 0.3 s, up to 5th."""

    def __init__(self, latency, max_gear=5):
        self.D, self.max_gear = latency, max_gear
        self.hist, self.armed, self.last = [], False, -9.0

    def keys(self, car, clock):
        k = Keys(accel=True)
        if not clock.started or car.finished:
            return k
        t = clock.et()
        seen = None
        for tt, v in reversed(self.hist):
            if tt <= t - self.D:
                seen = v
                break
        if car.gear < 0:
            if t >= self.D + 2.0 / 30.0:
                k.up, self.last = True, t
        elif seen is not None:
            if seen < 52.0:
                self.armed = True
            if self.armed and seen >= 60.0 and car.gear < self.max_gear - 1 and t - self.last > 0.3:
                k.up, self.last, self.armed = True, t, False
        return k

    def observe(self, car, clock):
        if clock.started:
            self.hist.append((clock.et(), (car.tach * 100.0 if car.gear >= 0 else car.rpm) * 0.7))


class Timed:
    """tools/wine-reference wkey `timed` (WineRef timed60 runs): holds W, shifts into 1st on the green frame, then
    taps E on the frame after the one whose race time reached each upshift target (it reads the game clock after the
    frame, the key lands in the next frame; the game clock is ~1e-4 s early, hence the half-frame tolerance)."""

    def __init__(self, upshifts=(3.0, 8.6, 13.1, 18.6)):
        self.up, self.prev_t = list(upshifts), None

    def keys(self, car, clock):
        k = Keys(accel=True)
        if not clock.started or car.finished:
            return k
        if car.gear < 0:
            k.up = True
        elif self.up and self.prev_t is not None and self.prev_t >= self.up[0] - 1.0 / 120.0 and car.gear == 5 - len(self.up) - 1:
            k.up = True
            self.up.pop(0)
        return k

    def observe(self, car, clock):
        if clock.started:
            self.prev_t = clock.et()


def trace_row(c, clock):
    return [clock.et() if clock.started else -clock.countdown, c.gear, c.rpm, c.tach, c.cap, c.v_obs, c.dist, c.lat,
            c.shift_t, c.friction, c.pitch]


def drag_run(cfg, dt=1.0 / 60.0, trace=False):
    """One car down TRACK_DRAG_01. cfg: mods, accel, time, driver 'ai'|'script', nitro, nitro_rate."""
    car = Vehicle(cfg["mods"], cfg["accel"], cfg["time"], player=cfg.get("driver") == "script",
                  has_nitro=cfg.get("nitro", False), nitro_rate=cfg.get("nitro_rate", 0.0))
    clock = RaceClock()
    finish = cfg.get("finish", FINISH_DIST)
    dp = DrivePy(cfg["latency"]) if cfg.get("driver") == "drivepy" else None
    if cfg.get("driver") == "timed":
        dp = Timed(cfg.get("upshifts", (3.0, 8.6, 13.1, 18.6)))
    if dp:
        car.player = True
    rows, trap, et, jump = [], 0.0, None, False
    frame = 0
    while frame < int(round(40.0 / dt)):
        clock.tick(dt)
        car.begin_frame(dt)
        if clock.started and car.dist >= finish and et is None:
            et = clock.et()
            car.finished = 1
        if dp:
            jump |= player_input(car, dp.keys(car, clock), clock.started)
        elif car.player:
            jump |= player_input(car, script_keys(car, clock, frame), clock.started)
        else:
            ai_drive(car, clock.started, False, cfg.get("ai_nitro_allowed", True))
        car.update(clock.started, False, cfg.get("lane"))
        if dp:
            dp.observe(car, clock)
        if clock.started and et is None:
            trap = max(trap, abs(car.v_obs) * MPH_PER_UNIT)
        if trace:
            rows.append(trace_row(car, clock))
        frame += 1
        if et is not None and clock.et() > et + 1.0:
            break
    return {"et": et, "trap_mph": trap, "jump_start": jump, "trace": rows}


def script_keys(car, clock, frame):
    """Deterministic scripted player used by the golden test (exercises the player-only paths)."""
    k = Keys(accel=True)
    if not clock.started:
        k.brake = True
        k.up = car.gear < 0 and clock.countdown < 4.0
        return k
    et = clock.et()
    if car.gear >= 0 and car.shift_t <= 0.0:
        pct = car.tach * 100.0
        k.up = pct > (45.0 if car.gear == 2 else 85.0)   # 3rd->4th short shift: penalty + bog
    k.nitro = 5.0 <= et < 5.1
    k.left = 3.0 <= et < 3.15
    k.right = 3.4 <= et < 3.55
    return k


def golden_configs(rows):
    cfgs = []
    for name, t in (("ai_t21.95", 21.95), ("ai_classA", 17.0), ("ai_t13", 13.0), ("ai_t10.42", 10.42)):
        m = mod_value(t)
        cfgs.append({"name": name, "mods": [m] * 7, "accel": grab_car_stats(rows, t), "time": t, "driver": "ai"})
    m = mod_value(9.5)
    cfgs.append({"name": "ai_sooper9.5_nitro", "mods": [m] * 7, "accel": grab_car_stats(rows, 9.5), "time": 9.45,
                 "driver": "ai", "nitro": True, "nitro_rate": 30.0, "ai_nitro_allowed": True})
    cfgs.append({"name": "ai_t12_nitro", "mods": [mod_value(12.0)] * 7, "accel": grab_car_stats(rows, 12.0),
                 "time": 12.0, "driver": "ai", "nitro": True, "nitro_rate": 10.0, "ai_nitro_allowed": True})
    cfgs.append({"name": "drivepy_car5_fps60", "mods": STOCK_MODS, "accel": grab_car_stats(rows, player_record_time(0.0)),
                 "time": player_record_time(0.0), "driver": "drivepy", "latency": 0.61, "finish": TEST_TRACK_DIST})
    cfgs.append({"name": "timed_car5_fps60", "mods": STOCK_MODS, "accel": grab_car_stats(rows, player_record_time(0.0)),
                 "time": player_record_time(0.0), "driver": "timed", "finish": TEST_TRACK_DIST})
    cfgs.append({"name": "player_script", "mods": [0.55, 0.6, 0.4, 0.5, 0.3, 0.2, 0.7], "accel": grab_car_stats(rows, 13.0),
                 "time": 13.0, "driver": "script", "nitro": True, "nitro_rate": 10.0, "lane": [1.5, 1.2]})
    return cfgs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--time", type=float)
    ap.add_argument("--mods", type=float, nargs=7)
    ap.add_argument("--parts", nargs="+")
    ap.add_argument("--dt", type=float, default=1.0 / 60.0)
    ap.add_argument("--trace", action="store_true")
    ap.add_argument("--json")
    ap.add_argument("--golden")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--wineref", action="store_true")
    a = ap.parse_args()
    rows = load_carstats()
    if a.selftest:
        assert mod_value(21.95) == 0.0 and mod_value(9.1) == 1.0
        assert abs(mod_value(13.53) - 0.5) < 1e-9 and abs(mod_value(13.04) - 0.5557) < 1e-3
        assert grab_car_stats(rows, 20.0)[1] == 20.0
        assert abs(grab_car_stats(rows, 16.0)[2] - 7.75) < 1e-9
        assert ai_shift_threshold(9.5) == 80 and ai_shift_threshold(9.0) == 65 and ai_shift_threshold(9.9) == 91
        r = drag_run({"mods": [0.0] * 7, "accel": grab_car_stats(rows, 21.95), "time": 21.95})
        assert r["et"] is not None and 20.0 < r["et"] < 26.0, r["et"]
        print("selftest ok")
        return
    if a.wineref:
        # (run, capture fps, harness latency D from the needle drop, measured ET)
        for name, fps, D, meas in (("fps60", 60, 0.61, 24.00), ("fps30", 30, 1.05, 25.01), ("fps30b", 30, 0.78, 24.41),
                                   ("st02", 1200, 0.33, 25.41), ("st03", 1200, 1.05, 27.42), ("st05", 1200, 0.75, 27.63),
                                   ("unc2", 1200, 1.04, 28.23)):
            cfg = {"mods": STOCK_MODS, "accel": grab_car_stats(rows, player_record_time(0.0)), "time": 180.0,
                   "driver": "drivepy", "latency": D, "finish": TEST_TRACK_DIST}
            r60 = drag_run(cfg, 1.0 / 60.0)
            rfps = drag_run(cfg, 1.0 / fps)
            print(f"{name:7s} D={D:.2f} measured {meas:5.2f} | port 60 Hz {r60['et']:5.2f} | model at {fps} Hz {rfps['et']:5.2f}")
        return
    if a.golden:
        out = {"dt": a.dt, "finish": FINISH_DIST,
               "fields": ["t", "gear", "rpm", "tach", "cap", "v", "dist", "lat", "shift_t", "friction", "pitch"],
               "runs": []}
        for c in golden_configs(rows):
            r = drag_run(c, a.dt, trace=True)
            g10 = lambda x: float("%.10g" % x)
            out["runs"].append({**c, "et": r["et"], "trap_mph": r["trap_mph"], "jump_start": r["jump_start"],
                                "trace": [[g10(x) for x in row] for row in r["trace"]]})
            print(f"{c['name']:22s} ET={r['et']:.3f} trap={r['trap_mph']:.2f} rows={len(r['trace'])}")
        with open(a.golden, "w") as f:
            json.dump(out, f, separators=(",", ":"))
        return
    cases = []
    if a.mods:
        cases.append(("mods", a.mods, a.time or 17.0))
    elif a.parts:
        cases.append(("parts", mods_from_parts(a.parts), a.time or 17.0))
    elif a.time is not None:
        cases.append((f"time {a.time}", [mod_value(a.time)] * 7, a.time))
    else:
        for name, t in CLASS_TIMES.items():
            cases.append((f"{name} t={t}", [mod_value(t)] * 7, t))
        for t, m in MOD_TABLE:
            cases.append((f"table t={t} m={m}", [m] * 7, t))
    results = []
    for name, mods, t in cases:
        r = drag_run({"mods": mods, "accel": grab_car_stats(rows, t), "time": t}, a.dt, a.trace)
        results.append({"case": name, "mods": mods, "target": t, "et": round(r["et"], 3),
                        "trap_mph": round(r["trap_mph"], 2)})
        print(f"{name:28s} mod={mods[0]:.3f} ET={r['et']:6.3f}s trap={r['trap_mph']:6.2f}mph")
        if a.trace:
            for row in r["trace"][:: max(1, int(0.25 / a.dt))]:
                print("   t=%7.3f gear=%d rpm=%5.1f tach=%5.3f v=%7.3f x=%7.2f" % (row[0], row[1], row[2], row[3], row[5], row[6]))
    if a.json:
        with open(a.json, "w") as f:
            json.dump(results, f, indent=1)


if __name__ == "__main__":
    main()
