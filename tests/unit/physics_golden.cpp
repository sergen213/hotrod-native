// Per-tick comparison of src/physics against tools/physref/physref.py golden traces
// (regenerate: python3 tools/physref/physref.py --golden tests/data/re/physics_golden.json).
#include <gtest/gtest.h>

#include <fstream>

#include <nlohmann/json.hpp>

#include "physics_test_util.h"

using namespace hr;

namespace {

physics::Mods modsOf(const nlohmann::json& j)
{
    const auto f = [&](int i) { return static_cast<float>(j[i].get<double>()); };
    return {f(0), f(1), f(2), f(3), f(4), f(5), f(6)};
}

} // namespace

TEST(PhysicsGolden, MatchesPhysrefPerTick)
{
    std::ifstream in(HR_TEST_DATA_DIR "/re/physics_golden.json");
    ASSERT_TRUE(in) << "missing physics_golden.json";
    const auto doc = nlohmann::json::parse(in);
    ASSERT_DOUBLE_EQ(doc["finish"].get<double>(), test::kDragFinish);
    ASSERT_GE(doc["runs"].size(), 8u);
    for (const auto& run : doc["runs"]) {
        SCOPED_TRACE(run["name"].get<std::string>());
        test::DragConfig c;
        c.mods = modsOf(run["mods"]);
        for (int g = 0; g < 6; ++g) c.accel[g] = static_cast<float>(run["accel"][g].get<double>());
        c.time = static_cast<float>(run["time"].get<double>());
        c.script = run["driver"] == "script";
        c.nitro = run.value("nitro", false);
        c.nitroRate = run.value("nitro_rate", 0.0);
        c.aiNitroAllowed = run.value("ai_nitro_allowed", true);
        c.finish = run.value("finish", test::kDragFinish);
        if (run["driver"] == "drivepy") c.drivePyLatency = run["latency"].get<double>();
        c.timed = run["driver"] == "timed";
        if (run.contains("lane")) c.lane = std::array<float, 2>{run["lane"][0].get<float>(), run["lane"][1].get<float>()};
        const auto r = test::dragRun(c, true, doc["dt"].get<double>());
        const auto& ref = run["trace"];
        ASSERT_EQ(r.trace.size(), ref.size());
        for (std::size_t i = 0; i < ref.size(); ++i) {
            for (std::size_t f = 0; f < 11; ++f) {
                const double want = ref[i][f].get<double>();
                ASSERT_NEAR(r.trace[i][f], want, 1e-6 + 1e-8 * std::abs(want))
                    << "tick " << i << " field " << doc["fields"][f].get<std::string>();
            }
        }
        ASSERT_TRUE(r.et.has_value());
        EXPECT_NEAR(*r.et, run["et"].get<double>(), 1e-9);
        EXPECT_NEAR(r.trap, run["trap_mph"].get<double>(), 1e-6);
        EXPECT_EQ(r.jumpStart, run["jump_start"].get<bool>());
    }
}

// Stock CAR5 on the Test Track vs the original's live memory (WineRef memlog, 60 fps cap, timed upshifts): gear,
// speed cap, tach and jeep+0x4c per frame up to 20.5 s (after that the original's car falls back to the wheel-spin
// speed limit, which the port models only approximately: physics.md §6) and the ET.
TEST(PhysicsReference, TimedStockCarTracksOriginalMemory)
{
    std::ifstream in(HR_TEST_DATA_DIR "/re/physics_timed60_ref.json");
    ASSERT_TRUE(in);
    const auto doc = nlohmann::json::parse(in);
    test::DragConfig c;
    c.mods = physics::kStockMods;
    c.time = physics::playerRecordTime(0.0f);
    c.accel = {60.0f, 20.0f, 6.5f, 1.5f, 1.0f, 0.75f}; // grabCarStats(180) = CLASS_A row
    c.finish = test::kTestTrackFinish;
    c.timed = true;
    const auto r = test::dragRun(c, true);
    ASSERT_TRUE(r.et);
    EXPECT_NEAR(*r.et, doc["et"].get<double>(), 0.15);
    for (const auto& row : doc["rows"]) {
        const double t = row[0].get<double>();
        const auto it = std::ranges::min_element(r.trace, {}, [t](const auto& s) { return std::abs(s[0] - t); });
        if (t > 20.5 || std::abs((*it)[0] - t) > 0.009) continue; // speed limit; original frame-time jitter
        EXPECT_EQ((*it)[1], row[1].get<double>()) << "t " << t;
        EXPECT_NEAR((*it)[4], row[2].get<double>(), 0.05) << "cap t " << t;
        EXPECT_NEAR((*it)[3], row[3].get<double>(), 0.05) << "tach t " << t;
        EXPECT_NEAR((*it)[5], row[4].get<double>(), 0.25) << "speed t " << t;
    }
}

// Every AI opponent WineRef timed in the original at 60 fps (tests/data/re/reference_runs.json ai_runs): street
// racers by TIME, drag AIs by bracket target. All seven mods = getModValue(T) (Race_SetCarRecordTimeAndMods (0x418fb0)/cpGameStats::buildDragOpponent (0x418670)).
// Tolerances: one frame plus the PSI phase (0.1 s), except mods-1 cars (T <= 9.1, sooper threshold 65): there the
// tach right after the 2nd->3rd shift sits exactly at the threshold and frame-time jitter decides whether the AI
// shifts again at once; the same car ran 8.867 (King, single) and 8.733 (Rocco, double), so 0.2 s.
TEST(PhysicsReference, AiOpponentsMatchOriginal)
{
    std::ifstream in(HR_TEST_DATA_DIR "/re/reference_runs.json");
    ASSERT_TRUE(in.good());
    const auto doc = nlohmann::json::parse(in);
    int checked = 0;
    for (const auto& run : doc["ai_runs"]["runs"]) {
        const std::string who = run["opponent"];
        test::DragConfig c;
        double nitroRate = 0.0; // street locations 0..1 never fire nitro (cpAiVehicle::brain (0x401dc0))
        if (run.contains("time")) {
            c.time = run["time"].get<float>();
            if (run["location"] == "Lakefront") nitroRate = 30.0; // location 4: (4 - 1) * 10 (cpAiVehicle::assemble (0x401370))
        } else {
            // drag: T = target + 0.1 - (rand() % 50) * 0.01. The qualifier's T comes from its logged 1st-gear cap
            // 6.1518 = 4.95 m + 2.25 -> mod 0.788 -> T 11.09; every stage-3 draw (<= 9.1) gives mods 1.
            c.time = run["target"].get<double>() == 11.0 ? 11.09f : run["target"].get<float>();
            nitroRate = 40.0; // dragstrip location 5
        }
        c.mods = physics::Mods::uniform(physics::modValue(c.time));
        c.accel = {60.0f, 20.0f, 10.0f, 5.0f, 3.0f, 1.0f}; // free-rev only
        c.nitro = nitroRate > 0.0;
        c.nitroRate = nitroRate;
        c.finish = test::kTestTrackFinish;
        const auto r = test::dragRun(c);
        ASSERT_TRUE(r.et) << who;
        EXPECT_NEAR(*r.et, run["opp_et"].get<double>(), c.time <= 9.1f ? 0.2 : 0.1) << who;
        ++checked;
    }
    EXPECT_EQ(checked, 7);
}
