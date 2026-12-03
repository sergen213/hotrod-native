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
#include <random>

#include <nlohmann/json.hpp>

#include "core/image.h"
#include "core/log.h"
#include "devtools/selftest.h"
#include "input/input_system.h"
#include "race/hud.h"
#include "race/race_mode.h"
#include "race/view.h"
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

// One quick race or showroom (career seeded like race_start) through the menus' real start path; true when it runs.
bool startSweepRace(devtools::Context& c, ui::MenuSystem& m, std::uint32_t seed, bool showroom)
{
    auto& sv = m.services();
    sv.career->rng().seed(seed);
    if (showroom) {
        sv.career->newProfile("Tester");
        if (sv.career->profile().lot.empty()) return false;
        setPendingRace(showroomSetup(*sv.career, *sv.vfs, sv.career->profile().lot[0]));
    } else {
        setPendingRace(quickRaceSetup(*sv.career, *sv.vfs));
    }
    m.requestRace();
    return c.renderFrames(1).ok && activeRace();
}

struct SweepRun {
    double fps = 0;
    int state = 0;
    double et = 0, opp = 0;
    int frames = 0, motionFrames = 0, camRepeats = 0, needleRepeats = 0;
    double maxSimTimeErr = 0;
    std::array<std::array<int, 2>, 6> phases{}; // per camera phase: frames where the reference camera moves, repeats
    int smokeFrames = 0, smokeRepeats = 0;
};

