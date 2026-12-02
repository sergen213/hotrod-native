#include "physics/vehicle.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hr::physics {

namespace {
// HotRod.exe
constexpr double kGearSpd[5]{3.0, 7.0, 10.0, 14.0, 20.0}; // Car_LoadAccelTable (0x4698b0) -> this+0x16c..0x17c
constexpr double kNeutralMax = 10000.0;                    // k_NeutralMaxSpeed [0x479fb8]
constexpr double kBogK20 = 0.004000000189989805;           // k_BogK20 [0x479fe0] f32
constexpr double kBogK30 = 0.008333333767950535;           // k_BogK30 [0x479fd8] f32
constexpr double kNitroTime = 2.0;                         // k_NitroTime2 [0x477288]
constexpr double kPeelTime = 2.5;                          // k_PeelTime [0x4797b8]
constexpr double kSteerMax = 2.5;                          // steering limit (cpVehiclePhysics +0xc0)
// CinePhysics / IVP substitute (APPROX where noted in physics.md)
constexpr double kG = 9.81;
constexpr double kBodyMass = 1.0, kWheelMass = 0.2, kExtraGravity = 0.3;
constexpr double kWheelRadius = 0.1225;
constexpr double kFrictionLaunched = 1.5;
constexpr double kGroundFriction = 1.0;  // APPROX
constexpr double kWheelbase = 1.2;       // APPROX
constexpr double kTotalMass = kBodyMass + 4 * kWheelMass;
constexpr double kGEff = (kTotalMass + kBodyMass * kExtraGravity) * kG / kTotalMass;
constexpr double kPitchInertia = kBodyMass * (1.55 * 1.55 + 0.5 * 0.5) / 12.0; // APPROX
constexpr double kPitchStiffness = 72.0, kPitchDamping = 4.0;                   // APPROX
// Wheels spin at IVP's anomaly clamp: |w| > (pi/2)/PSI (IVP_Anomaly_Limits 0x1003a530, check 0x1003d857) is
// rescaled to 0.9x (handler 0x1003a670) = 93.31 rad/s, a tyre surface speed of 11.43 units/s.
constexpr double kWheelSurfaceSpeed = 0.9 * (std::numbers::pi / 2.0) / kPsi * kWheelRadius;
// shortcut: measured, mechanism unknown (docs/re/physics.md §6 "Wheel-spin speed limit"): limit grows with the
// drive torque; a car that gets kLimitTrigger above it falls back to it until the torque is cut.
constexpr double kLimitSlope = 2.69, kLimitTorque0 = 2.5, kLimitTrigger = 1.6;
// shortcut: measured, mechanism unknown (docs/re/physics.md §6 "Coasting above the wheel speed"): with the torque
// off the car brakes at the traction rate down to this speed (WineRef ai60/fast_rocco1).
constexpr double kCoastFloor = 10.44;
// shortcut: measured, mechanism unknown (docs/re/physics.md §6 "Launch wheelie"): while the nudge window is open
// (0x1a8 < 1.5 s after launch, gear < 2; asm Car_Update+0x877 0x46a1a7) the traction is scaled by a factor that falls linearly with
// the nudge pitch L from 1 (L = 0) to kWheelieFactor (L >= kWheelieLFull).
constexpr double kWheelieFactor = 0.38, kWheelieLFull = 0.1;

constexpr float kLaneTable[6][2]{{1.0f, 1.5f}, {1.0f, 1.2f}, {1.0f, 1.85f}, {1.0f, 1.7f}, {1.0f, 1.7f}, {1.5f, 1.2f}};
} // namespace

VehicleSim::VehicleSim(const VehicleSetup& setup) : setup_(setup), m_(setup.mods.clamped()) {}

void VehicleSim::beginFrame(double dt)
{
    dt_ = dt;
    events_ = 0;
    // simulate_until: every PSI whose time has been reached runs with this frame's actuators
    psiAcc_ += dt;
    while (psiAcc_ >= kPsi) {
        psiAcc_ -= kPsi;
        psiStep(kPsi);
    }
    const double acc = -kPitchStiffness * pitch_ - kPitchDamping * pitchRate_;
    pitchRate_ += acc / kPitchInertia * dt;
    pitch_ += pitchRate_ * dt;
}

