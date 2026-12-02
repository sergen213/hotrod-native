// Drag-race vehicle model: a faithful port of HotRod.exe cpVehiclePhysics (0x467df0..0x46c100) driving a
// deterministic point-mass substitute for the Ipion (IVP) cpPhyJeep. docs/re/physics.md has every constant;
// tools/physref/physref.py is the line-by-line Python twin used for golden traces.
//
// Per fixed tick (60 Hz, kSimDt) the race layer runs, in the original frame order (Race_UpdateFrame (0x41d3a0)):
//   clock.tick(dt);                                  // race clock, christmas tree, green
//   for each car: car.beginFrame(dt);                // IVP integrate with last frame's actuators
//   finish/VOID checks (car.distance() >= finish)    // trigger contacts
//   playerInput(player, keys, started); player.update(...);   // Race_UpdatePlayerInput (0x4214f0) + Car_Update (0x469930)
//   aiDrive(ai, ...); ai.update(...);                // cpAiVehicle::update (0x401340)
//   carsTouch(player, ai)                            // opponent contact (player update tail)
#pragma once

#include <cstdint>

#include "physics/stats.h"

namespace hr::physics {

inline constexpr double kSimHz = 60.0;          // D3D8 default present interval = vsync; see physics.md §8
inline constexpr double kSimDt = 1.0 / kSimHz;
inline constexpr double kMphPerUnit = 3.33 * 1.8; // HUD speedo x mph factor (k_SpeedoVelocityScale 0x4797e0 * k_SpeedoDisplayScale 0x4797d8)
inline constexpr double kRaceTimeout = 30.0;      // k_RaceTimeout30 [0x477270] s after green
inline constexpr float kHalfWidth = 0.45f;        // Physics_PointInCarBox (0x46b690) car box half extents
inline constexpr float kHalfLength = 0.775f;
inline constexpr double kPsi = 1.0 / 66.0;        // IVP delta_PSI_time (set at 0x1001e00f), physics.md §8

// Per-tick event bits (VehicleSim::events()).
enum Event : std::uint32_t {
    EvShiftUp = 1u << 0,
    EvShiftDown = 1u << 1,
    EvMissedShift = 1u << 2,   // player upshift with tach < 75 %: +0.25 s
    EvBog = 1u << 3,           // short-shifted player: cap growth rate scaled down by the tach
    EvLaunch = 1u << 4,        // peel started (wheelspin, tyre smoke)
    EvGrip = 1u << 5,          // wheelspin ended, tyres bite (friction 1.5)
    EvNitroOn = 1u << 6,
    EvNitroOff = 1u << 7,
    EvOutOfLane = 1u << 8,     // player lane DQ (Race_EndRace (0x423080)(race, 4))
    EvJumpStart = 1u << 9,     // set by playerInput before green (Race_EndRace (0x423080)(race, 4))
    EvBigLaunchSmoke = 1u << 10, // player launch with hp >= 0.9
};

struct VehicleSetup {
    Mods mods;                    // clamped to [0,1] (cpVehiclePhysics::create (0x4683a0))
    std::array<float, 6> accel{}; // grabCarStats(quarter time) -> free-rev rpm rates
    float quarterTime = 17.0f;    // car record +0 (m_time): AI shift logic
    bool player = false;          // player-controlled (cpVehiclePhysics +0x18): tach penalties, bog, lane rule, HUD/sound tach reads
    bool hasNitro = false;        // record nitro level != 0 (cpVehiclePhysics +400)
    double nitroRpmRate = 0.0;    // nitro rpm rate (cpVehiclePhysics +0x198): player level*10, AI by location (race.md §11)
    double laneX = 0.0;           // spawn lateral position in the shared track frame (collision only)
};

class VehicleSim {
public:
    explicit VehicleSim(const VehicleSetup& setup);

    // --- per tick -----------------------------------------------------------------------------------
    void beginFrame(double dt); // IVP simulate_until substitute (fixed PSI kPsi); clears events
    // Car_Update (0x469930). laneLimits: {positive side, negative side} (laneLimits(location)) for the player.
    void update(bool started, bool raceOver, const float* laneLimits = nullptr);

    // --- driver actions (call between beginFrame and update) ---------------------------------------
    void throttle(double amount = 1.0); // cpVehiclePhysics::throttle (0x4693d0)
    void release();                     // Car_ReleaseThrottle (0x4694d0)
    bool shiftUp(bool started);         // cpVehiclePhysics::shiftUp (0x469160)
    bool shiftDown();                   // cpVehiclePhysics::shiftDown (0x469340)
    void handbrake() { hb_ = true; }    // cpVehiclePhysics::handbrake (0x468f80)
    void steer(int direction);          // cpVehiclePhysics::steer (0x468d60): +1 left key (0x13), -1 right key (0x14)
    void launch();                      // Car_Launch (0x46a7d0)
    bool nitroAvailable() const { return setup_.hasNitro && !nitroOn_ && nitroT_ < 2.0; }
    void activateNitro();               // Car_ActivateNitro (0x46a5a0)
    double tachCall(bool started);      // Car_UpdateTach (0x4695e0) (advances the smoothed tach!)

    // --- race-layer state ---------------------------------------------------------------------------
    void setFinished() { finished_ = true; }        // +0x2dc
    void setHitOpponent() { hit_ = true; }          // +0x2d8 (AI gives up)
    void setBrokenDown() { broken_ = true; }        // +0x2e4 (handbrake every frame)
    void setLaunched() { launched_ = true; }        // +0x1b0
    void forceNeutral() { gear_ = -1; }
    void addEvents(std::uint32_t ev) { events_ |= ev; }

