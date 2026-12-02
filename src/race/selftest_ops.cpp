// Race self-test ops (tests/selftest/race_*.json):
//   race_start {seed, type:"quick"|"showroom"|"testtrack", current_car} seeds the career rng, prepares the race,
//                                             starts it via the menus
//   race_drive {policy, shot/shots:[{et|frame|over_frames|replay_frames, path}], expect_state, expect_et, golden,
//               tolerance, max_seconds, expect_screen, watch_flyover, showroom_action ("SteerLeft"; showroom stick)}
//       drives the live race (injected actions, one sim step per frame) to the menus again, optionally saving a
//       mid-race screenshot (kept as the run's final frame for compare_backends), then checks the result against a
//       headless RaceSession run of the same setup and policy (the physics golden).
#include <array>
#include <chrono>
#include <cmath>
#include <format>

#include <nlohmann/json.hpp>

#include "core/image.h"
#include "devtools/selftest.h"
#include "input/input_system.h"
#include "race/race_mode.h"
#include "ui/menu.h"

namespace hr::race {

namespace {

using devtools::StepResult;
using json = nlohmann::json;

enum class Policy { Legal, Jump, Lane, Timed };

struct Drive {
    physics::PlayerKeys keys;
    bool skip = false;
};

// A competent driver: hold Brake, shift into first, launch at green, upshift at 85 % tach in every gear, nitro at
// ET 5 s (race_drive "shift_at" / "nitro_at" override both). (physics_test_util.h scriptKeys shifts 3rd->4th at 45 %
// on purpose to provoke a bog.) Policy "timed" is the WineRef timed60 harness (physics_test_util.h Timed, the
// reference_runs.json timed_runs/body_runs): Accelerate held in neutral, 1st at green, upshifts at ET 3.0/8.6/13.1/18.6.
struct DriverTune {
    double shiftAt = 85.0, nitroAt = 5.0;
};

Drive policyKeys(const RaceSession& s, Policy p, bool skipEdge, const DriverTune& tune = {})
{
    Drive d;
    auto& k = d.keys;
    const auto& car = s.player();
    const auto& clock = s.clock();
    if (s.replay()) {
        d.skip = skipEdge && s.clock().started() && s.clock().et() > 3.0; // watch a bit, then leave the replay
        return d;
    }
    d.skip = s.flyover() && !s.over() && skipEdge; // skip the start flyover only
    k.accel = true;
    if (!clock.started()) {
        k.brake = p != Policy::Jump && p != Policy::Timed;
        k.shiftUp = p != Policy::Timed && car.gear() < 0 && clock.countdown() < 4.0;
        return d;
    }
    const double et = clock.et();
    if (p == Policy::Timed) { // et = the previous tick's race time, as Timed::observe sees it
        static constexpr double kUp[4] = {3.0, 8.6, 13.1, 18.6};
        k.shiftUp = car.gear() < 0 || (car.gear() < 4 && et >= kUp[car.gear()] - 1.0 / 120.0);
        return d;
    }
    if (car.gear() >= 0 && car.shiftTimer() <= 0.0)
        k.shiftUp = car.tachFraction() * 100.0 > tune.shiftAt; // a good shift (> 74 %) in every gear
    k.nitro = s.setup().player.nitroLevel > 0 && tune.nitroAt <= et && et < tune.nitroAt + 0.1;
    k.right = p == Policy::Lane && 1.0 <= et && et < 4.0;
    return d;
}

Policy policyOf(const json& a)
{
    const std::string p = a.value("policy", "legal");
    return p == "jump" ? Policy::Jump : p == "lane" ? Policy::Lane : p == "timed" ? Policy::Timed : Policy::Legal;
}

std::string replaceBackend(std::string s, const std::string& b)
{
    if (const auto i = s.find("{backend}"); i != std::string::npos) s.replace(i, 9, b);
    return s;
}

// NaN/inf anywhere in the observable physics state of a car.
bool finiteState(const physics::VehicleSim& v)
{
    for (double x : {v.speed(), v.distance(), v.lateral(), v.heading(), v.pitch(), v.rpm(), v.tachFraction(),
                     v.frontWheelSpin(), v.rearWheelSpin()})
        if (!std::isfinite(x)) return false;
    return true;
}

} // namespace

void registerSelfTestOps()
{
    devtools::registerOp("race_start", [](devtools::Context& c, const json& a) {
        auto* m = c.get<ui::MenuSystem>();
        if (!m || !c.renderer) return StepResult::fail("race ops need the menus and a renderer");
        auto& sv = m->services();
        if (!sv.career || !sv.vfs) return StepResult::fail("no career / game data");
        auto& career = *sv.career;
        career.rng().seed(a.value("seed", 1u));
        const std::string type = a.value("type", "quick");
        RaceSetup setup;
        if (type == "quick") {
            setup = quickRaceSetup(career, *sv.vfs);
        } else if (a.value("current_car", false)) { // test track with the profile's current car
            setup.type = RaceType::TestTrack;
            setup.location = 0;
            setup.player = playerCarSpec(career);
            setup.carStats = loadCarStats(*sv.vfs);
        } else { // a fresh profile: the lot's first car (showroom) or bought and raced on the test track
            career.newProfile("Tester");
            if (career.profile().lot.empty()) return StepResult::fail("empty car lot");
            if (type == "showroom") {
                setup = showroomSetup(career, *sv.vfs, career.profile().lot[0]);
            } else {
                setup.type = RaceType::TestTrack; // garage TEST TRACK (career_ui/garage.cpp rid 65)
                setup.location = 0;
                // A complete car (a fresh lot car is not raceable: hp 0, the garage keeps it on blocks).
                setup.player = randomCarSpec(career.data(), career.randomCar(a.value("time", 14.0f)));
                setup.carStats = loadCarStats(*sv.vfs);
            }
        }
        c.scratch["race_setup"] = std::make_shared<RaceSetup>(setup);
        setPendingRace(std::move(setup));
        m->requestRace();
        if (auto r = c.renderFrames(1); !r.ok) return r;
        if (!activeRace()) return StepResult::fail("the race did not start");
        const auto& s = activeRace()->session().setup();
        const auto& md = s.player.mods;
        return StepResult::pass(std::format("location {} player {} mods spd {:.3f} hp {:.3f} gl {:.3f} gh {:.3f} "
                                            "wt {:.3f} st {:.3f} cl {:.3f} opponent {}", s.location, s.player.cmx,
                                            md.maxSpd, md.hp, md.gearLo, md.gearHi, md.wTrac, md.sTrac, md.clutch,
                                            s.opponent ? s.opponent->cmx : std::string("-")));
    });

    devtools::registerOp("race_drive", [](devtools::Context& c, const json& a) {
        auto* in = c.get<input::InputSystem>();
        auto* m = c.get<ui::MenuSystem>();
        auto setupPtr = std::static_pointer_cast<RaceSetup>(c.scratch["race_setup"]);
        if (!in || !m || !setupPtr || !activeRace()) return StepResult::fail("no running race (race_start first)");
        const Policy policy = policyOf(a);
        const DriverTune tune{a.value("shift_at", 85.0), a.value("nitro_at", 5.0)};
        const TrackFacts track = activeRace()->session().track();
        const int maxFrames = static_cast<int>(a.value("max_seconds", 90.0) * 60.0);
        const bool watchFlyover = a.value("watch_flyover", false);
        const auto showroomAction = input::actionFromName(a.value("showroom_action", std::string("SteerLeft")));
        if (!showroomAction) return StepResult::fail("unknown showroom_action");
        // shots: [{et | frame | over_frames, path}] (or one "shot"); the last one taken stays the run's final frame.
        json shots = a.value("shots", json::array());
        if (a.contains("shot")) shots.push_back(a["shot"]);
        std::vector<bool> taken(shots.size(), false);
        std::vector<std::uint8_t> keep;
        int keepW = 0, keepH = 0;
        int frames = 0, overFrames = 0, replayFrames = 0;
        // Frames are drawn without readback (a GPU->CPU copy per frame dominates on Vulkan); only the frames a
        // shot needs are read back. The result reports the mean wall time per frame.
        const auto t0 = std::chrono::steady_clock::now();
        auto draw = [&](bool readback) {
            if (readback) return c.renderFrames(1);
            if (c.pumpEvents) c.pumpEvents();
            c.drawFrame(*c.renderer);
            return StepResult::pass();
        };
        for (bool edge = false; activeRace() && frames < maxFrames; ++frames, edge = !edge) {
            const RaceSession& s = activeRace()->session();
            overFrames = s.over() && !s.replay() ? overFrames + 1 : 0;
            replayFrames = s.replay() ? replayFrames + 1 : 0;
            if (!finiteState(s.player()) || (s.opponent() && !finiteState(*s.opponent())))
                return StepResult::fail(std::format("non-finite physics state at frame {} (ET {:.3f})", frames,
                                                    s.clock().et()));
            int due = -1;
            for (std::size_t i = 0; i < shots.size() && due < 0; ++i) {
                const json& sh = shots[i];
                const bool now = sh.contains("frame")         ? frames >= sh["frame"].get<int>()
                                 : sh.contains("over_frames") ? overFrames >= sh["over_frames"].get<int>()
                                 : sh.contains("replay_frames") ? replayFrames >= sh["replay_frames"].get<int>()
                                                              : s.started() && s.clock().et() >= sh.value("et", 2.0);
                if (!taken[i] && now) due = static_cast<int>(i);
            }
            using input::Action;
            auto shoot = [&]() -> StepResult {
                if (due < 0) return StepResult::pass();
                core::Image img;
                img.width = static_cast<std::uint32_t>(c.lastWidth);
                img.height = static_cast<std::uint32_t>(c.lastHeight);
                img.rgba = c.lastFrame;
                std::string err;
                const auto path = c.resolveOutput(
                    replaceBackend(shots[static_cast<std::size_t>(due)].value("path", "race_{backend}.png"), c.backend));
                std::filesystem::create_directories(path.parent_path());
                if (!core::writePng(path, img, err)) return StepResult::fail("screenshot: " + err);
                keep = c.lastFrame;
                keepW = c.lastWidth;
                keepH = c.lastHeight;
                taken[static_cast<std::size_t>(due)] = true;
                return StepResult::pass();
            };
            if (s.setup().type == RaceType::Showroom) { // orbit (stick action "showroom_action"), then Esc
                in->inject(frames >= a.value("leave_frames", 120) ? Action::Escape : *showroomAction, 1.0f, 1);
                if (auto r = draw(due >= 0); !r.ok) return r;
                if (auto r = shoot(); !r.ok) return r;
                continue;
            }
            const Drive d = policyKeys(s, policy, edge, tune);
            auto put = [&](Action act, bool on) {
                if (on) in->inject(act, 1.0f, 1);
            };
            put(Action::Accelerate, d.keys.accel);
            put(Action::Brake, d.keys.brake);
            put(Action::ShiftUp, d.keys.shiftUp);
            put(Action::Boost, d.keys.nitro);
            put(Action::SteerRight, d.keys.right);
            // "watch_flyover": true keeps the start flyover (like the reference drive.py runs) instead of skipping it.
            put(Action::Skip, d.skip && !(watchFlyover && s.flyover()));
            if (auto r = draw(due >= 0); !r.ok) return r;
            if (auto r = shoot(); !r.ok) return r;
        }
        const double msPerFrame =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / std::max(frames, 1);
        if (activeRace()) return StepResult::fail(std::format("race still running after {} frames", frames));
        if (!keep.empty()) {
            c.lastFrame = std::move(keep);
            c.lastWidth = keepW;
            c.lastHeight = keepH;
        }
        const LastRace& l = lastRace();
        std::string msg = std::format("{:.2f} ms/frame, state {} ET {:.3f} opp {:.3f} top {:.1f} mph, {} frames, screen 0x{:02x}",
                                      msPerFrame, l.state, l.result.playerET, l.result.oppET, l.result.topSpeed, frames, m->current());
        if (a.contains("expect_state") && l.state != a["expect_state"].get<int>())
            return StepResult::fail(msg + std::format(", expected state {}", a["expect_state"].get<int>()));
        if (a.contains("expect_et")) { // [min, max]
            const auto r = a["expect_et"].get<std::array<double, 2>>();
            if (!std::isfinite(l.result.playerET) || l.result.playerET < r[0] || l.result.playerET > r[1])
                return StepResult::fail(msg + ", ET out of range");
        }
        if (a.contains("expect_screen") && m->current() != a["expect_screen"].get<int>())
            return StepResult::fail(msg + ", wrong screen");
        if (a.value("golden", false)) { // the same setup and driver, headless
            RaceSession g(*setupPtr, track);
            for (int n = 0, e = 0; !g.leaveRequested() && n < maxFrames; ++n, e ^= 1) {
                const Drive d = policyKeys(g, policy, e != 0, tune);
                TickInput ti;
                ti.keys = d.keys;
                ti.keys.amount = d.keys.accel ? 1.0 : 0.0;
                ti.skip = d.skip;
                g.tick(ti);
            }
            const double tol = a.value("tolerance", 0.02);
            msg += std::format("; golden state {} ET {:.3f} opp {:.3f}", g.state(), g.playerET(), g.oppET());
            if (g.state() != l.state || std::abs(g.playerET() - l.result.playerET) > tol ||
                std::abs(g.oppET() - l.result.oppET) > tol)
                return StepResult::fail(msg);
        }
        return StepResult::pass(msg);
    });
}

} // namespace hr::race