double VehicleSim::nudgeLift() const
{
    return (double(m_.hp) * 0.75 + double(m_.wTrac) * 0.25 + double(m_.sTrac) * 0.25) * 0.4;
}

double VehicleSim::speedLimit() const
{
    const double torque = 12.0 - (1.0 - double(m_.maxSpd)) * 10.0; // jeep+0x58 per wheel
    return kWheelSurfaceSpeed + kLimitSlope * std::max(0.0, torque - kLimitTorque0);
}

void VehicleSim::psiStep(double h)
{
    const double aMax = friction_ * kGroundFriction * kGEff;
    const double aDrive = wheelie_ ? aMax * std::max(kWheelieFactor, 1.0 - (1.0 - kWheelieFactor) * nudgeLift() / kWheelieLFull)
                                   : aMax;
    if (!torqueOn_) limited_ = false; // wheels drop back to rolling speed
    if (jeepHb_) {
        v_ = std::max(0.0, v_ - aMax * h);
    } else if (torqueOn_ && limited_) {
        const double lim = speedLimit();
        v_ = v_ > lim ? std::max(v_ - aMax * h, lim) : std::min(v_ + aDrive * h, lim);
    } else if (torqueOn_) {
        v_ += aDrive * h;
        if (v_ >= speedLimit() + kLimitTrigger) limited_ = true;
    } else if (v_ > kCoastFloor) {
        v_ = std::max(kCoastFloor, v_ - aMax * h);
    }
    if (angle_ != 0.0 && v_ > 0.0) {
        const double lim = aMax / v_;
        const double yaw = std::clamp(v_ * std::tan(-angle_) / kWheelbase, -lim, lim);
        heading_ += yaw * h;
    }
    dist_ += v_ * std::cos(heading_) * h;
    lat_ += v_ * std::sin(heading_) * h;
}

double VehicleSim::gearTopSpeed(int g) const
{
    if (g == -1) return kNeutralMax;
    return double(m_.hp) * 3.0 + (double(m_.maxSpd) * 0.65 + 0.75) * kGearSpd[g];
}

double VehicleSim::tachCall(bool started)
{
    if (gear_ < 0 || !started) return rpm_;
    const int g = gear_;
    const double lo = g == 0 ? 0.0 : gearTopSpeed(g == 1 ? 0 : g - 2);
    const double hi = gearTopSpeed(g);
    const double target = std::clamp(std::abs((std::max(std::abs(vObs_), lo) - lo) / (hi - lo)), 0.0, 1.0);
    const double old = tach_;
    // +0x2e0 is a float: every update is rounded
    if (tach_ < 0.0) tach_ = static_cast<float>(target);
    if (target > tach_)
        tach_ = static_cast<float>(tach_ + dt_ * 0.25);
    else if (target < tach_)
        tach_ = static_cast<float>(tach_ - dt_ * 0.5);
    const double d = tach_ - old;
    if (thrFlag2_ && -0.03 < d && d < 0.0) tach_ = old;
    tach_ = std::clamp(tach_, 0.0, 1.0);
    if (tach_ < 0.1) tach_ = static_cast<float>(0.1);
    return tach_ * 100.0;
}

double VehicleSim::tachPercent(bool started) const
{
    if (gear_ < 0 || !started || tach_ < 0.0) return rpm_;
    return std::max(tach_, 0.1) * 100.0;
}

void VehicleSim::throttle(double amount)
{
    if (shiftT_ > 0.0) {
        release();
        return;
    }
    thrFlag_ = gear_ >= 0;
    thrFlag2_ = true;
    rpm_ += double(setup_.accel[gear_ + 1]) * dt_ * amount;
    if (nitroOn_) rpm_ += dt_ * setup_.nitroRpmRate;
    rpm_ = std::clamp(rpm_, 0.0, 100.0);
    if (rpm_ >= 100.0) rpm_ = 98.0; // limiter bounce
}

