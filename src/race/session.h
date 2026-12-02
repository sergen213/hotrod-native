// One drag race as cpHarleyGame (HotRod.exe g_RaceGame (0x4bd0ac)) runs it, without rendering or audio: christmas tree,
// player/AI vehicles, finish and timeout checks, the result state machine (Race_ResultEvent (0x4229d0) / Race_EndRace (0x423080)), lane /
// jump-start / contact / breakdown rules, the HUD speedo/tach values, the flyover camera time that gates the
// countdown, the post-race timer and an exact deterministic replay. docs/re/race.md, physics.md, screens/hud.md.
//
// tick() is one fixed 60 Hz simulation step in the original frame order (Race_UpdateFrame (0x41d3a0)):
//   clock + tree (green) -> countdown/post/breakdown timers -> IVP step (beginFrame) -> player input + finish/timeout
//   check + update -> breakdown heartbeat -> AI finish/timeout check + brain + update -> opponent contact ->
//   speedo/tach (HUD Hud_Update (0x426dc0)) -> flyover camera time (Camera_UpdateFlyover (0x41c330)).
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <glm/vec3.hpp>

#include "game/career.h"
#include "physics/vehicle.h"

namespace hr::net {
class RaceLink;
}

namespace hr::race {

using game::Outcome;
using game::RaceType;

// One car as the race builds it (car record 0xF0: time, nitro level, mods; visual: CMX, paint, rims).
struct CarSpec {
    std::string cmx = "CARA_01";      // gGenCarInfo CAR_CMX
    glm::vec3 color{0.75f, 0.1f, 0.1f};
    int gloss = 1;                    // paint type 0..3
    std::string decal;                // paintshop decal TGA name ("" none)
    std::string rims = "Stock_B";     // Tires.ini name
    physics::Mods mods;               // already clamped
    float quarterTime = 17.0f;        // record +0 (player: hp*700+180 cpCarStats::getGarageHorsepower (0x406360); AI: target ET)
    int nitroLevel = 0;               // record +0x290 (ENGINE_17 installed / random)
};

struct RaceSetup {
    RaceType type = RaceType::QuickRace;
    int location = 5; // 0..5 (race.md §2)
    std::string level; // level file override (showroom AUTOSALES.LVL / SHOWROOM.LVL); empty = levelForLocation
    CarSpec player;
    std::optional<CarSpec> opponent;
    float opponentTime = 0.0f; // unjittered T (gGameStats+0x108): AI accel table; opponent->quarterTime is jittered
    int bracket = 0;           // drag qualify window (type 6)
    physics::CarStatsTable carStats; // cfg/carstats.ini (free-rev accel tables)
    int burnoutPick = 0;       // cpJeep::init (0x4293d0) rand() % 3: BURNOUT1..3.WAV
    // Career wear cpCarStats::heartBeat (0x408850) on the current car, called with the race clock; true = a part blew.
    std::function<bool(double now)> heartbeat;
    // Multiplayer (type 3): the lobby's link to the peer; the opponent is the remote car (not simulated).
    std::shared_ptr<net::RaceLink> net;
};

// "TRACK_DRAG_01.LVL" etc. (cpGameStats::getTrackLevelName (0x4183a0)).
std::string levelForLocation(int location);

// Track facts the logic needs (from the LVL, docs/re/levels.md §6).
struct TrackFacts {
    double raceLength = 157.087;       // spawn -> finish plane
    std::array<double, 2> laneX{-1.6775, 2.29}; // physics lateral frame (+ = left = -Cine x) of SPAWNPOINT01/02
    double startCamFrames = 0;         // STARTCAM last key (key frames)
    double endCamFrames = 0;           // ENDCAM last key
};
TrackFacts defaultTrackFacts(int location); // table of levels.md §6 (headless tests)

// Game sounds of g_GameSounds (0x4a0358) and car slots fired during one tick (bit = 1 << id).
enum Sound : std::uint32_t {
    SndRevs = 1u << 0, SndStart3 = 1u << 1, SndStart2 = 1u << 2, SndStart1 = 1u << 3, SndGo = 1u << 4,
    SndWin = 1u << 5, SndLose = 1u << 6, SndEngineDamage = 1u << 7,
    SndShift = 1u << 8, SndNitro = 1u << 9, SndLaunch = 1u << 10, SndCrash = 1u << 11,
    SndBrakeSoft = 1u << 12, SndBrakeMedium = 1u << 13, SndBrakeHard = 1u << 14,
};

struct TickInput {
    physics::PlayerKeys keys;
    bool skip = false;        // Skip Key (0x23) held
    bool broke = false;       // recorded career part blow (replay bit 7); ignored live
};

class RaceSession {
public:
    RaceSession(const RaceSetup& setup, const TrackFacts& track);