// Camera phases of the sweep: showroom orbit, start flyover, flyover -> chase hand-off, race, end camera, replay.
constexpr std::array<const char*, 6> kPhases{"showroom", "flyover", "handoff", "chase", "endcam", "replay"};
int phaseOf(const RaceMode& r)
{
    const RaceSession& s = r.session();
    if (s.setup().type == RaceType::Showroom) return 0;
    if (s.flyover()) return 1;
    if (s.replay()) return 5;
    if (s.over()) return 4;
    return r.view().handoff() ? 2 : 3;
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
        if (a.contains("location")) setup.location = a["location"].get<int>(); // e.g. 0 Country Road with an opponent
        c.scratch["race_setup"] = std::make_shared<RaceSetup>(setup);
        c.scratch.erase("race_edge");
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
        // A run stopped at "stop_et" continues on the same tick parity (the golden run alternates per tick).
        auto savedEdge = std::static_pointer_cast<bool>(c.scratch["race_edge"]);
        for (bool edge = savedEdge && *savedEdge; activeRace() && frames < maxFrames; ++frames, edge = !edge) {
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
            if (a.contains("stop_et") && s.started() && s.clock().et() >= a["stop_et"].get<double>()) { // leave it running
                c.scratch["race_edge"] = std::make_shared<bool>(edge);
                return StepResult::pass(std::format("stopped at ET {:.3f} after {} frames", s.clock().et(), frames));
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

    // Frame-rate independence of a race on the real RaceMode::frame path: a reference run at 60 fps (one sim tick per
    // frame) driven by the policy and recorded per tick, then the same race replayed from that recording at each of
    // "fps" (0 = uncapped: random frame times 0.67..2.5 ms). Every run must give the identical result (state, ETs,
    // top speed). While the car moves, frames above 60 fps must never repeat the camera (frames between ticks are
    // interpolated) and the camera must sit where the reference ticks put it at the same sim time (tick + alpha).
    devtools::registerOp("race_fps_sweep", [](devtools::Context& c, const json& a) {
        auto* in = c.get<input::InputSystem>();
        auto* m = c.get<ui::MenuSystem>();
        if (!in || !m || !m->services().career || !m->services().vfs) return StepResult::fail("needs menus and input");
        const auto seed = a.value("seed", 7u);
        const Policy policy = policyOf(a);
        const double maxSeconds = a.value("max_seconds", 120.0);
        const auto fpsList = a.value("fps", std::vector<double>{30, 60, 144, 240, 0});
        const bool showroom = a.value("type", std::string("quick")) == "showroom";
        const bool watchFlyover = a.value("watch_flyover", false);
        const int orbitFrames = a.value("orbit_frames", 300);
        struct Restore {
            devtools::Context& c;
            ~Restore() { c.frameDt = 1.0 / 60.0; }
        } restore{c};

        // Reference: 60 fps; the camera drawn right after tick t (alpha 0) is ref[t].
        c.frameDt = 1.0 / 60.0;
        if (!startSweepRace(c, *m, seed, showroom)) return StepResult::fail("the reference race did not start");
        in->startRecording();
        std::vector<glm::vec3> ref;
        for (int n = 0, edge = 0; activeRace() && n < maxSeconds * 60; ++n, edge ^= 1) {
            using input::Action;
            const RaceSession& rs = activeRace()->session();
            if (showroom) { // orbit with the stick, then leave
                in->inject(n >= orbitFrames ? Action::Escape : Action::SteerLeft, 1.0f, 1);
            } else {
                const Drive d = policyKeys(rs, policy, edge != 0);
                for (auto [act, on] : {std::pair{Action::Accelerate, d.keys.accel}, {Action::Brake, d.keys.brake},
                                       {Action::ShiftUp, d.keys.shiftUp}, {Action::Boost, d.keys.nitro},
                                       {Action::SteerRight, d.keys.right},
                                       {Action::Skip, d.skip && !(watchFlyover && rs.flyover())}})
                    if (on) in->inject(act, 1.0f, 1);
            }
            if (c.pumpEvents) c.pumpEvents();
            c.drawFrame(*c.renderer);
            if (const RaceMode* r = activeRace()) {
                if (ref.size() <= r->ticks()) ref.resize(r->ticks() + 1);
                ref[r->ticks()] = r->view().listenerPos();
            }
        }
        const input::InputRecording rec = in->stopRecording();
        if (activeRace()) return StepResult::fail("the reference race did not finish");
        const LastRace want = lastRace();
        std::string msg = std::format("reference 60 fps: state {} ET {:.4f} opp {:.4f}, {} ticks", want.state,
                                      want.result.playerET, want.result.oppET, rec.frames.size());

        std::minstd_rand jitter(seed);
        bool ok = true;
        for (const double fps : fpsList) {
            if (!startSweepRace(c, *m, seed, showroom)) return StepResult::fail(std::format("{} fps: the race did not start", fps));
            in->play(rec);
            SweepRun run;
            run.fps = fps;
            int stepped = 0; // frames that drew no new tick: identical images without interpolation
            glm::vec3 prevCam{0};
            double prevNeedle = -1;
            bool prevMotion = false;
            std::uint64_t prevTicks = 0;
            int prevPhase = -1;
            float prevAlpha = 0;
            glm::vec4 prevSmoke{0};
            for (int n = 0; activeRace() && n < maxSeconds * std::max(fps, 1500.0); ++n) {
                const double dt = fps > 0 ? 1.0 / fps : 1.0 / std::uniform_real_distribution(400.0, 1500.0)(jitter);
                c.frameDt = dt;
                if (c.pumpEvents) c.pumpEvents();
                c.drawFrame(*c.renderer);
                const RaceMode* r = activeRace();
                if (!r) break;
                ++run.frames;
                const RaceSession& s = r->session();
                const std::uint64_t ticks = r->ticks();
                const bool motion = s.started() && !s.over() && !s.replay() && std::abs(s.player().speed()) > 1.0;
                const glm::vec3 cam = r->view().listenerPos();
                const double needle = r->hud().needleTime();
                if (motion && prevMotion) {
                    ++run.motionFrames;
                    stepped += ticks == prevTicks;
                    if (glm::length(cam - prevCam) < 1e-6f) ++run.camRepeats;
                    // (camera cuts, e.g. to ENDCAM at the finish, are not interpolated: skipped)
                    if (ticks + 1 < ref.size() && glm::length(ref[ticks + 1] - ref[ticks]) < 3.0f)
                        run.maxSimTimeErr = std::max<double>(
                            run.maxSimTimeErr,
                            glm::length(cam - glm::mix(ref[ticks], ref[ticks + 1], static_cast<float>(r->lastAlpha()))));
                    run.needleRepeats += ticks == prevTicks && r->hud().needleMoving() && needle == prevNeedle;
                }
                // Every camera phase: frames for which the reference camera moved since the previous frame's sim
                // time must all differ (camera cuts, >= 3 units per tick, skipped). Smoke: within one tick the
                // particles drawn must move from frame to frame.
                const int phase = phaseOf(*r);
                const float alpha = static_cast<float>(r->lastAlpha());
                auto refAt = [&](std::uint64_t t, float al) { return glm::mix(ref[t], ref[t + 1], al); };
                if (phase == prevPhase && ticks + 1 < ref.size() && prevTicks + 1 < ref.size() &&
                    glm::length(ref[ticks + 1] - ref[ticks]) < 3.0f && glm::length(ref[prevTicks + 1] - ref[prevTicks]) < 3.0f) {
                    const float refMove = glm::length(refAt(ticks, alpha) - refAt(prevTicks, prevAlpha));
                    if (refMove > 1e-4f && refMove < 3.0f) {
                        auto& ps = run.phases[static_cast<std::size_t>(phase)];
                        ++ps[0];
                        ps[1] += glm::length(cam - prevCam) < 1e-6f;
                    }
                }
                const glm::vec4 smoke = r->view().smokeProbe();
                if (ticks == prevTicks && smoke.w > 0 && smoke.w == prevSmoke.w) {
                    ++run.smokeFrames;
                    run.smokeRepeats += glm::length(glm::vec3(smoke) - glm::vec3(prevSmoke)) < 1e-6f;
                }
                prevPhase = phase;
                prevAlpha = alpha;
                prevSmoke = smoke;
                prevMotion = motion;
                prevCam = cam;
                prevNeedle = needle;
                prevTicks = ticks;
            }
            if (activeRace()) return StepResult::fail(std::format("{} fps: race still running", fps));
            const LastRace& got = lastRace();
            run.state = got.state;
            run.et = got.result.playerET;
            run.opp = got.result.oppET;
            const bool same = got.state == want.state && got.result.playerET == want.result.playerET &&
                              got.result.oppET == want.result.oppET && got.result.topSpeed == want.result.topSpeed;
            std::string phases;
            int phaseRepeats = run.smokeRepeats;
            for (std::size_t i = 0; i < kPhases.size(); ++i)
                if (run.phases[i][0] > 0) {
                    phases += std::format("{} {}/{}, ", kPhases[i], run.phases[i][1], run.phases[i][0]);
                    phaseRepeats += run.phases[i][1];
                }
            phases += std::format("smoke {}/{}", run.smokeRepeats, run.smokeFrames);
            const bool smooth = (fps > 0 && fps <= 60) ||
                                (run.camRepeats == 0 && run.needleRepeats == 0 && phaseRepeats == 0 && run.maxSimTimeErr < 1e-3);
            ok = ok && same && smooth;
            msg += std::format("; {}: state {} ET {:.4f} opp {:.4f} {}, {} frames, {} in motion: camera repeats {}, "
                               "needle repeats {} (frames without a new tick, i.e. repeated without interpolation: {}), "
                               "max camera error vs the reference ticks at equal sim time {:.2e}; repeats/frames by phase: {}{}",
                               fps > 0 ? std::format("{} fps", fps) : std::string("uncapped"), run.state, run.et,
                               run.opp, same ? "identical" : "DIFFERENT", run.frames, run.motionFrames, run.camRepeats,
                               run.needleRepeats, stepped, run.maxSimTimeErr, phases, smooth ? "" : " NOT SMOOTH");
        }
        return ok ? StepResult::pass(msg) : StepResult::fail(msg);
    });
}

} // namespace hr::race