void VehicleSim::release()
{
    thrFlag2_ = false;
    thrFlag_ = false;
    rpm_ -= dt_ * 60.0;
    if (rpm_ < 0.0) rpm_ = 0.01;
    if (shiftT_ <= 0.0) {
        if (gear_ < 0) {
            if (rpm_ < 8.0) rpm_ = 10.5; // idle
        } else {
            rpm_ = std::max(rpm_, std::abs(vObs_) * 100.0 / kGearSpd[gear_]);
        }
        rpm_ = std::clamp(rpm_, 0.0, 100.0);
    }
}

bool VehicleSim::shiftUp(bool started)
{
    if (gear_ > 3) return false;
    if (gear_ >= 0) {
        bool good = true;
        const double t = tachCall(started);
        if (setup_.player) good = static_cast<int>(t) > 74; // ftol, cmp 0x4a
        const double k = gear_ == 3 ? 0.125 : 0.25;
        shiftT_ += (2.0 - double(m_.clutch)) * k + (good ? 0.0 : 0.25);
        if (!good) events_ |= EvMissedShift;
    }
    ++gear_;
    if (gear_ == 0) rpm_ *= 0.5;
    rpm_ = std::clamp(rpm_, 0.0, 100.0);
    events_ |= EvShiftUp;
    return true;
}

bool VehicleSim::shiftDown()
{
    if (gear_ < 0) return false;
    --gear_;
    rpm_ = gear_ == -1 ? 100.0 : std::abs(vObs_) * 100.0 / kGearSpd[gear_];
    rpm_ = std::clamp(rpm_, 0.0, 100.0);
    events_ |= EvShiftDown;
    return true;
}

void VehicleSim::steer(int direction)
{
    steering_ = true;
    if (direction > 0 && steer_ < 0.0) steer_ = 0.0;
    double sgn = 1.0;
    if (direction < 0) {
        sgn = -1.0;
        if (steer_ > 0.0) steer_ = 0.0;
    }
    steer_ += sgn * dt_ * 0.5 * (kSteerMax - std::abs(steer_));
    steer_ = std::clamp(steer_, -kSteerMax, kSteerMax);
}

void VehicleSim::launch()
{
    peelT_ = 0.0;
    peelOn_ = true;
    peelTj_ = 0.0;
    peelT0_ = 3.0 - 2.0 * double(m_.wTrac) - double(m_.sTrac);
    events_ |= EvLaunch;
}

void VehicleSim::activateNitro()
{
    nitroOn_ = true;
    events_ |= EvNitroOn;
}

