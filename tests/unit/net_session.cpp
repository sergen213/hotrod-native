#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <thread>

#include <unistd.h>

#include "net/mp_race.h"
#include "net/session.h"

using namespace hr::net;

namespace {

LobbyState sampleLobby() {
    LobbyState l;
    l.name = "Alice";
    l.ready = true;
    l.track = 5;
    l.isHost = true;
    l.notifyGameSpy = true;
    l.car.cmx = "CARK_01";
    l.car.color = {0.1f, 0.2f, 0.3f};
    l.car.gloss = 3;
    l.car.decal = "flames.tga";
    l.car.mods = {0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f};
    l.car.quarterTime = 12.5f;
    l.car.nitroLevel = 2;
    l.betTier = 3;
    l.rep = 61;
    return l;
}

// Hosts on a free port (TCP + UDP discovery share it).
std::uint16_t hostAnywhere(NetSession& s, const std::string& name) {
    for (int i = 0; i < 50; ++i) {
        const auto port = static_cast<std::uint16_t>(30000 + (getpid() * 7 + i * 131) % 30000);
        if (s.host(name, port)) return port;
    }
    return 0;
}

// Polls both sessions until `done` (events are handed to `on`) or 3 s pass.
bool pump(std::initializer_list<NetSession*> ss, const std::function<void(NetSession&, const NetEvent&)>& on,
          const std::function<bool()>& done) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < end) {
        for (auto* s : ss) {
            s->poll();
            NetEvent e;
            while (s->nextEvent(e)) on(*s, e);
        }
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

// The host answers discovery from its own poll(); in-process it has to be pumped while the browser waits.
std::size_t browse(LanBrowser& b, NetSession& host, std::uint16_t port) {
    b.query("127.0.0.1", port);
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
    while (std::chrono::steady_clock::now() < end) {
        host.poll();
        b.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return b.sessions().size();
}

} // namespace

TEST(NetProtocol, RoundTripsAndRejectsTruncation) {
    const LobbyState l = sampleLobby();
    const auto b = encode(l);
    ASSERT_EQ(decodeLobby(b), l);
    for (std::size_t n = 0; n < b.size(); ++n) EXPECT_FALSE(decodeLobby({b.data(), n})) << n;

    CarState c;
    c.clock = 3.25;
    c.distance = 101.5f;
    c.gear = 3;
    c.flags = CarState::Nitro | CarState::Launched;
    c.events = 0x41;
    EXPECT_EQ(decodeCarState(encode(c)), c);

    // Overlong names are cut like the original strncpy(…, 0x20) / (…, 0x40) arrays.
    const auto chat = decodeChat(encode(ChatLine{std::string(40, 'n'), std::string(100, 't')}));
    ASSERT_TRUE(chat);
    EXPECT_EQ(chat->name.size(), kNameMax);
    EXPECT_EQ(chat->text.size(), kChatMax);
}

TEST(NetRules, OriginalResultLogic) {
    EXPECT_TRUE(localWinsAtFinish(11.0, -1.0)); // remote still racing
    EXPECT_FALSE(localWinsAtFinish(11.0, 11.0));
    EXPECT_EQ(mpTally(11.0, 12.0), MpTally::Win);
    EXPECT_EQ(mpTally(11.0, 11.0), MpTally::Loss);     // ties count as a loss
    EXPECT_EQ(mpTally(kDqTime, 12.0), MpTally::Loss);
    EXPECT_EQ(mpTally(kDqTime, kDqTime), MpTally::NoResult);
    EXPECT_EQ(lobbyWinner(11.0, 11.0), 2);
    EXPECT_EQ(lobbyWinner(kDqTime, kDqTime), 0);
    EXPECT_EQ(betTier(19), 0);
    EXPECT_EQ(betTier(70), 4);
    EXPECT_EQ(mpBet(4, 2), 75);
    EXPECT_EQ(mpTimeText(12.345), "12.34");
    EXPECT_EQ(mpTimeText(9.5), " 9.50");
    EXPECT_EQ(mpTimeText(-1.0), "30.00");
}

TEST(NetSession, LoopbackLobbyAndScriptedRace) {
    NetSession host, client, third;
    const std::uint16_t port = hostAnywhere(host, "Alice");
    ASSERT_NE(port, 0);
    EXPECT_EQ(host.sessionName(), "Alice's Game");

    // Get sessions (unicast query to loopback; the UI broadcasts).
    LanBrowser browser;
    ASSERT_EQ(browse(browser, host, port), 1u);
    const auto& found = browser.sessions();
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].name, "Alice's Game");
    EXPECT_EQ(found[0].port, port);

    LobbyState hostSeen, clientSeen;
    ChatLine chatSeen;
    bool hostJoined = false, clientJoined = false, started = false, rejected = false;
    MpRaceSync hostSync, clientSync;
    RemoteCar hostRemote, clientRemote;
    auto on = [&](NetSession& s, const NetEvent& e) {
        const bool isHost = &s == &host;
        MpRaceSync& sync = isHost ? hostSync : clientSync;
        switch (e.kind) {
        case NetEvent::Kind::PeerJoined: (isHost ? hostJoined : clientJoined) = true; break;
        case NetEvent::Kind::Lobby: (isHost ? hostSeen : clientSeen) = e.lobby; break;
        case NetEvent::Kind::Chat: chatSeen = e.chat; break;
        case NetEvent::Kind::StartRace: started = true; break;
        case NetEvent::Kind::Rejected: rejected = &s == &third && e.reason == RejectReason::Full; break;
        case NetEvent::Kind::Loaded: sync.remoteLoaded(); break;
        case NetEvent::Kind::Car: (isHost ? hostRemote : clientRemote).push(e.car); break;
        case NetEvent::Kind::Finish: sync.remoteFinish(e.et); break;
        default: break;
        }
    };

    ASSERT_TRUE(client.join("127.0.0.1", port, "Bob"));
    ASSERT_TRUE(pump({&host, &client}, on, [&] { return hostJoined && clientJoined; }));
    EXPECT_EQ(host.peerName(), "Bob");
    EXPECT_EQ(client.peerName(), "Alice");
    EXPECT_EQ(client.sessionName(), "Alice's Game");
    EXPECT_EQ(browse(browser, host, port), 0u); // full sessions do not answer

    // A third player is refused (original: kicked with message 6, back to the main menu).
    ASSERT_TRUE(third.join("127.0.0.1", port, "Carl"));
    ASSERT_TRUE(pump({&host, &client, &third}, on, [&] { return rejected; }));
    EXPECT_EQ(third.role(), Role::None);
    EXPECT_TRUE(host.hasPeer());

    // Lobby state both ways, chat.
    const LobbyState hostLobby = sampleLobby();
    LobbyState clientLobby;
    clientLobby.name = "Bob";
    clientLobby.ready = true;
    host.sendLobby(hostLobby);
    client.sendLobby(clientLobby);
    client.sendChat({"Bob", "ready when you are"});
    ASSERT_TRUE(pump({&host, &client}, on,
                     [&] { return clientSeen == hostLobby && hostSeen == clientLobby && !chatSeen.text.empty(); }));
    EXPECT_EQ(chatSeen.name, "Bob");
    EXPECT_EQ(chatSeen.text, "ready when you are");

    // RACE!! (host only) -> both load -> countdown gated on the peer's Loaded.
    client.sendStartRace(); // ignored: not host
    host.sendStartRace();
    ASSERT_TRUE(pump({&host, &client}, on, [&] { return started; }));
    host.sendLoaded();
    client.sendLoaded();

    struct Side {
        NetSession* s;
        MpRaceSync* sync;
        double accel;
        double clock = 0, dist = 0, v = 0, raceT = 0;
        int countdown = 180; // 3 s tree at 60 Hz
        bool finished = false;
    };
    Side sides[2] = {{&host, &hostSync, 9.0}, {&client, &clientSync, 8.0}}; // Alice's car is quicker
    constexpr double dt = 1.0 / 60.0, kLength = 157.087;
    double maxErr = 0;
    int ticks = 0;
    for (; ticks < 3000 && !(hostSync.over() && clientSync.over()); ++ticks) {
        for (Side& sd : sides) {
            sd.clock += dt;
            if (sd.countdown > 0) {
                if (sd.sync->countdownMayRun()) --sd.countdown;
            } else if (!sd.finished) {
                sd.v += sd.accel * dt;
                sd.dist += sd.v * dt;
                sd.raceT += dt;
                if (sd.dist >= kLength) {
                    sd.finished = true;
                    sd.s->sendFinish(sd.sync->localFinish(sd.raceT));
                }
            }
            CarState c;
            c.clock = sd.clock;
            c.distance = static_cast<float>(sd.dist);
            c.speed = static_cast<float>(sd.v);
            c.flags = sd.finished ? CarState::Finished : 0;
            sd.s->sendCar(c);
        }
        for (NetSession* s : {&host, &client}) {
            s->poll();
            NetEvent e;
            while (s->nextEvent(e)) on(*s, e);
        }
        hostRemote.advance(dt);
        clientRemote.advance(dt);
        if (hostRemote.hasData()) maxErr = std::max(maxErr, std::abs(hostRemote.state().distance - sides[1].dist));
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    ASSERT_TRUE(hostSync.over() && clientSync.over()) << "ticks " << ticks;

    // Both machines agree on both times and on the result.
    EXPECT_EQ(hostSync.localET(), clientSync.remoteET());
    EXPECT_EQ(clientSync.localET(), hostSync.remoteET());
    EXPECT_LT(hostSync.localET(), hostSync.remoteET());
    EXPECT_EQ(mpTally(hostSync.localET(), hostSync.remoteET()), MpTally::Win);
    EXPECT_EQ(mpTally(clientSync.localET(), clientSync.remoteET()), MpTally::Loss);
    EXPECT_EQ(lobbyWinner(hostSync.localET(), hostSync.remoteET()), 1);
    EXPECT_EQ(lobbyWinner(clientSync.localET(), clientSync.remoteET()), 2);
    EXPECT_NEAR(hostSync.localET(), std::sqrt(2 * kLength / 9.0), 0.05);
    // The interpolated remote car follows the real one (render delay 0.05 s at < 60 units/s).
    EXPECT_LT(maxErr, 6.0);
    int settle = 0; // let the remote car catch up with the render delay
    pump({&host, &client}, on, [&] { hostRemote.advance(dt); return ++settle > 20; });
    EXPECT_NEAR(hostRemote.state().distance, sides[1].dist, 0.5);

    // Client leaves: host is listed again. Then the host leaves: the client becomes host (MIGRATEHOST).
    bool left = false;
    client.close();
    ASSERT_TRUE(pump({&host}, [&](NetSession&, const NetEvent& e) { left |= e.kind == NetEvent::Kind::PeerLeft; },
                     [&] { return left; }));
    EXPECT_EQ(browse(browser, host, port), 1u);

    NetSession bob;
    bool joined = false, migrated = false;
    ASSERT_TRUE(bob.join("127.0.0.1", port, "Bob"));
    ASSERT_TRUE(pump({&host, &bob}, [&](NetSession& s, const NetEvent& e) {
        joined |= &s == &bob && e.kind == NetEvent::Kind::PeerJoined;
    }, [&] { return joined && host.hasPeer(); }));
    host.close();
    ASSERT_TRUE(pump({&bob}, [&](NetSession&, const NetEvent& e) { migrated |= e.kind == NetEvent::Kind::BecameHost; },
                     [&] { return migrated; }));
    EXPECT_TRUE(bob.isHost());
    EXPECT_EQ(bob.sessionName(), "Bob's Game");
}
