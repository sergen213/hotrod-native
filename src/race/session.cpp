#include "race/session.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "net/race_link.h"

namespace hr::race {

namespace {

// Race_ResultEvent (0x4229d0) case 1, type 6: {max, min} qualify window per bracket (stack @0x422d4d..0x422ddd).
constexpr double kQualify[5][2]{{22.0, 20.0}, {20.0, 15.0}, {15.0, 12.0}, {12.0, 0.0}, {10.0, 0.0}};
constexpr std::uint32_t kGameSounds = SndRevs | SndStart3 | SndStart2 | SndStart1 | SndGo | SndWin | SndLose |
                                      SndEngineDamage;

physics::VehicleSetup vehicleSetup(const CarSpec& c, const physics::CarStatsTable& stats, float accelTime,
                                   bool player, double nitroRate, double laneX)
{
    physics::VehicleSetup s;
    s.mods = c.mods;
    s.accel = physics::grabCarStats(stats, accelTime);
    s.quarterTime = c.quarterTime;
    s.player = player;
    s.hasNitro = c.nitroLevel != 0;
    s.nitroRpmRate = nitroRate;
    s.laneX = laneX;
    return s;
}

} // namespace

std::string levelForLocation(int location)
{
    if (location <= 0) return "TRACK_TEST_00.LVL";
    if (location >= 5) return "TRACK_DRAG_01.LVL";
    return std::format("TRACK_{:02d}.LVL", location);
}

TrackFacts defaultTrackFacts(int location)
{
    // levels.md §6: spawn-to-finish length and SPAWN1/SPAWN2 x (physics lateral = -Cine x).
    static constexpr double kLen[6]{157.480, 157.480, 164.715, 164.570, 157.480, 157.087};
    static constexpr double kX1[6]{1.1643, 0.8292, 0.9424, 1.0553, 0.9743, 1.6775};
    static constexpr double kX2[6]{-1.2270, -1.1616, -1.1616, -1.1616, -1.1616, -2.2900};
    const int l = std::clamp(location, 0, 5);
    TrackFacts t;
    t.raceLength = kLen[l];
    t.laneX = {-kX1[l], -kX2[l]};
    return t;
}

RaceSession::RaceSession(const RaceSetup& setup, const TrackFacts& track) : setup_(setup), track_(track) { reset(); }

void RaceSession::reset()
{
    const int loc = setup_.location;
    // MP: host SPAWNPOINT01, client SPAWNPOINT02 with the lane rule's d negated (race.md §7).
    lane_ = setup_.net && !setup_.net->isHost() ? 1 : 0;
    const float* lim = physics::laneLimits(loc);
    laneLim_ = lane_ ? std::array<float, 2>{lim[1], lim[0]} : std::array<float, 2>{lim[0], lim[1]};
    player_ = std::make_unique<physics::VehicleSim>(vehicleSetup(setup_.player, setup_.carStats,
        setup_.player.quarterTime, true, setup_.player.nitroLevel * 10.0, track_.laneX[static_cast<std::size_t>(lane_)]));
    ai_.reset();
    if (setup_.opponent && !setup_.net) // cpAiVehicle::assemble (0x401370) nitro rate by location; accel table from the unjittered T (Car_LoadAccelTable (0x4698b0))
        ai_ = std::make_unique<physics::VehicleSim>(vehicleSetup(*setup_.opponent, setup_.carStats,
            setup_.opponentTime > 0 ? setup_.opponentTime : setup_.opponent->quarterTime, false,
            loc < 2 ? 10.0 : (loc - 1) * 10.0, track_.laneX[1]));
    clock_ = {};
    gameTime_ = 0;
    post_ = 6.0;
    breakdownT_ = camTime_ = burn_ = 0;
    rawSpeed_ = shownSpeed_ = topSpeed_ = needle_ = 0;
    held_ = shown_ = prevSpeed_ = tachPrev_ = 0;
    rising_ = false;
    playerET_ = oppET_ = 0;
    state_ = finishCount_ = 0;
    over_ = lastWon_ = leave_ = flyover_ = false;
    firstFrame_ = true;
    jumpStart_ = touching_ = hb_ = hbPrev_ = skid_ = false;
    treeLatch_ = 0;
    ticks_ = 0;
}

bool RaceSession::replayWanted() const
{
    return !replay_ && over_ && setup_.type != RaceType::Showroom && setup_.type != RaceType::Multiplayer &&
           state_ != 4;
}

void RaceSession::startReplay()
{
    replay_ = true;
    replayPos_ = 0;
    reset();
}

void RaceSession::event(int ev)
{
    if (over_) return;
    const auto et = static_cast<float>(clock_.clock() - clock_.greenTime());
    if (auto* n = setup_.net.get()) { // type 3: the result waits for the peer's time (multiplayer.md §4)
        if (state_ != 0) return;
        if (ev == 1) {
            playerET_ = et;
            n->localFinish(et);
            lastWon_ = net::localWinsAtFinish(et, n->remoteET());
            state_ = lastWon_ ? 1 : 2;
        } else if (ev == 3 || ev == 4) {
            n->localDisqualified();
            state_ = ev;
            lastWon_ = false;
        }
        return;
    }
    auto finishRace = [&] {
        post_ = 6.0;
        over_ = true;
        camTime_ = 0;
    };
    switch (ev) {
    case 1:
        if (finishCount_ == 0) {
            lastWon_ = true;
            state_ = 1;
            ++finishCount_;
            if (setup_.type == RaceType::TestTrack) {
                over_ = true;
            } else if (setup_.type == RaceType::DragQualify) {
                const auto& w = kQualify[std::clamp(setup_.bracket, 0, 4)];
                const double d = clock_.clock() - clock_.greenTime();
                if (w[0] < d || d < w[1]) {
                    lastWon_ = false;
                    state_ = 2;
                }
                over_ = true;
            }
            if (over_) finishRace();
        } else {
            finishRace();
            sounds_ |= SndLose;
        }
        playerET_ = et;
        break;
    case 2:
        if (setup_.type == RaceType::DragQualify) break;
        if (finishCount_ == 0) {
            lastWon_ = false;
            state_ = 2;
            ++finishCount_;
        } else {
            finishRace();
            sounds_ |= SndWin;
        }
        oppET_ = et;
        break;
    case 3:
    case 4:
        if (state_ != 0) break;
        post_ = 6.0;
        over_ = true;
        state_ = ev;
        lastWon_ = false;
        sounds_ |= SndLose;
        ++finishCount_;
        break;
    case 5:
        post_ = 6.0;
        over_ = true;
        state_ = 5;
        lastWon_ = false;
        sounds_ |= SndLose;
        break;
    default: break;
    }
}

void RaceSession::endRace(int ev)
{
    if (over_) return;
    event(ev);
    event(1);
    player_->setFinished();
    if (ai_) ai_->setFinished();
}

void RaceSession::playerFinishCheck() // Race_PlayerFinishCheck 0x42b2c0
{
    if (player_->finished()) return;
    if (clock_.started() && player_->distance() >= track_.raceLength) {
        player_->setFinished();
        event(1);
    } else if (!setup_.net && clock_.clock() - clock_.greenTime() > physics::kRaceTimeout) {
        endRace(2); // not in type 3
    }
}

void RaceSession::aiFinishCheck() // Race_AiFinishCheck 0x401b80
{
    if (!ai_ || ai_->finished()) return;
    if (clock_.started() && ai_->distance() >= track_.raceLength) {
        ai_->setFinished();
        event(2);
    } else if (clock_.clock() - clock_.greenTime() > physics::kRaceTimeout) {
        event(1); // (ev 0 first when nobody finished: a no-op)
        ai_->setFinished();
        if (!over_) endRace(2);
    }
}

void RaceSession::tick(const TickInput& live, double dt)
{
    if (replay_ && replayPos_ >= recorded_.size()) { // Replay_IsPlaybackDone (0x467720): playback done -> Race_RestartForReplay (0x4230d0) again
        replayPos_ = 0;
        reset();
    }
    if (replay_ && live.skip) leave_ = true; // Race_UpdateFrame (0x41d3a0): Skip in the replay -> Race_ProcessResults (0x423160)
    TickInput in = replay_ ? recorded_[replayPos_++] : live;
    if (!replay_) recorded_.push_back(in);
    sounds_ = 0;
    ++ticks_;
    gameTime_ += dt;

    net::RaceLink* const link = replay_ ? nullptr : setup_.net.get();
    if (firstFrame_ && setup_.type != RaceType::TestTrack) sounds_ |= SndRevs;
    if (firstFrame_ && link) link->loaded();
    firstFrame_ = false;
    // HUD countdown Hud_UpdateCountdownLights (0x427820) (green inside), then the countdown, gated by the flyover camera (and in MP by
    // the peer's Loaded, Race_UpdateMpCountdownSync (0x4244c0)).
    clock_.tick(dt, !flyover_ && (!link || link->countdownMayRun()));
    using L = physics::RaceClock::Lights;
    const L lights = clock_.lights();
    const int step = lights == L::Amber1 ? 1 : lights == L::Amber2 ? 2 : lights == L::Amber3 ? 3
                   : (lights == L::Green || lights == L::Outro || lights == L::Hidden) ? 4 : 0;
    for (; treeLatch_ < step; ++treeLatch_) {
        static constexpr std::uint32_t kTree[4]{SndStart3, SndStart2, SndStart1, SndGo};
        sounds_ |= kTree[treeLatch_];
    }

    if (over_ && post_ > 0.0) {
        post_ -= dt;
        if (post_ < 0.0) {
            post_ = 0;
            leave_ = true;
        }
    }
    if (player_->brokenDown() && !player_->finished()) {
        breakdownT_ += dt;
        if (breakdownT_ >= 6.0) endRace(5); // k_BreakdownEndRaceTime [0x477e08]
    }

    player_->beginFrame(dt);
    if (ai_) ai_->beginFrame(dt);

    // Player: Skip key, Race_UpdatePlayerInput (0x4214f0) input, finish/timeout check, Car_Update (0x469930).
    const double startLast = track_.startCamFrames;
    if (in.skip && !replay_) {
        if (!over_ && state_ != 3 && camTime_ < startLast) camTime_ = startLast;
        else if (over_ && setup_.type != RaceType::Multiplayer) {
            leave_ = true;
            camTime_ = 1000.0;
        }
    }
    const bool started = clock_.started();
    physics::playerInput(*player_, in.keys, started);
    hb_ = !(!in.keys.brake && !player_->finished() && (started || player_->gear() != -1)) || player_->brokenDown();
    if (player_->events() & physics::EvJumpStart) {
        jumpStart_ = true;
        endRace(4);
    }
    playerFinishCheck();
    player_->update(started, over_, laneLim_.data());
    const std::uint32_t pe = player_->events();
    if (pe & physics::EvOutOfLane) endRace(4);
    if (pe & (physics::EvShiftUp | physics::EvShiftDown)) sounds_ |= SndShift;
    if (pe & physics::EvNitroOn) sounds_ |= SndNitro;
    if (pe & physics::EvLaunch) sounds_ |= SndLaunch;
    // cpVehiclePhysics::handbrake (0x468f80): brake squeal on a new handbrake above 5 units/s, skid flag above 2 (or with nitro).
    const double v = std::abs(player_->speed());
    if (hb_ && !hbPrev_ && v > 5.0) sounds_ |= v < 12.0 ? SndBrakeSoft : v < 20.0 ? SndBrakeMedium : SndBrakeHard;
    skid_ = (hb_ && v > 2.0) || player_->nitroActive();
    hbPrev_ = hb_;
    if (player_->nitroActive()) burn_ = std::min(2.0, burn_ + dt);
    if (pe & physics::EvNitroOff) burn_ = 2.0;

    // Career wear (cpCarStats::heartBeat (0x408850)) for street and drag races once the countdown is over.
    const bool wearRace = setup_.type == RaceType::Street || setup_.type == RaceType::DragQualify ||
                          setup_.type == RaceType::DragStage;
    if (wearRace && !player_->brokenDown() && !player_->finished() && clock_.countdown() == 0.0) {
        bool broke = false;
        if (replay_) broke = in.broke;
        else if (setup_.heartbeat) broke = setup_.heartbeat(gameTime_);
        if (!replay_) recorded_.back().broke = broke;
        if (broke) {
            player_->setBrokenDown();
            sounds_ |= SndEngineDamage;
        }
    }

    if (ai_) {
        aiFinishCheck();
        physics::aiDrive(*ai_, started, over_,
                         setup_.type == RaceType::QuickRace || setup_.location > 1);
        ai_->update(started, over_);
        if (physics::carsTouch(*player_, *ai_) && !ai_->hitOpponent()) { // Race_OnPlayerHitOpponent (0x46bd70)
            ai_->setHitOpponent();
            sounds_ |= SndCrash;
            if (started) endRace(3);
        }
    }

    if (link) {
        link->tick(*player_, gameTime_, dt);
        if (link->remoteET() > 0.0) oppET_ = static_cast<float>(link->remoteET());
        if (!over_ && (link->over() || (player_->finished() && link->peerLost()))) {
            if (state_ == 1 || state_ == 2) {
                lastWon_ = net::localWinsAtFinish(playerET_, link->remoteET());
                state_ = lastWon_ ? 1 : 2;
                sounds_ |= lastWon_ ? SndWin : SndLose;
            } else {
                sounds_ |= SndLose;
            }
            over_ = true;
            post_ = 6.0;
            camTime_ = 0;
        }
    }

    // HUD tach needle and speedo, Hud_Update (0x426dc0) 0x427367..0x427679 (race.md §8). The needle creeps +3/s (k_TachCreepRate 0x4796f8)
    // toward 95 while the tach holds steady in gear 4+; while it creeps and the speed is steady (< 0.1 change), the
    // speedo shows 0.2 * (needle - tach) on top (Hud_Update+0x840 0x427600).
    const double tach = player_->tachPercent(started);
    bool creep = false;
    if (!replay_ && player_->gear() > 3) {
        if (tach > tachPrev_ || tachPrev_ - tach >= 1.0 || tach >= 95.0) needle_ = tach;
        else if (needle_ < 95.0) {
            creep = true;
            needle_ += dt * 3.0;
        }
        tachPrev_ = tach;
    } else {
        needle_ = tach;
    }
    double target = v * 3.33; // k_SpeedoVelocityScale 0x4797e0
    if (in.keys.accel && !player_->finished()) target = std::max(target, held_); // never drops while accelerating
    if (target > held_) {
        held_ = target;
        rising_ = true;
    } else if (target < held_) {
        if (!rising_) held_ = target;
        else if (target < held_ - 5.0) { // 0x4796d0: after a rise, drops of up to 5 are held
            held_ = target;
            rising_ = false;
        }
    }
    if (held_ <= rawSpeed_) rawSpeed_ = held_;
    else rawSpeed_ += std::max((held_ - rawSpeed_) * dt * 30.0, 0.1); // k_RaceTimeout30 0x477270, 0x477dc8
    double s = rawSpeed_;
    if ((v < 10.0 && hb_) || !started || s < 1.0) s = 0;
    if (replay_ || !creep || std::abs(s - prevSpeed_) >= 0.1) shown_ = s;
    else if (needle_ - tach > 0) shown_ = (needle_ - tach) * 0.2 + s;
    prevSpeed_ = s;
    shownSpeed_ = shown_ * 1.8; // k_SpeedoDisplayScale 0x4797d8
    topSpeed_ = std::max(topSpeed_, shownSpeed_);

    // Camera_UpdateFlyover (0x41c330): flyover / ENDCAM key time (not in states 3 and 4).
    if (state_ != 3 && state_ != 4) {
        camTime_ += dt * 30.0;
        const double last = over_ ? track_.endCamFrames : startLast;
        if (camTime_ < last) {
            flyover_ = true;
        } else {
            camTime_ = last;
            flyover_ = false;
        }
    }
    if (replay_) sounds_ &= ~kGameSounds;
}

game::RaceResult RaceSession::result() const
{
    game::RaceResult r;
    int s = state_;
    if (setup_.type == RaceType::Street && (s == 4 || s == 0)) s = 2; // Race_ProcessResults (0x423160) case 2
    r.outcome = static_cast<Outcome>(s);
    r.playerET = playerET_;
    r.oppET = oppET_;
    r.topSpeed = topSpeed_;
    return r;
}

} // namespace hr::race