void VehicleSim::update(bool started, bool raceOver, const float* lane)
{
    const double dt = dt_;
    const double speed = std::abs(vObs_);
    if (lane && !raceOver && setup_.player && !finished_) {
        if ((lat_ > 0.0 && std::abs(lat_) > lane[0]) || (lat_ < 0.0 && std::abs(lat_) > lane[1])) {
            handbrake();
            events_ |= EvOutOfLane;
        }
    }
    // cpVehiclePhysics::updateShiftTimer (0x468f10)
    if (shiftT_ > 0.0) {
        shiftT_ -= dt;
        if (shiftT_ < 0.0) shiftT_ = 0.0;
    }
    thr_ = (thrFlag_ && gear_ >= 0) ? -0.75 : 0.0;
    // cpVehiclePhysics::centerSteering (0x468e40)
    if (steer_ != 0.0) {
        if (!steering_) {
            const double d = dt * 5.0;
            steer_ = steer_ >= 0.0 ? steer_ - d : steer_ + d;
            if (std::abs(steer_) < 0.2) steer_ = 0.0;
        } else {
            thr_ *= std::min(1.0, 1.0 - std::abs(steer_) * 0.4 + 0.7);
        }
    }
    // vtable+0x2c: player engine sound cpJeep::updateEngineSound (0x42aee0) (AI slot is an empty function)
    if (setup_.player) {
        tachCall(started);
        if (gear_ > 3) tachCall(started);
    }
    // Car_UpdateNitro (0x46a610)
    if (setup_.hasNitro && nitroOn_) {
        nitroT_ += dt;
        if (nitroT_ >= kNitroTime) {
            nitroOn_ = false;
            nitroT_ = kNitroTime; // one shot per race
            events_ |= EvNitroOff;
        }
    }
    // Physics_UpdatePeelOut (0x46acc0)
    if (peelOn_) {
        peelT_ += dt;
        if (peelT_ >= kPeelTime) {
            peelOn_ = false;
            peelT_ = 0.0;
        }
    }
    if (broken_) handbrake(); // Physics_UpdateBrokenDown (0x46bdf0)
    if (hb_ || !thrFlag_) thr_ = 0.0; // Car_UpdateThrottleValue (0x469880)
    // speed cap (cpVehiclePhysics +0x180)
    const double gm = gearTopSpeed(gear_);
    double rate = double(gear_ < 3 ? m_.gearLo : m_.gearHi) * 0.1 + 0.3 + double(m_.hp);
    if (nitroOn_) rate *= 2.1;
    if (gear_ >= 0) {
        int idx = 0;
        while (idx < 5 && !(speed <= gearTopSpeed(idx))) ++idx;
        if (gear_ >= 2 && setup_.player && gear_ > idx) {
            if (tachCall(started) >= 20.0) {
                if (tachCall(started) < 30.0) {
                    rate = tachCall(started) * kBogK30 * rate;
                    events_ |= EvBog;
                }
            } else {
                rate = tachCall(started) * kBogK20 * rate;
                events_ |= EvBog;
            }
        }
    }
    if (gear_ < 0)
        cap_ = kNeutralMax;
    else if (thr_ < 0.0)
        cap_ += (gm - cap_) * rate * dt;
    else if (shiftT_ <= 0.0)
        cap_ -= dt; // coasting
    cap_ = cap_ > 0.0 ? std::min(gm, cap_) : 0.0;
    torqueOn_ = thr_ != 0.0;
    // launch nudge: upward impulse 0.5 ahead of the centre, limited by the body pitch -> wheelie
    const double L = nudgeLift();
    const double s = std::sin(pitch_);
    wheelie_ = L > 0.0 && peelOn_ && peelT_ < 1.5 && gear_ < 2;
    if (wheelie_ && s <= L)
        pitchRate_ += (L - std::abs(s)) / L * dt * 15.0 * 0.5 / kPitchInertia;
    // cpPhyJeep::update_actions
    vObs_ = v_; // jeep+0x4c = -get_body_speed(z), read before the clamp
    if (std::abs(v_) >= cap_) v_ = cap_;
    angle_ = steer_ * -0.25;
    if (peelT0_ > 0.0) {
        peelTj_ += dt;
        if (peelTj_ >= peelT0_) {
            peelT0_ = 0.0;
            friction_ = kFrictionLaunched;
            events_ |= EvGrip;
        } else {
            const double f = (peelTj_ / peelT0_) * 0.5;
            friction_ = f < 0.2 ? 0.0 : f;
        }
    }
    jeepHb_ = hb_;
    // cpVehiclePhysics::resetFrameInputs (0x468a80)
    hb_ = false;
    thrFlag_ = false;
    steering_ = false;
    // HUD Hud_Update (0x426dc0) reads the player tach once per frame
    if (setup_.player) tachCall(started);
}

double VehicleSim::frontWheelSpin() const { return v_ / kWheelRadius; }

double VehicleSim::rearWheelSpin() const
{
    // APPROX: while the tyres slip (peel ramp) the driven wheels run at the velocity clamp.
    const bool slipping = torqueOn_ && peelT0_ > 0.0;
    return (slipping ? std::max(v_, cap_) : v_) / kWheelRadius;
}

int aiShiftThreshold(float t)
{
    return std::clamp(static_cast<int>(95.0 - (10.0 - double(t)) * 30.0), 65, 95);
}

