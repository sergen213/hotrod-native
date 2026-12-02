// Original steering/throttle response (docs/re/input.md §3) on top of the action state, so game code can feed
// the retail steer units to the car physics (cpVehiclePhysics::steer (0x468d60): left positive; keys ramp to 5.0, a full stick gives 2.75).
#pragma once

#include <optional>

#include "input/input_system.h"

namespace hr::input {

// k = (1 - 0.1(s+1)) + 0.5 for sensitivity option s = 0..9 (Input_ReadAnalogSteering (0x420fe0)).
inline double classicGain(int sensitivity) { return 1.5 - 0.1 * (sensitivity + 1); }
// Stick dead zone as a fraction of full travel: 0.1 k.
inline double classicDeadzone(int sensitivity) { return 0.1 * classicGain(sensitivity); }
// Race throttle (+0x220): analog Accelerate = min(1, k * travel); keyboard/button = 1.0; 0 when not accelerating.
double classicThrottle(const InputState& s, int sensitivity);

class ClassicSteering {
public:
    // One race frame of length dt seconds. Returns the steer command, or nullopt when the original issued none
    // (stick inside its dead zone and no key held).
    std::optional<double> update(const InputState& s, double dt);

private:
    double left_ = 0.1, right_ = -0.1;    // g_SteerKeyRampLeft 0x4896e0 / g_SteerKeyRampRight 0x4896e8
    bool leftHeld_ = false, rightHeld_ = false; // g_InputLeftHeldPrev (0x4a0a58) / 5c (previous frame)
};

} // namespace hr::input
