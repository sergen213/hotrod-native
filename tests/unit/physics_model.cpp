// hr_physics behaviour: stats, ET calibration against getModValue, player rules, frame-rate independence.
#include <gtest/gtest.h>

#include "physics/stats.h"
#include "physics_test_util.h"

using namespace hr;
using physics::Mods;

namespace {
constexpr std::array<float, 6> kAccel{60, 20, 10, 5, 3, 1}; // synthetic carstats row (only drives free rev)

test::DragConfig aiCar(float t)
{
    test::DragConfig c;
    c.mods = Mods::uniform(physics::modValue(t));
    c.accel = kAccel;
    c.time = t;
    return c;
}
} // namespace

TEST(PhysicsStats, ModValueTable)
{
    EXPECT_EQ(physics::modValue(30.0f), 0.0f);
    EXPECT_EQ(physics::modValue(21.95f), 0.0f);
    EXPECT_EQ(physics::modValue(9.1f), 1.0f);
    EXPECT_EQ(physics::modValue(5.0f), 1.0f);
    EXPECT_NEAR(physics::modValue(13.53f), 0.5f, 1e-6);
    EXPECT_NEAR(physics::modValue(13.04f), 0.5557f, 1e-3);
    float prev = 0.0f;
    for (float t = 22.0f; t > 9.0f; t -= 0.25f) {
        EXPECT_GE(physics::modValue(t), prev) << t;
        prev = physics::modValue(t);
    }
}

TEST(PhysicsStats, ModsFromPartsTweaksAndClamp)
{
    const std::array<physics::PartStats, 2> parts{
        physics::PartStats{0.5f, 0.4f, 0.1f, 0.2f, 0.3f, 0.3f, 0.6f},
        physics::PartStats{0.7f, 0.2f, 0.0f, 0.0f, 0.2f, 0.1f, 0.0f}};
    const auto m = physics::modsFromParts(parts, {1.0f, 0.5f, 0.0f});
    EXPECT_FLOAT_EQ(m.maxSpd, 1.0f); // 1.2 clamped
    EXPECT_NEAR(m.hp, 0.6 * 1.05, 1e-6);
    EXPECT_NEAR(m.wTrac, 0.5 * 1.1, 1e-6);
    EXPECT_NEAR(m.sTrac, 0.4, 1e-6);
    EXPECT_NEAR(m.clutch, 0.6, 1e-6);
    EXPECT_EQ(physics::modsFromParts(parts, {}, false).hp, 0.0f); // engine incomplete
}

TEST(PhysicsStats, CarStatsParseAndGrab)
{
    const char* ini = "// comment\r\n//Class\tGear0\tspd1\r\nCLASS_A\t60\t4\t20\t9\t6.5\t15\t1.5\t22\t1\t26\t0.75\r\n"
                      "CLASS_B\t60\t4\t30\t9\t9\t15\t4\t22\t2\t26\t1.25\r\nCLASS_C\t60\t5\t30\t9\t19\t15\t9\t22\t5\t26\t2.5\r\n"
                      "// 10 sec\r\nCLASS_D\t60\t6\t40\t12\t29\t18\t19\t24\t10\t32\t5.5\r\n"
                      "CLASS_S\t60\t18\t50\t25\t29\t30\t19\t40\t10\t50\t5.25";
    physics::CarStatsTable t;
    ASSERT_TRUE(physics::parseCarStats(ini, t));
    EXPECT_EQ(t.accel[4][5], 5.25f);
    EXPECT_EQ(physics::grabCarStats(t, 20.0f)[1], 20.0f);         // clamp to CLASS_A
    EXPECT_FLOAT_EQ(physics::grabCarStats(t, 16.0f)[2], 7.75f);   // A/B midpoint
    EXPECT_FLOAT_EQ(physics::grabCarStats(t, 1.0f)[1], 50.0f);    // clamp to CLASS_S
    physics::CarStatsTable bad;
    EXPECT_FALSE(physics::parseCarStats("CLASS_A\t1\t2", bad));
}

