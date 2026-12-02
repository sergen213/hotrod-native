// C++ twin of tools/physref/physref.py drag_run()/script_keys(): one car down TRACK_DRAG_01.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "physics/vehicle.h"

namespace hr::test {

inline constexpr double kDragFinish = 157.087; // TRACK_DRAG_01 spawn -> finish plane (levels.md §6)
inline constexpr double kTestTrackFinish = 157.480; // TRACK_TEST_00

struct DragConfig {
    physics::Mods mods;
    std::array<float, 6> accel{};
    float time = 17.0f;
    bool script = false; // scripted player instead of the AI brain
    bool nitro = false;
    double nitroRate = 0.0;
    bool aiNitroAllowed = true;
    std::optional<std::array<float, 2>> lane;
    double finish = kDragFinish;
    std::optional<double> drivePyLatency; // tools/wine-reference/drive.py with this capture latency
};

// Twin of physref.DrivePy: the reference harness as seen by the game (decisions `latency` s late).
class DrivePy {
public:
    explicit DrivePy(double latency) : d_(latency) {}
    physics::PlayerKeys keys(const physics::VehicleSim& car, const physics::RaceClock& clock)
    {
        physics::PlayerKeys k;
        k.accel = true;
        if (!clock.started() || car.finished()) return k;
        const double t = clock.et();
        std::optional<double> seen;
        for (auto it = hist_.rbegin(); it != hist_.rend(); ++it)
            if (it->first <= t - d_) {
                seen = it->second;
                break;
            }
        if (car.gear() < 0) {
            if (t >= d_ + 2.0 / 30.0) {
                k.shiftUp = true;
                last_ = t;
            }
        } else if (seen) {
            if (*seen < 52.0) armed_ = true;
            if (armed_ && *seen >= 60.0 && car.gear() < 4 && t - last_ > 0.3) {
                k.shiftUp = true;
                last_ = t;
                armed_ = false;
            }
        }
        return k;
    }
    void observe(const physics::VehicleSim& car, const physics::RaceClock& clock)
    {
        if (clock.started())
            hist_.emplace_back(clock.et(), (car.gear() >= 0 ? car.tachFraction() * 100.0 : car.rpm()) * 0.7);
    }

private:
    double d_, last_ = -9.0;
    bool armed_ = false;
    std::vector<std::pair<double, double>> hist_;
};

struct DragResult {
    std::optional<double> et;
    double trap = 0.0;
    bool jumpStart = false;
    std::vector<std::array<double, 11>> trace; // physref "fields"
};

inline physics::PlayerKeys scriptKeys(const physics::VehicleSim& car, const physics::RaceClock& clock)
{
    physics::PlayerKeys k;
    k.accel = true;
    if (!clock.started()) {
        k.brake = true;
        k.shiftUp = car.gear() < 0 && clock.countdown() < 4.0;
        return k;
    }
    const double et = clock.et();
    if (car.gear() >= 0 && car.shiftTimer() <= 0.0)
        k.shiftUp = car.tachFraction() * 100.0 > (car.gear() == 2 ? 45.0 : 85.0);
    k.nitro = 5.0 <= et && et < 5.1;
    k.left = 3.0 <= et && et < 3.15;
    k.right = 3.4 <= et && et < 3.55;
    return k;
}

// `steps` yields the dt of each simulation tick (fixed kSimDt unless a test varies it).
inline DragResult dragRun(const DragConfig& c, bool trace = false, double dt = physics::kSimDt)
{
    physics::VehicleSetup s;
    s.mods = c.mods;
    s.accel = c.accel;
    s.quarterTime = c.time;
    s.player = c.script || c.drivePyLatency.has_value();
    std::optional<DrivePy> dp;
    if (c.drivePyLatency) dp.emplace(*c.drivePyLatency);
    s.hasNitro = c.nitro;
    s.nitroRpmRate = c.nitroRate;
    physics::VehicleSim car(s);
    physics::RaceClock clock;
    DragResult r;
    const int frames = static_cast<int>(std::lround(40.0 / dt));
    for (int frame = 0; frame < frames; ++frame) {
        clock.tick(dt);
        car.beginFrame(dt);
        if (clock.started() && car.distance() >= c.finish && !r.et) {
            r.et = clock.et();
            car.setFinished();
        }
        if (dp) {
            physics::playerInput(car, dp->keys(car, clock), clock.started());
            r.jumpStart |= (car.events() & physics::EvJumpStart) != 0;
        } else if (c.script) {
            physics::playerInput(car, scriptKeys(car, clock), clock.started());
            r.jumpStart |= (car.events() & physics::EvJumpStart) != 0;
        } else {
            physics::aiDrive(car, clock.started(), false, c.aiNitroAllowed);
        }
        car.update(clock.started(), false, c.lane ? c.lane->data() : nullptr);
        if (dp) dp->observe(car, clock);
        if (clock.started() && !r.et) r.trap = std::max(r.trap, std::abs(car.speed()) * physics::kMphPerUnit);
        if (trace)
            r.trace.push_back({clock.started() ? clock.et() : -clock.countdown(), double(car.gear()), car.rpm(),
                car.tachFraction(), car.speedCap(), car.speed(), car.distance(), car.lateral(), car.shiftTimer(),
                car.tyreFriction(), car.pitch()});
        if (r.et && clock.et() > *r.et + 1.0) break;
    }
    return r;
}

} // namespace hr::test
