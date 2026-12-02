// Race type 3 over a real loopback NetSession pair (multiplayer.md §4): Loaded gate, lanes, finish-time exchange.
#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include <unistd.h>

#include "net/race_link.h"
#include "physics_test_util.h"
#include "race/session.h"

namespace {

using namespace hr;

race::RaceSetup mpSetup(float t, std::shared_ptr<net::RaceLink> link)
{
    race::RaceSetup s;
    s.type = race::RaceType::Multiplayer;
    s.location = 5;
    for (auto& row : s.carStats.accel) row = {60, 50, 45, 40, 35, 30};
    s.player.mods = physics::Mods::uniform(physics::modValue(t)).clamped();
    s.player.quarterTime = t;
    s.opponent = race::CarSpec{};
    s.net = std::move(link);
    return s;
}

race::TickInput legal(const race::RaceSession& r)
{
    race::TickInput in;
    in.keys = test::scriptKeys(r.player(), r.clock());
    in.keys.left = in.keys.right = in.keys.nitro = false;
    in.keys.amount = 1.0;
    return in;
}

TEST(RaceMultiplayer, FasterHostWinsAndBothSeeTheOtherTime)
{
    auto host = std::make_shared<net::NetSession>(), client = std::make_shared<net::NetSession>();
    std::uint16_t port = 0;
    for (int i = 0; i < 50 && !port; ++i) {
        const auto p = static_cast<std::uint16_t>(31000 + (getpid() * 11 + i * 137) % 29000);
        if (host->host("Alice", p)) port = p;
    }
    ASSERT_NE(port, 0);
    ASSERT_TRUE(client->join("127.0.0.1", port, "Bob"));
    for (int i = 0; i < 3000 && !(host->hasPeer() && client->hasPeer()); ++i) {
        host->poll();
        client->poll();
        net::NetEvent e;
        while (host->nextEvent(e)) {}
        while (client->nextEvent(e)) {}
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(host->hasPeer() && client->hasPeer());

    race::RaceSession a(mpSetup(12.0f, std::make_shared<net::RaceLink>(host)), race::defaultTrackFacts(5));
    race::RaceSession b(mpSetup(15.0f, std::make_shared<net::RaceLink>(client)), race::defaultTrackFacts(5));
    EXPECT_EQ(a.playerLane(), 0);
    EXPECT_EQ(b.playerLane(), 1);
    EXPECT_EQ(a.opponent(), nullptr); // the remote car is not simulated

    int n = 0;
    for (; n < 60 * 60 && !(a.leaveRequested() && b.leaveRequested()); ++n) {
        if (!a.leaveRequested()) a.tick(legal(a));
        if (!b.leaveRequested()) b.tick(legal(b));
        if (n % 30 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(a.leaveRequested() && b.leaveRequested()) << n;
    EXPECT_EQ(a.state(), 1);
    EXPECT_EQ(b.state(), 2);
    EXPECT_GT(a.playerET(), 0.0f);
    EXPECT_LT(a.playerET(), b.playerET());
    EXPECT_NEAR(a.oppET(), b.playerET(), 1e-3);
    EXPECT_NEAR(b.oppET(), a.playerET(), 1e-3);
    EXPECT_FALSE(a.replayWanted());
}

} // namespace
