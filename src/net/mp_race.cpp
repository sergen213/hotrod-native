#include "net/mp_race.h"

#include <algorithm>
#include <format>
#include <utility>

namespace hr::net {

CarState captureCar(const physics::VehicleSim& car, double clock) {
    CarState s;
    s.clock = clock;
    s.distance = static_cast<float>(car.distance());
    s.lateral = static_cast<float>(car.lateral());
    s.heading = static_cast<float>(car.heading());
    s.pitch = static_cast<float>(car.pitch());
    s.speed = static_cast<float>(car.speed());
    s.rpm = static_cast<float>(car.rpm());
    s.tach = static_cast<float>(car.tachFraction());
    s.steer = static_cast<float>(car.steerValue());
    s.frontSpin = static_cast<float>(car.frontWheelSpin());
    s.rearSpin = static_cast<float>(car.rearWheelSpin());
    s.gear = static_cast<std::int8_t>(car.gear());
    s.events = car.events();
    using F = CarState::Flag;
    s.flags = static_cast<std::uint8_t>((car.nitroActive() ? F::Nitro : 0) | (car.peeling() ? F::Peel : 0) |
                                        (car.throttleOn() ? F::Throttle : 0) | (car.finished() ? F::Finished : 0) |
                                        (car.launched() ? F::Launched : 0) | (car.brokenDown() ? F::Broken : 0));
    return s;
}

void RemoteCar::push(const CarState& s) {
    if (buf_.empty()) {
        renderClock_ = s.clock - kDelay;
        cur_ = s;
        cur_.events = 0;
    } else if (s.clock < buf_.back().clock) {
        return; // stale (sender clock restarted); TCP keeps order otherwise
    }
    buf_.push_back(s);
    events_ |= s.events;
    silence_ = 0;
    while (buf_.size() > 64) buf_.pop_front();
}

void RemoteCar::advance(double dt) {
    silence_ += dt;
    if (buf_.empty()) return;
    renderClock_ += dt;
    const double newest = buf_.back().clock;
    if (renderClock_ > newest) renderClock_ = newest;                         // hold, never extrapolate
    else if (renderClock_ < newest - 0.5) renderClock_ = newest - kDelay;     // fell behind: catch up
    while (buf_.size() > 2 && buf_[1].clock <= renderClock_) buf_.pop_front();
    sample();
}

void RemoteCar::sample() {
    const CarState& a = buf_.front();
    const CarState* b = buf_.size() > 1 ? &buf_[1] : &a;
    const double span = b->clock - a.clock;
    const float t = span > 0 ? static_cast<float>(std::clamp((renderClock_ - a.clock) / span, 0.0, 1.0)) : 1.0f;
    const CarState& d = t < 1.0f ? a : *b; // discrete fields
    const auto lerp = [t](float x, float y) { return x + (y - x) * t; };
    cur_ = d;
    cur_.clock = a.clock + (b->clock - a.clock) * t;
    cur_.distance = lerp(a.distance, b->distance);
    cur_.lateral = lerp(a.lateral, b->lateral);
    cur_.heading = lerp(a.heading, b->heading);
    cur_.pitch = lerp(a.pitch, b->pitch);
    cur_.speed = lerp(a.speed, b->speed);
    cur_.rpm = lerp(a.rpm, b->rpm);
    cur_.tach = lerp(a.tach, b->tach);
    cur_.steer = lerp(a.steer, b->steer);
    cur_.frontSpin = lerp(a.frontSpin, b->frontSpin);
    cur_.rearSpin = lerp(a.rearSpin, b->rearSpin);
    cur_.events = 0;
}

std::uint32_t RemoteCar::takeEvents() { return std::exchange(events_, 0u); }

bool localWinsAtFinish(double localET, double remoteET) { return remoteET < 0 || localET < remoteET; }

MpTally mpTally(double localET, double remoteET) {
    if (localET > kDnfTime && remoteET > kDnfTime) return MpTally::NoResult;
    return remoteET <= localET ? MpTally::Loss : MpTally::Win;
}

int lobbyWinner(double localET, double remoteET) {
    if (localET > kDnfTime && remoteET > kDnfTime) return 0;
    return localET < remoteET ? 1 : 2;
}

int betTier(int rep) { return rep < 20 ? 0 : rep < 35 ? 1 : rep < 55 ? 2 : rep < 70 ? 3 : 4; }

int mpBet(int localTier, int remoteTier) { return (std::min(localTier, remoteTier) + 1) * 25; }

std::string mpTimeText(double et) {
    const int c = static_cast<int>((et < 0 ? 30.0 : et) * 100.0);
    return std::format("{:2}.{:02}", c / 100, c % 100);
}

} // namespace hr::net
