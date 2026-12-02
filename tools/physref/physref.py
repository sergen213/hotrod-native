#!/usr/bin/env python3
"""Reference model of Hot Rod: American Street Drag drag-race longitudinal physics.

Reproduces the decoded HotRod.exe cpVehiclePhysics / cpAiVehicle logic and the
cpPhyJeep (CinePhysics/IVP) hooks it drives. Every constant cites its source; see
docs/re/physics.md. The IVP rigid-body step itself is replaced by a traction-limited
point mass (marked APPROX in the doc) -- everything HotRod.exe computes is exact.

usage:
  physref.py                       # every class + every getModValue checkpoint
  physref.py --time 13.0           # AI car generated for target time (FUN_00418fb0)
  physref.py --mods MS HP GL GH WT ST CL
  physref.py --parts P_BlockK.ini P_TiresE.ini ...   (player car, part sum)
  options: --dt 0.0166667  --tach-calls 1  --trace  --json out.json  --selftest
"""
import argparse, json, math, os, sys

GAME = os.environ.get("HR_GAME_DIR", os.path.join(os.path.dirname(__file__), "../../_orig/game"))
ROD = os.path.join(os.path.dirname(__file__), "../../_orig/rod")

# --- HotRod.exe constants ----------------------------------------------------------
GEAR_SPD = [3.0, 7.0, 10.0, 14.0, 20.0]          # FUN_004698b0 writes this+0x16c..0x17c
NEUTRAL_MAXSPD = 10000.0                          # FUN_00469810, gear -1 (DAT_00479fb8)
FINISH_DIST = 157.087                             # TRACK_DRAG_01 spawn z -> finish clip plane (LevelRE)
MPH_PER_UNIT = 3.33 * 1.8                         # 0x427462 (DAT_004797e0) * 0x427679 (DAT_004797d8)
# getModValue table FUN_00419170: (quarter time, mod level)
MOD_TABLE = [(21.95, 0.0), (20.16, 0.1), (18.06, 0.2), (16.31, 0.3), (14.49, 0.4), (13.53, 0.5),
             (12.65, 0.6), (11.84, 0.7), (10.99, 0.8), (10.42, 0.9), (10.0, 0.95), (9.1, 1.0)]
CLASS_TIMES = {"CLASS_A": 17.0, "CLASS_B": 15.0, "CLASS_C": 13.0, "CLASS_D": 10.0}  # cfg/Cars.ini

# --- CinePhysics (cpPhyJeep::fill_in_vehicle_properties 0x1000dc60) --------------------
G = 9.81                      # cpPhyEnvironment::postLoad 0x10007910 (0x40239eb851eb851f)
BODY_MASS = 1.0               # props+0x7c
WHEEL_MASS = 0.2              # props+0xd4/0xd8 (x4)
EXTRA_GRAVITY = 0.3           # props+0xc4 : extra force = mass*g*0.3 (ctor 0x1000d580)
WHEEL_RADIUS = 0.1225         # props+0xd0
WHEEL_FRICTION = 1.5          # after peel both axle materials are set to 1.5 (update_actions)
GROUND_FRICTION = 1.0         # UNKNOWN: level material; assumed 1.0


def mod_value(t):
    """FUN_00419170 getModValue(time) -> mod level in [0,1]."""
    if t >= 21.95:
        return 0.0
    if t <= 9.1:
        return 1.0
    for i in range(1, len(MOD_TABLE)):
        t1, m1 = MOD_TABLE[i]
        if t1 < t:
            t0, m0 = MOD_TABLE[i - 1]
            return m0 - (m0 - m1) * ((t - t0) / (t1 - t0))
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


def mods_from_parts(names, tune=(0.0, 0.0, 0.0), engine_complete=True):
    """cpCarStats getters 0x406380..0x406b30: sum, optional tune factor, clamp [0,1].
    tune = (car+0x80 for hp, car+0x78 for wTrac, car+0x88 for sTrac), meaning UNKNOWN."""
    s = [0.0] * 7
    for n in names:
        for i, x in enumerate(read_part(find_part(n))):
            s[i] += x
    s[1] = s[1] * (1 + 0.1 * tune[0]) if engine_complete else 0.0
    s[4] *= 1 + 0.1 * tune[1]
    s[5] *= 1 + 0.1 * tune[2]
    return [min(1.0, max(0.0, x)) for x in s]