// The developers' getModValue table is their own ET calibration: an AI car built for time t should run ~t. Slow
// cars run slower than their table time in the original too (wheel-spin speed limit, physics.md §6: Speedy, rumoured
// 21.60, runs 22.88 at 60 fps), hence the allowance for the slowest checkpoint.
TEST(PhysicsCalibration, EtTracksModValueTable)
{
    double prevEt = 0.0;
    for (const float t : {21.95f, 20.16f, 18.06f, 16.31f, 14.49f, 13.53f, 12.65f, 11.84f, 10.99f, 10.42f, 10.0f, 9.1f}) {
        const auto r = test::dragRun(aiCar(t));
        ASSERT_TRUE(r.et) << t;
        EXPECT_GT(*r.et, t - 0.6) << t; // all checkpoints within 0.55 s, except the slowest (+1.47)
        EXPECT_LT(*r.et, t + (t > 21.0f ? 1.6 : 0.6)) << t;
        if (prevEt > 0.0) {
            EXPECT_LT(*r.et, prevEt + 1e-9) << t;
        }
        prevEt = *r.et;
    }
}

TEST(PhysicsCalibration, ClassTimes)
{
    for (const auto& [t, lo, hi] : {std::tuple{17.0f, 15.5, 17.5}, {15.0f, 13.8, 15.5}, {13.0f, 12.0, 13.5}, {10.0f, 9.2, 10.4}}) {
        const auto r = test::dragRun(aiCar(t));
        ASSERT_TRUE(r.et);
        EXPECT_GT(*r.et, lo) << t;
        EXPECT_LT(*r.et, hi) << t;
        EXPECT_GT(r.trap, 100.0) << t;
    }
}

// The simulation only ever sees kSimDt; render frames of any length feed a fixed-step accumulator.
TEST(PhysicsTiming, RenderRateIndependent)
{
    const auto fixed = test::dragRun(aiCar(13.0f), true);
    for (const double fps : {24.0, 30.0, 75.0, 144.0, 240.0}) {
        physics::VehicleSetup s;
        s.mods = Mods::uniform(physics::modValue(13.0f));
        s.accel = kAccel;
        s.quarterTime = 13.0f;
        physics::VehicleSim car(s);
        physics::RaceClock clock;
        double acc = 0.0;
        std::size_t tick = 0;
        std::uint32_t lcg = 12345;
        while (tick < fixed.trace.size()) {
            lcg = lcg * 1664525u + 1013904223u; // jittered render frame times
            acc += (1.0 / fps) * (0.75 + 0.5 * double(lcg >> 8) / double(1u << 24));
            while (acc >= physics::kSimDt && tick < fixed.trace.size()) {
                acc -= physics::kSimDt;
                clock.tick(physics::kSimDt);
                car.beginFrame(physics::kSimDt);
                if (clock.started() && car.distance() >= test::kDragFinish && !car.finished()) car.setFinished();
                physics::aiDrive(car, clock.started(), false, true);
                car.update(clock.started(), false);
                ASSERT_EQ(car.distance(), fixed.trace[tick][6]) << fps << " tick " << tick;
                ASSERT_EQ(car.speed(), fixed.trace[tick][5]);
                ++tick;
            }
        }
    }
}

TEST(PhysicsRules, ShiftPenaltyAndGearLimits)
{
    physics::VehicleSetup s;
    s.mods = Mods::uniform(0.5f);
    s.accel = kAccel;
    s.player = true;
    physics::VehicleSim car(s);
    car.beginFrame(physics::kSimDt);
    EXPECT_TRUE(car.shiftUp(true)); // neutral -> 1st: no timer
    EXPECT_EQ(car.shiftTimer(), 0.0);
    EXPECT_TRUE(car.shiftUp(true)); // tach 10 % -> missed shift: (2-0.5)*0.25 + 0.25
    EXPECT_NEAR(car.shiftTimer(), 0.625, 1e-12);
    EXPECT_TRUE(car.events() & physics::EvMissedShift);
    EXPECT_TRUE(car.shiftUp(true));
    EXPECT_TRUE(car.shiftUp(true)); // 3rd->4th
    EXPECT_NEAR(car.shiftTimer(), 0.625 * 3, 1e-12);
    EXPECT_TRUE(car.shiftUp(true)); // 4th->5th uses k = 0.125
    EXPECT_NEAR(car.shiftTimer(), 0.625 * 3 + 1.5 * 0.125 + 0.25, 1e-12);
    EXPECT_FALSE(car.shiftUp(true)); // no 6th
    EXPECT_EQ(car.gear(), 4);
    EXPECT_NEAR(car.gearTopSpeed(4), 0.5 * 3 + (0.5 * 0.65 + 0.75) * 20, 1e-6);
}

