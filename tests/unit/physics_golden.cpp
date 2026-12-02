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