def load_carstats():
    """cfg/carstats.ini via FUN_0046c460: per class accel[6] (Gear0..5) and speed[6]."""
    rows = []
    with open(os.path.join(ROD, "cfg", "carstats.ini"), encoding="latin-1") as f:
        for line in f:
            line = line.split("//")[0].split()
            if len(line) >= 12 and line[0].startswith("CLASS_"):
                n = [float(x) for x in line[1:12]]
                rows.append(([n[0], n[2], n[4], n[6], n[8], n[10]], [0.0, n[1], n[3], n[5], n[7], n[9]]))
    return rows


def grab_car_stats(rows, t, class_times=(17.0, 15.0, 13.0, 10.0, 7.0)):
    """FUN_0046c630 grabCarStats: clamp t to [7,17], interpolate rows."""
    t = 17.0 if t > 17.0 else (7.0 if t < 7.0 else t)
    i = next((k for k in range(5) if class_times[k] <= t), 5)
    if i == 0:
        return rows[0][0]
    if i == 5:
        return rows[4][0]
    f = (class_times[i - 1] - t) / (class_times[i - 1] - class_times[i])
    a0, a1 = rows[i - 1][0], rows[i][0]
    return [x + (y - x) * f for x, y in zip(a0, a1)]


class Car:
    def __init__(self, mods, quarter_time, player=False, tach_calls=2):
        self.ms, self.hp, self.gl, self.gh, self.wt, self.st, self.cl = mods
        self.time = quarter_time          # car record +0 (m_carData.m_time)
        self.player = player
        self.tach_calls = tach_calls      # FUN_004695e0 calls per frame (UNVERIFIED, see doc)
        self.accel = grab_car_stats(load_carstats(), quarter_time)
        self.gear = -1                    # this+0x14c
        self.rpm = 0.0                    # this+0x98 (free-rev tach 0..100)
        self.tach = -1.0                  # this+0x2e0 (in-race tach fraction)
        self.shift_t = 0.0                # this+0xa0
        self.thr_flag = 0                 # this+0xa8
        self.thr = 0.0                    # this+0xb8
        self.cap = 0.0                    # this+0x180
        self.v = 0.0
        self.x = 0.0
        self.peel_on = 0                  # this+0x1a0
        self.peel_t = 0.0                 # this+0x1a8
        self.jeep_peel_T = 0.0            # jeep+0x44 / 100
        self.jeep_peel_t = 0.0            # jeep+0x48 / 100
        self.friction = 1.8               # rear axle material before first launch (props+0x164)
        self.launched = 0                 # this+0x1b0

    def gear_max(self, g):                # FUN_00469810
        if g == -1:
            return NEUTRAL_MAXSPD
        return self.hp * 3.0 + (self.ms * 0.65 + 0.75) * GEAR_SPD[g]

    def tach_update(self, dt, racing):    # FUN_004695e0, returns percent
        if self.gear < 0 or not racing:
            return self.rpm
        g = self.gear
        lo = 0.0 if g == 0 else self.gear_max(0 if g == 1 else g - 2)
        hi = self.gear_max(g)
        s = max(abs(self.v), lo)
        target = min(1.0, max(0.0, abs((s - lo) / (hi - lo))))
        old = self.tach
        if self.tach < 0:
            self.tach = target
        if target > self.tach:
            self.tach += dt * 0.25
        elif target < self.tach:
            self.tach -= dt * 0.5
        if self.thr_flag and -0.03 < self.tach - old < 0.0:   # this+0x380 anti-jitter
            self.tach = old
        self.tach = min(1.0, max(0.0, self.tach))
        if self.tach < 0.1:
            self.tach = 0.1
        return self.tach * 100.0

    def throttle(self, dt, amount=1.0):   # FUN_004693d0
        if self.shift_t > 0.0:
            self.release(dt)
            return
        self.thr_flag = 1 if self.gear >= 0 else 0
        self.rpm += self.accel[self.gear + 1] * dt * amount
        self.rpm = min(100.0, max(0.0, self.rpm))
        if self.rpm >= 100.0:
            self.rpm = 98.0

    def release(self, dt):                # FUN_004694d0
        self.thr_flag = 0
        self.rpm -= dt * 60.0
        if self.rpm < 0.0:
            self.rpm = 0.01
        if self.shift_t <= 0.0:
            if self.gear < 0:
                if self.rpm < 8.0:
                    self.rpm = 10.5
            else:
                self.rpm = max(self.rpm, abs(self.v) * 100.0 / GEAR_SPD[self.gear])
            self.rpm = min(100.0, max(0.0, self.rpm))

    def shift_up(self, dt, racing):       # FUN_00469160
        if self.gear > 3:
            return False
        if self.gear >= 0:
            good = True
            if self.player:
                good = self.tach_update(dt, racing) > 74.0
            k = 0.125 if self.gear == 3 else 0.25
            self.shift_t += ((1.0 - self.cl) + 1.0) * k + (0.0 if good else 0.25)
        self.gear += 1
        if self.gear == 0:
            self.rpm *= 0.5
        self.rpm = min(100.0, max(0.0, self.rpm))
        return True

    def launch(self):                     # FUN_0046a7d0 (peel)
        self.peel_t = 0.0
        self.peel_on = 1
        self.jeep_peel_t = 0.0
        self.jeep_peel_T = 3.0 - 2.0 * self.wt - self.st

    def ai_drive(self, dt, racing):       # FUN_00401dc0 (race in progress, no nitro)
        self.throttle(dt, 1.0)
        if not racing:
            return
        if not self.launched and self.gear >= 0:
            if self.rpm > 20.0:
                self.launch()
            self.launched = 1
        if self.time >= 10.0:
            if self.tach_update(dt, racing) > 78.0:
                self.shift_up(dt, racing)
        else:
            if self.gear < 1:
                self.shift_up(dt, racing)
            # UNKNOWN ftol() argument; clamp(ftol(x),65,95) -> 78 used
            if self.tach_update(dt, racing) > 78.0:
                self.shift_up(dt, racing)

    def step(self, dt, racing):
        # FUN_00468f10
        if self.shift_t > 0.0:
            self.shift_t -= dt
            if self.shift_t < 0.0:
                self.shift_t = 0.0
        self.thr = -0.75 if (self.thr_flag and self.gear >= 0) else 0.0
        self.ai_drive(dt, racing)
        if not self.thr_flag:
            self.thr = 0.0                # FUN_00469880 reads this+0xb8 after 0xa8 cleared
        # FUN_0046acc0
        if self.peel_on:
            self.peel_t += dt
            if self.peel_t >= 2.5:
                self.peel_on = 0
                self.peel_t = 0.0
        for _ in range(max(0, self.tach_calls - 1)):   # extra per-frame tach calls (sound/HUD)
            self.tach_update(dt, racing)
        # FUN_00469930 speed cap
        gm = self.gear_max(self.gear)
        rate = (self.gl if self.gear < 3 else self.gh) * 0.1 + 0.3 + self.hp
        if self.gear >= 0:
            idx = next((k for k in range(5) if self.gear_max(k) >= abs(self.v)), 5)
            if self.gear >= 2 and self.player and self.gear > idx:
                tp = self.tach_update(dt, racing)
                if tp < 20.0:
                    rate *= tp * 0.004
                elif tp < 30.0:
                    rate *= tp * (1.0 / 120.0)
        if self.gear < 0:
            self.cap = 10000.0
        elif self.thr < 0.0:
            self.cap += (gm - self.cap) * rate * dt
        elif self.shift_t <= 0.0:
            self.cap -= dt
        self.cap = min(gm, max(0.0, self.cap))
        # launch nudge (0x469930 tail): impulse along forward while slow
        L = (self.hp * 0.75 + self.wt * 0.25 + self.st * 0.25) * 0.4
        nudge_dv = 0.0
        if L > 0 and self.peel_on and self.peel_t < 1.5 and abs(self.v) <= L and self.gear < 2:
            nudge_dv = ((L - abs(self.v)) / L) * dt * 15.0 / (BODY_MASS + 4 * WHEEL_MASS)
        # cpPhyJeep::update_actions: peel friction ramp, velocity clamp, engine torque
        if self.jeep_peel_T > 0.0:
            self.jeep_peel_t += dt
            if self.jeep_peel_t >= self.jeep_peel_T:
                self.jeep_peel_T = 0.0
                self.friction = WHEEL_FRICTION
            else:
                f = (self.jeep_peel_t / self.jeep_peel_T) * 0.5
                self.friction = 0.0 if f < 0.2 else f
        if abs(self.v) >= self.cap:
            self.v = self.cap
        # APPROX IVP step: torque (>=2 Nm on r=0.1225) always exceeds grip -> traction limited
        m = BODY_MASS + 4 * WHEEL_MASS
        a = 0.0
        if self.thr != 0.0 and racing:
            a = self.friction * GROUND_FRICTION * (m + BODY_MASS * EXTRA_GRAVITY) * G / m
        self.v += a * dt + nudge_dv
        if racing:
            self.x += self.v * dt


