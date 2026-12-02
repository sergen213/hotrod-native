#include "input/classic.h"

#include <algorithm>

namespace hr::input {

double classicThrottle(const InputState& s, int sensitivity)
{
    if (!s.analog(Action::Accelerate)) return s.down(Action::Accelerate) ? 1.0 : 0.0;
    return std::min(1.0, classicGain(sensitivity) * s.value(Action::Accelerate));
}

std::optional<double> ClassicSteering::update(const InputState& s, double dt)
{
    // Ramps advance from the previous frame's key flags, then this frame's keys use them (Race_UpdatePlayerInput (0x4214f0)).
    left_ = leftHeld_ ? std::min(left_ + dt * 4.0, 2.5) : 0.1;
    right_ = rightHeld_ ? std::max(right_ - dt * 4.0, -2.5) : -0.1;
    leftHeld_ = s.down(Action::SteerLeft) && !s.analog(Action::SteerLeft);
    rightHeld_ = s.down(Action::SteerRight) && !s.analog(Action::SteerRight);

    std::optional<double> cmd;
    const double l = s.analog(Action::SteerLeft) ? s.value(Action::SteerLeft) : 0.0;
    const double r = s.analog(Action::SteerRight) ? s.value(Action::SteerRight) : 0.0;
    if (l > 0.0 || r > 0.0) cmd = (l - r) * 2.75; // stick: dead-zoned travel * -2.75, left positive
    if (leftHeld_) cmd = 2.0 * left_;
    if (rightHeld_) cmd = 2.0 * right_;
    return cmd;
}

} // namespace hr::input