TEST(PhysicsRules, AiShiftThreshold)
{
    EXPECT_EQ(physics::aiShiftThreshold(9.5f), 80);
    EXPECT_EQ(physics::aiShiftThreshold(9.0f), 65);
    EXPECT_EQ(physics::aiShiftThreshold(9.9f), 91); // float32 m_time
    EXPECT_EQ(physics::aiShiftThreshold(5.0f), 65);
}

TEST(PhysicsRules, JumpStartBeforeGreen)
{
    physics::VehicleSetup s;
    s.mods = Mods::uniform(0.5f);
    s.accel = kAccel;
    s.player = true;
    physics::VehicleSim car(s);
    car.beginFrame(physics::kSimDt);
    physics::PlayerKeys k;
    k.accel = k.brake = true;
    k.shiftUp = true; // legal: brake held
    physics::playerInput(car, k, false);
    EXPECT_FALSE(car.events() & physics::EvJumpStart);
    car.update(false, false);
    car.beginFrame(physics::kSimDt);
    k.shiftUp = false;
    k.brake = false; // in gear, brake released before green
    physics::playerInput(car, k, false);
    EXPECT_TRUE(car.events() & physics::EvJumpStart);
}

TEST(PhysicsRules, LaneAndCollision)
{
    physics::VehicleSetup s;
    s.mods = Mods::uniform(0.6f);
    s.accel = kAccel;
    s.player = true;
    s.laneX = 1.0;
    physics::VehicleSim car(s);
    physics::VehicleSetup o = s;
    o.player = false;
    o.laneX = -1.16;
    physics::VehicleSim ai(o);
    EXPECT_FALSE(physics::carsTouch(car, ai));
    EXPECT_TRUE(physics::carsTouch(car, ai, 0.0, 1.5) == false);
    // drive the player hard left into the lane limit and then towards the other lane
    car.beginFrame(physics::kSimDt);
    car.shiftUp(true);
    car.launch();
    bool out = false;
    for (int i = 0; i < 600 && !out; ++i) {
        car.beginFrame(physics::kSimDt);
        car.throttle();
        car.steer(-1);
        car.update(true, false, physics::laneLimits(5));
        out = car.events() & physics::EvOutOfLane;
    }
    EXPECT_TRUE(out);
    EXPECT_LT(car.lateral(), -1.2);
    physics::VehicleSetup near = s;
    near.laneX = -1.16 + 0.85;
    physics::VehicleSim side(near);
    EXPECT_TRUE(physics::carsTouch(side, ai));
    EXPECT_FALSE(physics::carsTouch(side, ai, 1.6, 0.0)); // one length ahead
}

TEST(PhysicsRules, RaceClockTree)
{
    physics::RaceClock c;
    int ticks = 0;
    bool sawAmber = false;
    while (!c.tick(physics::kSimDt)) {
        sawAmber |= c.lights() == physics::RaceClock::Lights::Amber2;
        ASSERT_LT(++ticks, 1000);
    }
    EXPECT_TRUE(sawAmber);
    EXPECT_EQ(c.lights(), physics::RaceClock::Lights::Green);
    EXPECT_NEAR(c.greenTime(), 5.0, 2 * physics::kSimDt); // 7 s countdown, green at 2.0 left
    EXPECT_EQ(c.et(), 0.0);
    for (int i = 0; i < 31 * 60; ++i) c.tick(physics::kSimDt);
    EXPECT_TRUE(c.timedOut());
}