    void tick(const TickInput& in, double dt = physics::kSimDt);

    // --- replay (Race_ProcessResults (0x423160) -> cpHarleyCam::toggleReplay (0x41b140) + Race_RestartForReplay (0x4230d0)) ---------------------------------------------
    // True once the race wants to leave (post timer expired / skip after the finish / skip in the replay).
    bool leaveRequested() const { return leave_; }
    // Race_ProcessResults (0x423160) decision: start the replay instead of leaving (single player, finished, not state 4).
    bool replayWanted() const;
    void startReplay(); // re-simulates the recorded inputs exactly; loops at the end
    bool replay() const { return replay_; }

    // --- state ---------------------------------------------------------------------------------------------
    const RaceSetup& setup() const { return setup_; }
    const TrackFacts& track() const { return track_; }
    const physics::RaceClock& clock() const { return clock_; }
    const physics::VehicleSim& player() const { return *player_; }
    const physics::VehicleSim* opponent() const { return ai_.get(); }
    net::RaceLink* net() const { return setup_.net.get(); }
    int playerLane() const { return lane_; } // 0 SPAWNPOINT01, 1 SPAWNPOINT02 (MP client)
    bool hasOpponent() const { return ai_ || setup_.net; }
    bool oppFinished() const { return ai_ ? ai_->finished() : oppET_ > 0.0f; }
    bool started() const { return clock_.started(); }
    bool over() const { return over_; }          // race-over flag (cpHarleyGame +0x29c)
    int state() const { return state_; }         // result state, race.md §6 (cpHarleyGame +0x32c)
    double postTimer() const { return post_; }   // post-finish timer (cpHarleyGame +0x288)
    double gameTime() const { return gameTime_; }
    float playerET() const { return playerET_; } // g_PlayerET (0x4a07d0)
    float oppET() const { return oppET_; }       // g_OpponentET (0x4a07cc)
    bool lastWon() const { return lastWon_; }    // g_LastRaceWon (0x4a07d4)
    double topSpeed() const { return topSpeed_; }
    double speedo() const { return shownSpeed_; } // displayed value (smoothed * 1.8)
    double needle() const { return needle_; }     // tach needle 0..100
    double nitroBurn() const { return burn_; }    // nitro burn time left, for the boost LEDs (vehicle +0x188)
    double camTime() const { return camTime_; }   // flyover / ENDCAM key time (cpHarleyCam +0x3d0)
    bool flyover() const { return flyover_; }     // flyover camera active (cpHarleyCam +0x3c8)
    bool jumpStart() const { return jumpStart_; }
    std::uint32_t sounds() const { return sounds_; } // fired this tick
    bool playerHandbrake() const { return hb_; }  // handbrake applied this tick (skid / brake light)
    bool playerSkid() const { return skid_; }     // skid flag, drives skid smoke (vehicle +0x344)
    std::uint64_t ticks() const { return ticks_; }

    game::RaceResult result() const;

private:
    void reset();
    void event(int ev);   // Race_ResultEvent (0x4229d0)
    void endRace(int ev); // Race_EndRace (0x423080)
    void playerFinishCheck();
    void aiFinishCheck();

    RaceSetup setup_;
    TrackFacts track_;
    physics::RaceClock clock_;
    std::unique_ptr<physics::VehicleSim> player_, ai_;
    std::vector<TickInput> recorded_;
    std::size_t replayPos_ = 0;
    bool replay_ = false;

    double gameTime_ = 0, post_ = 6.0, breakdownT_ = 0, camTime_ = 0, burn_ = 0;
    double rawSpeed_ = 0, shownSpeed_ = 0, topSpeed_ = 0, needle_ = 0;
    double held_ = 0, shown_ = 0, prevSpeed_ = 0, tachPrev_ = 0; // HUD speedo hold, shown, previous speed, previous tach (HUD +0x90, +0xb8, +0xa8, +0xb0)
    bool rising_ = false;                                       // HUD speedo rising flag (HUD +0x98)
    float playerET_ = 0, oppET_ = 0;
    int state_ = 0, finishCount_ = 0;
    bool over_ = false, lastWon_ = false, leave_ = false, flyover_ = false, firstFrame_ = true;
    bool jumpStart_ = false, touching_ = false, hb_ = false, hbPrev_ = false, skid_ = false;
    std::uint32_t sounds_ = 0;
    int treeLatch_ = 0, lane_ = 0;
    std::array<float, 2> laneLim_{};
    std::uint64_t ticks_ = 0;
};

} // namespace hr::race
