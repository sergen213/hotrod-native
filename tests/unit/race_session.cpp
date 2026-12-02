// Race rules of hr_race (docs/re/race.md §4-§8): start, results, DQs, timeout, replay determinism.
#include <gtest/gtest.h>

#include <cmath>

#include "physics_test_util.h"
#include "race/session.h"

namespace {

using namespace hr;

race::RaceSetup setupFor(float playerT, float oppT)
{
    race::RaceSetup s;
    s.type = race::RaceType::QuickRace;
    s.location = 5;
    // Synthetic carstats rows (only the free-rev tach before green depends on them).
    for (auto& row : s.carStats.accel) row = {60, 50, 45, 40, 35, 30};
    s.player.mods = physics::Mods::uniform(physics::modValue(playerT)).clamped();
    s.player.quarterTime = playerT;
    race::CarSpec o;
    o.mods = physics::Mods::uniform(physics::modValue(oppT)).clamped();
    o.quarterTime = oppT;
    s.opponent = o;
    s.opponentTime = oppT;
    return s;
}

// Legal start: brake held, 1st gear before green, release at green, shift at 85 % (45 % in 3rd, physref script).
race::TickInput legal(const race::RaceSession& r)
{
    race::TickInput in;
    in.keys = test::scriptKeys(r.player(), r.clock());
    in.keys.left = in.keys.right = false;
    return in;
}

int runToEnd(race::RaceSession& r, race::TickInput (*drive)(const race::RaceSession&), int maxTicks = 60 * 60)
{
    int n = 0;
    while (!r.leaveRequested() && n < maxTicks) {
        r.tick(drive(r));
        ++n;
    }
    return n;
}

TEST(RaceSession, GreenAfterFiveSecondsAndTreeSounds)
{
    race::RaceSession r(setupFor(13.0f, 13.0f), race::defaultTrackFacts(5));
    std::uint32_t all = 0;
    int greenTick = -1;
    for (int i = 0; i < 400 && greenTick < 0; ++i) {
        r.tick({});
        all |= r.sounds();
        if (r.started()) greenTick = i + 1;
    }
    EXPECT_NEAR(greenTick * physics::kSimDt, 5.0, 2 * physics::kSimDt); // countdown 7 s, green at 2 s left
    EXPECT_TRUE(all & race::SndRevs);
    EXPECT_TRUE(all & race::SndStart3);
    EXPECT_TRUE(all & race::SndStart1);
    EXPECT_TRUE(all & race::SndGo);
}

TEST(RaceSession, FasterPlayerWinsWithPhysicsET)
{
    race::RaceSession r(setupFor(10.0f, 18.0f), race::defaultTrackFacts(5));
    runToEnd(r, legal);
    ASSERT_TRUE(r.over());
    EXPECT_EQ(r.state(), 1);
    EXPECT_TRUE(r.lastWon());
    EXPECT_FALSE(r.jumpStart());
    // Same car and script as physics' dragRun => identical ET.
    test::DragConfig c;
    c.mods = physics::Mods::uniform(physics::modValue(10.0f)).clamped();
    c.accel = physics::grabCarStats(setupFor(10, 10).carStats, 10.0f);
    c.time = 10.0f;
    c.script = true;
    const auto ref = test::dragRun(c);
    ASSERT_TRUE(ref.et);
    EXPECT_NEAR(r.playerET(), *ref.et, 2.5 * physics::kSimDt);
    EXPECT_GT(r.oppET(), r.playerET());
    const auto res = r.result();
    EXPECT_EQ(res.outcome, game::Outcome::Win);
    EXPECT_NEAR(res.topSpeed, ref.trap, 5.0);
    EXPECT_TRUE(r.replayWanted());
}

TEST(RaceSession, SlowerPlayerLoses)
{
    race::RaceSession r(setupFor(19.0f, 9.5f), race::defaultTrackFacts(5));
    runToEnd(r, legal);
    EXPECT_EQ(r.state(), 2);
    EXPECT_FALSE(r.lastWon());
    EXPECT_GT(r.playerET(), r.oppET());
}

TEST(RaceSession, GearBeforeGreenWithoutBrakeIsRedLight)
{
    race::RaceSession r(setupFor(13.0f, 13.0f), race::defaultTrackFacts(5));
    auto jump = +[](const race::RaceSession& s) {
        race::TickInput in;
        in.keys.accel = true;
        in.keys.brake = !s.clock().started() && s.clock().countdown() > 3.0; // let go before green
        in.keys.shiftUp = s.player().gear() < 0 && s.clock().countdown() < 4.0;
        return in;
    };
    runToEnd(r, jump);
    EXPECT_TRUE(r.jumpStart());
    EXPECT_EQ(r.state(), 4);
    EXPECT_FALSE(r.replayWanted());
    EXPECT_EQ(r.result().outcome, game::Outcome::Foul);
    EXPECT_LE(r.playerET(), 0.0f); // DNF
}

TEST(RaceSession, SteeringOutOfLaneDisqualifies)
{
    race::RaceSession r(setupFor(13.0f, 13.0f), race::defaultTrackFacts(5));
    auto weave = +[](const race::RaceSession& s) {
        race::TickInput in = legal(s);
        in.keys.right = s.clock().started() && s.clock().et() > 2.0;
        return in;
    };
    runToEnd(r, weave);
    EXPECT_EQ(r.state(), 4);
    EXPECT_FALSE(r.jumpStart());
}

TEST(RaceSession, NoLaunchTimesOutAndLoses)
{
    race::RaceSetup s = setupFor(13.0f, 13.0f);
    s.opponent.reset(); // alone: the timeout fires the AI-win event against nobody
    race::RaceSession r(s, race::defaultTrackFacts(5));
    runToEnd(r, +[](const race::RaceSession&) { return race::TickInput{}; }, 60 * 50);
    EXPECT_TRUE(r.over());
    EXPECT_EQ(r.state(), 2);
    EXPECT_GT(r.playerET(), 30.0f);
}

TEST(RaceSession, ReplayReproducesTheRace)
{
    race::RaceSession r(setupFor(11.0f, 12.0f), race::defaultTrackFacts(5));
    runToEnd(r, legal);
    const float et = r.playerET(), opp = r.oppET();
    const std::uint64_t ticks = r.ticks();
    r.startReplay();
    for (std::uint64_t i = 0; i < ticks; ++i) r.tick({});
    EXPECT_TRUE(r.replay());
    EXPECT_FLOAT_EQ(r.playerET(), et);
    EXPECT_FLOAT_EQ(r.oppET(), opp);
    EXPECT_EQ(r.sounds() & race::SndWin, 0u);
}

} // namespace
