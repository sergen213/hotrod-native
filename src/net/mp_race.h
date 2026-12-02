// Multiplayer race glue (race type 3) for RaceMode and the lobby screen, following HotRod.exe:
//   RemoteCar   — cpJeepNet (vtable vt_cpJeepNet 0x4798ec): the remote car is not simulated, it replays received CarState
//                 snapshots interpolated on the sender's clock; silent for 90 s -> dead (2700 frame units).
//   MpRaceSync  — countdown gate Race_UpdateMpCountdownSync (0x4244c0) (race waits for the peer's Loaded), finish exchange
//                 Mp_SendFinishTime (0x424760)/Mp_OnFinishTime (0x424900), race over when both ETs are known.
//   rules       — Race_ResultEvent (0x4229d0) ev 1/4, Race_ProcessResults (0x423160) case 3 tally, lobby winner / bet (multilobby §5).
#pragma once

#include <cstdint>
#include <deque>
#include <string>

#include "net/protocol.h"
#include "physics/vehicle.h"

namespace hr::net {

inline constexpr double kDqTime = 100.0;      // ET sent on disqualification (0x40590000)
inline constexpr double kDnfTime = 90.0;      // k_MpDnfTime [0x477e28]: ET above this = DNF / no result
inline constexpr double kRemoteDeadAfter = 90.0; // 2700 / 30 s without snapshots (k_RemoteDeadAfter 0x479928)

// Snapshot of the local car for sending (events: physics::Event bits fired this tick).
CarState captureCar(const physics::VehicleSim& car, double clock);

class RemoteCar {
public:
    static constexpr double kDelay = 0.05; // render this far behind the newest snapshot (absorbs jitter)

    void push(const CarState& s);   // in arrival order
    void advance(double dt);        // local frame time
    const CarState& state() const { return cur_; } // interpolated pose (events always 0; use takeEvents)
    std::uint32_t takeEvents();     // physics::Event bits received since the previous call (nitro sound etc.)
    bool hasData() const { return !buf_.empty(); }
    bool dead() const { return silence_ > kRemoteDeadAfter; }

private:
    void sample();
    std::deque<CarState> buf_;
    CarState cur_;
    double renderClock_ = 0, silence_ = 0;
    std::uint32_t events_ = 0;
};

class MpRaceSync {
public:
    void remoteLoaded() { remoteLoaded_ = true; }
    // Race_UpdateMpCountdownSync (0x4244c0): the countdown (race+0x290) is frozen until every remote player reported Loaded.
    bool countdownMayRun() const { return remoteLoaded_; }

    // ev 1 (local finish) / ev 4 (local DQ: ET 100). Returns the ET to send with NetSession::sendFinish.
    double localFinish(double et) { return localET_ = et; }
    double localDisqualified() { return localET_ = kDqTime; }
    void remoteFinish(double et) { remoteET_ = et; }

    double localET() const { return localET_; }   // local finish time, -1 = not finished (cpHarleyGame +0x2c8)
    double remoteET() const { return remoteET_; } // remote finish time (cpHarleyGame +0x2d0)
    bool over() const { return localET_ > 0 && remoteET_ > 0; } // race-over flag (cpHarleyGame +0x29c) in Race_UpdateMpCountdownSync (0x4244c0)

private:
    bool remoteLoaded_ = false;
    double localET_ = -1, remoteET_ = -1;
};

// Race_ResultEvent (0x4229d0) ev 1: the local player wins at its finish if the remote has not finished or is slower.
bool localWinsAtFinish(double localET, double remoteET);

enum class MpTally { Win, Loss, NoResult };
// Race_ProcessResults (0x423160) case 3 (g_MpLocalWins (0x4a07fc) / 0800 / 0804): either time <= 90 -> remote <= local is a loss, else a win.
MpTally mpTally(double localET, double remoteET);

// Lobby winner banner +0x3e5c: 1 local, 2 remote (ties -> 2), 0 when both times > 90.
int lobbyWinner(double localET, double remoteET);

// Lobby bet: (min(local tier, remote tier) + 1) * 25 dollars, tiers = game::respectLevelFor(rep) (Profile_UpdateRespectLevel (0x4605c0));
// paid to the winner only (the loser pays nothing).
int mpBet(int localTier, int remoteTier);

// Race-end chat time "%2i.%02i" (Race_ProcessResults (0x423160)): times < 0 count as 30.0, value truncated to centiseconds.
std::string mpTimeText(double et);

} // namespace hr::net