TEST(PhysicsRules, LaunchWheelspinRamp)
{
    physics::VehicleSetup s;
    s.mods = Mods::uniform(0.0f); // T = 3 s of peel
    s.accel = kAccel;
    physics::VehicleSim car(s);
    car.beginFrame(physics::kSimDt);
    car.shiftUp(true);
    car.launch();
    int spinTicks = 0;
    for (int i = 0; i < 400; ++i) {
        car.beginFrame(physics::kSimDt);
        car.throttle();
        car.update(true, false);
        if (car.tyreFriction() == 0.0) ++spinTicks;
        if (car.tyreFriction() == 0.0) {
            EXPECT_GT(car.rearWheelSpin(), car.frontWheelSpin());
        }
    }
    EXPECT_NEAR(spinTicks, 0.4 * 3.0 * 60, 2); // zero grip for the first 40 % of T
    EXPECT_EQ(car.tyreFriction(), 1.5);
}

// Stock CAR5 on the Test Track vs the original HotRod.exe (tests/data/re/reference_runs.json, fps-capped runs),
// driven by the drive.py twin with each run's measured capture latency (needle drop after the first shift). The
// latency estimate is the dominant error (port +0.6 s); the exact-input comparison is
// PhysicsReference.TimedStockCarTracksOriginalMemory.
TEST(PhysicsReference, StockCarMatchesCappedWineRuns)
{
    EXPECT_FLOAT_EQ(physics::playerRecordTime(0.0f), 180.0f); // garage "180 hp" = record +0
    for (const auto& [latency, measured] : {std::pair{0.61, 24.00}, {1.05, 25.01}, {0.78, 24.41}}) {
        test::DragConfig c;
        c.mods = physics::kStockMods;
        c.time = physics::playerRecordTime(0.0f);
        c.accel = {60.0f, 20.0f, 6.5f, 1.5f, 1.0f, 0.75f}; // grabCarStats(180) = CLASS_A row
        c.finish = test::kTestTrackFinish;
        c.drivePyLatency = latency;
        const auto r = test::dragRun(c);
        ASSERT_TRUE(r.et);
        EXPECT_NEAR(*r.et, measured, 0.75) << "latency " << latency;
        EXPECT_GT(r.trap, 76.0); // original 60 fps HUD top 82.8-83.4 (HUD smoothing differs); physics.md §10b
        EXPECT_LT(r.trap, 84.0);
    }
}

// Career street racers vs the original at 60 fps (WineRef ai60, Country Road, 157.48 units; opponent ET from
// 0x4a07cc). Both fall back to the wheel-spin speed limit in 5th (Speedy to 11.43, H.P. to 13.5).
TEST(PhysicsReference, AiOpponentsMatchOriginal)
{
    for (const auto& [t, measured] : {std::pair{21.6f, 22.88}, {19.6f, 19.72}}) {
        auto c = aiCar(t);
        c.finish = test::kTestTrackFinish;
        const auto r = test::dragRun(c);
        ASSERT_TRUE(r.et) << t;
        EXPECT_NEAR(*r.et, measured, 0.25) << t;
    }
}

// Class A street racer Rocco (TIME 8.9: all mods 1, no peel) vs the original at 60 fps (WineRef ai60/fast_*,
// 8.73). Launch wheelie and coasting above the wheel speed (physics.md §6) cost it 0.8 s; the AI's 2nd->3rd->4th
// double shift there depends on frame-time jitter (tach exactly at the threshold), hence the tolerance.
// Also the King (TIME 8.8, 8.8667) and a sub-12 qualifier (drawn T 11.09 from its 6.1518 1st-gear cap, location 5,
// z crossing 11.15).
TEST(PhysicsReference, FastAiOpponentMatchesOriginal)
{
    for (const auto& [t, rate, measured] : {std::tuple{8.9f, 30.0, 8.73}, {8.8f, 30.0, 8.8667}, {11.09f, 40.0, 11.15}}) {
        auto c = aiCar(t);
        c.finish = test::kTestTrackFinish;
        c.nitro = true;
        c.nitroRate = rate; // location 4: (4 - 1) * 10, drag location 5: 40 (FUN_00401370)
        const auto r = test::dragRun(c);
        ASSERT_TRUE(r.et) << t;
        EXPECT_NEAR(*r.et, measured, 0.3) << t;
    }
}