void aiDrive(VehicleSim& car, bool started, bool raceOver, bool nitroAllowed)
{
    if (car.finished() || raceOver || car.hitOpponent()) {
        car.release();
        car.handbrake();
        car.forceNeutral();
        return;
    }
    car.throttle(1.0);
    if (!started) {
        car.handbrake();
        return;
    }
    if (!car.launched() && car.gear() >= 0) {
        if (car.rpm() > 20.0) car.launch();
        car.setLaunched();
    }
    const float t = car.setup().quarterTime;
    if (t >= 10.0f) {
        if (car.gear() > 1 && car.nitroAvailable() && nitroAllowed) car.activateNitro();
        if (car.tachCall(started) > 78.0) car.shiftUp(started);
        return;
    }
    if (car.gear() < 1) car.shiftUp(started);
    if (car.gear() > 3 && car.nitroAvailable() && nitroAllowed) car.activateNitro();
    if (car.tachCall(started) > aiShiftThreshold(t)) car.shiftUp(started);
}

void playerInput(VehicleSim& car, const PlayerKeys& k, bool started)
{
    bool jump = false;
    if (!k.accel || car.finished()) {
        car.release();
    } else {
        car.throttle(k.amount);
        if (!car.launched() && car.gear() >= 0 && !k.brake) {
            if (car.mods().hp >= 0.9f) car.addEvents(EvBigLaunchSmoke);
            car.launch();
            car.setLaunched();
        }
    }
    if (k.shiftUp && !car.finished()) {
        car.shiftUp(started);
        if (!started && !k.brake) jump = true;
    }
    if (k.shiftDown && !car.finished() && started) car.shiftDown();
    if (!k.brake && !car.finished() && (started || car.gear() != -1)) {
        if (!started && car.gear() >= 0) jump = true;
    } else {
        car.handbrake();
        if (car.finished()) car.forceNeutral();
    }
    if (k.left && !car.finished()) car.steer(1);
    if (k.right && !car.finished()) car.steer(-1);
    if (k.nitro && started && !car.finished() && car.nitroAvailable()) car.activateNitro();
    if (jump) car.addEvents(EvJumpStart);
}

const float* laneLimits(int location) { return kLaneTable[std::clamp(location, 0, 5)]; }

bool carsTouch(const VehicleSim& a, const VehicleSim& b, double aOff, double bOff)
{
    struct Box {
        double x, y, fx, fy; // centre (lateral, distance), forward unit vector
    };
    const auto box = [](const VehicleSim& c, double off) {
        return Box{c.laneX(), c.distance() + off, std::sin(c.heading()), std::cos(c.heading())};
    };
    const auto inside = [](const Box& o, double px, double py) { // Physics_PointInCarBox (0x46b690)
        const double dx = px - o.x, dy = py - o.y;
        return std::abs(dx * o.fy - dy * o.fx) <= kHalfWidth && std::abs(dx * o.fx + dy * o.fy) <= kHalfLength;
    };
    const auto hits = [&](const Box& from, const Box& into) { // Physics_CarCornersHitBox (0x46b7e0) corners
        for (const double sw : {-1.0, 1.0})
            for (const double sl : {-1.0, 1.0}) {
                const double px = from.x + sw * kHalfWidth * from.fy + sl * kHalfLength * from.fx;
                const double py = from.y - sw * kHalfWidth * from.fx + sl * kHalfLength * from.fy;
                if (inside(into, px, py)) return true;
            }
        return false;
    };
    const Box ba = box(a, aOff), bb = box(b, bOff);
    return hits(bb, ba) || hits(ba, bb);
}

bool RaceClock::tick(double dt, bool flyoverDone)
{
    clock_ += dt;
    shown_ = countdown_;
    bool green = false;
    if (180.0 - 30.0 * countdown_ >= 120.0 && !started_) {
        started_ = true;
        green_ = clock_;
        green = true;
    }
    if (flyoverDone) countdown_ = std::max(0.0, countdown_ - dt);
    return green;
}

RaceClock::Lights RaceClock::lights() const
{
    const double e = 180.0 - 30.0 * shown_;
    if (e < 0.0) return Lights::None;
    if (e < 27.0) return Lights::Intro;
    if (e < 58.0) return Lights::Amber1;
    if (e < 89.0) return Lights::Amber2;
    if (e < 120.0) return Lights::Amber3;
    if (e < 151.0) return Lights::Green;
    if (e < 180.0) return Lights::Outro;
    return Lights::Hidden;
}

} // namespace hr::physics