def run(mods, t, dt=1.0 / 60.0, tach_calls=1, trace=False, prestage=2.0):
    car = Car(mods, t, tach_calls=tach_calls)
    # pre-stage: AI selects 1st gear (shift_up from neutral) and revs against the brake
    car.shift_up(dt, False)
    tt = 0.0
    while tt < prestage:
        car.step(dt, False)
        tt += dt
    out = []
    et = 0.0
    trap = 0.0
    while car.x < FINISH_DIST and et < 60.0:
        car.step(dt, True)
        et += dt
        trap = max(trap, abs(car.v) * MPH_PER_UNIT)
        if trace:
            out.append((round(et, 4), car.gear + 1, round(car.tach * 100, 1), round(car.v, 3), round(car.x, 2)))
    return {"et": round(et, 3), "trap_mph": round(trap, 2), "trace": out}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--time", type=float)
    ap.add_argument("--mods", type=float, nargs=7)
    ap.add_argument("--parts", nargs="+")
    ap.add_argument("--dt", type=float, default=1.0 / 60.0)
    ap.add_argument("--tach-calls", type=int, default=1)
    ap.add_argument("--trace", action="store_true")
    ap.add_argument("--json")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        assert mod_value(21.95) == 0.0 and mod_value(9.1) == 1.0
        assert abs(mod_value(13.53) - 0.5) < 1e-9 and abs(mod_value(13.04) - 0.5557) < 1e-3
        assert grab_car_stats(load_carstats(), 20.0)[1] == 20.0          # clamp -> CLASS_A Gear1
        assert abs(grab_car_stats(load_carstats(), 16.0)[2] - 7.75) < 1e-9  # A/B midpoint Gear2
        r = run([0.0] * 7, 21.95)
        assert 20.0 < r["et"] < 25.0, r["et"]
        print("selftest ok")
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
        r = run(mods, t, a.dt, a.tach_calls, a.trace)
        results.append({"case": name, "mods": mods, "target": t, **r})
        print(f"{name:28s} mods={['%.3f' % x for x in mods][0]}.. ET={r['et']:6.3f}s trap={r['trap_mph']:6.2f}mph")
        if a.trace:
            for row in r["trace"][:: max(1, int(0.25 / a.dt))]:
                print("   t=%7.3f gear=%d tach=%5.1f v=%7.3f x=%7.2f" % row)
    if a.json:
        with open(a.json, "w") as f:
            json.dump([{k: v for k, v in r.items() if k != "trace" or a.trace} for r in results], f, indent=1)


if __name__ == "__main__":
    main()
