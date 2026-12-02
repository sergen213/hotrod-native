// MSVCRT rand()/srand() as used by HotRod.exe (IAT rand __imp_rand 0x476884, srand __imp_srand 0x4768c4; docs/re/economy.md "RNG").
// One instance is shared by every game-logic call site so the call order matches the original exactly.
// The original seeds once with srand(time(NULL)) in Game_Main (0x46de10); tests seed explicitly.
#pragma once

#include <cstdint>

namespace hr::game {

class Rng {
public:
    explicit Rng(std::uint32_t seed = 1) : state_(seed) {} // CRT initial seed is 1
    void seed(std::uint32_t s) { state_ = s; }
    // x = x*214013 + 2531011; return (x >> 16) & 0x7fff
    int rand()
    {
        state_ = state_ * 214013u + 2531011u;
        ++calls_;
        return static_cast<int>((state_ >> 16) & 0x7fffu);
    }
    std::uint32_t state() const { return state_; }
    std::uint64_t calls() const { return calls_; }

private:
    std::uint32_t state_;
    std::uint64_t calls_ = 0;
};

} // namespace hr::game