    // --- outputs ------------------------------------------------------------------------------------
    std::uint32_t events() const { return events_; }
    const VehicleSetup& setup() const { return setup_; }
    const Mods& mods() const { return m_; }
    int gear() const { return gear_; }                 // -1 neutral, 0..4 = 1st..5th
    double speed() const { return vObs_; }             // units/s forward (jeep+0x4c, before the clamp)
    double mph() const { return vObs_ * kMphPerUnit; }
    double distance() const { return dist_; }          // along the spawn forward axis
    double lateral() const { return lat_; }            // + = left of the spawn line
    double heading() const { return heading_; }        // yaw, + = left (rad)
    double laneX() const { return setup_.laneX + lat_; }
    double pitch() const { return pitch_; }            // cosmetic launch wheelie, nose up (rad)
    double rpm() const { return rpm_; }                // free-rev gauge 0..100 (+0x98)
    double tachFraction() const { return tach_; }      // smoothed in-race tach (+0x2e0), -1 before first read
    double tachPercent(bool started) const;            // what Car_UpdateTach (0x4695e0) would report, without advancing
    double speedCap() const { return cap_; }           // +0x180
    double speedLimit() const;
    double nudgeLift() const; // launch nudge pitch limit L = 0.4(0.75hp + 0.25wTrac + 0.25sTrac)                         // wheel-spin speed limit (measured, physics.md §6)
    double gearTopSpeed(int gear) const;               // Car_GetGearTopSpeed (0x469810)
    double shiftTimer() const { return shiftT_; }      // +0xa0
    double steerValue() const { return steer_; }       // +0xbc, [-2.5, 2.5]
    double tyreFriction() const { return friction_; }  // wheel material friction (peel ramp)
    double frontWheelSpin() const;                     // rad/s, for visuals
    double rearWheelSpin() const;                      // rad/s, includes launch wheelspin
    bool launched() const { return launched_; }
    bool peeling() const { return peelOn_; }           // tyre smoke window (2.5 s)
    bool nitroActive() const { return nitroOn_; }
    bool finished() const { return finished_; }
    bool hitOpponent() const { return hit_; }
    bool brokenDown() const { return broken_; }
    bool throttleOn() const { return torqueOn_; }      // drive torque applied this frame

private:
    VehicleSetup setup_;
    Mods m_;
    double dt_ = 0;
    std::uint32_t events_ = 0;
    int gear_ = -1;
    double rpm_ = 0, tach_ = -1, shiftT_ = 0, thr_ = 0, steer_ = 0, cap_ = 0, nitroT_ = 0, peelT_ = 0;
    bool thrFlag_ = false, thrFlag2_ = false, steering_ = false, hb_ = false;
    bool nitroOn_ = false, peelOn_ = false, launched_ = false, finished_ = false, hit_ = false, broken_ = false;
    // cpPhyJeep substitute
    double peelT0_ = 0, peelTj_ = 0, friction_ = 1.65, angle_ = 0;
    bool torqueOn_ = false, jeepHb_ = false;
    double v_ = 0, vObs_ = 0, psiAcc_ = 0, dist_ = 0, lat_ = 0, heading_ = 0, pitch_ = 0, pitchRate_ = 0;
    bool limited_ = false;
    bool wheelie_ = false; // launch nudge window open (measured traction loss, psiStep)
    void psiStep(double h);
};

// cpAiVehicle brain cpAiVehicle::brain (0x401dc0). nitroAllowed = raceType 5 or location > 1.
void aiDrive(VehicleSim& car, bool started, bool raceOver, bool nitroAllowed);
// Sooper-car (m_time < 10) upshift tach threshold: clamp(trunc(95 - (10 - t) * 30), 65, 95).
int aiShiftThreshold(float quarterTime);

struct PlayerKeys {
    bool accel = false;
    double amount = 1.0;   // analog accelerator (+0x220)
    bool brake = false;
    bool shiftUp = false;  // pressed this tick (edge)
    bool shiftDown = false;
    bool left = false, right = false;
    bool nitro = false;    // pressed this tick
};
// Player input Race_UpdatePlayerInput (0x4214f0). Sets EvJumpStart on a jump start (race layer: DQ state 4).
void playerInput(VehicleSim& car, const PlayerKeys& keys, bool started);

// Out-of-lane thresholds {d > 0, d < 0} by location 0..5 (stack table 0x469a5c..0x469ac6).
const float* laneLimits(int location);

// Opponent contact (Physics_CarCornersHitBox (0x46b7e0) corners vs Physics_PointInCarBox (0x46b690) box), both directions; positions in the shared
// track frame (laneX, distance + spawn offset): `aOffset`/`bOffset` = spawn distance offsets.
bool carsTouch(const VehicleSim& a, const VehicleSim& b, double aOffset = 0.0, double bOffset = 0.0);

// Race clock and christmas tree (Race_UpdateFrame (0x41d3a0) / Hud_UpdateCountdownLights (0x427820) / Race_OnGreenLight (0x422980)).
class RaceClock {
public:
    enum class Lights { None, Intro, Amber1, Amber2, Amber3, Green, Outro, Hidden };
    // Returns true on the tick the light turns green.
    bool tick(double dt, bool flyoverDone = true);
    bool started() const { return started_; }
    double clock() const { return clock_; }
    double countdown() const { return countdown_; }
    double greenTime() const { return green_; }
    double et() const { return clock_ - green_; }
    Lights lights() const;
    bool timedOut() const { return started_ && et() > kRaceTimeout; }

private:
    double clock_ = 0, countdown_ = 7.0, green_ = 0, shown_ = 7.0;
    bool started_ = false;
};

} // namespace hr::physics
