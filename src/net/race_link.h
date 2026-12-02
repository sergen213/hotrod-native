// The networked side of one multiplayer race (race type 3), handed to the race module through RaceSetup by the
// multiplayer lobby. Wraps the lobby's NetSession: Loaded gate, per-tick car state both ways, remote-car
// interpolation and the finish-time exchange (multiplayer.md §4). The race calls, in its fixed 60 Hz tick:
//   first tick:  loaded()
//   every tick:  tick(playerSim, raceGameClock, dt)   (polls the network, sends our car, advances the remote car)
//   countdown runs only while countdownMayRun()
//   local finish: localFinish(ET) / DQ: localDisqualified()       race over when over()
#pragma once

#include <memory>

#include "net/mp_race.h"
#include "net/session.h"

namespace hr::net {

class RaceLink {
public:
    explicit RaceLink(std::shared_ptr<NetSession> session) : net_(std::move(session)) {}

    bool isHost() const { return net_ && net_->isHost(); } // host = SPAWNPOINT01 (lane 0), client = lane 1

    void loaded(); // Mp_SendLoaded (0x410210), once
    // Polls the session (only race messages are consumed; lobby/chat are kept for the lobby), sends `player`.
    void tick(const physics::VehicleSim& player, double clock, double dt);

    bool countdownMayRun() const { return sync_.countdownMayRun() || peerLost_; }
    bool hasRemote() const { return remote_.hasData(); }
    const CarState& remote() const { return remote_.state(); } // interpolated; valid when hasRemote()
    std::uint32_t takeRemoteEvents() { return remote_.takeEvents(); }

    void localFinish(double et);
    void localDisqualified();
    double localET() const { return sync_.localET(); }   // -1 until finished, 100 = DQ
    double remoteET() const { return sync_.remoteET(); } // -1 until the peer finished
    bool over() const { return sync_.over(); }
    // The peer left / timed out (or its car went silent for 90 s): the race can be left; its ET stays -1.
    bool peerLost() const { return peerLost_ || remote_.dead(); }

    const std::shared_ptr<NetSession>& session() const { return net_; }

private:
    std::shared_ptr<NetSession> net_;
    MpRaceSync sync_;
    RemoteCar remote_;
    bool sentLoaded_ = false, peerLost_ = false;
};

} // namespace hr::net
