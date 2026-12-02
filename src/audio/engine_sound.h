// Car sounds of cpJeep (HotRod.exe): sound set chosen by horsepower (FUN_004293d0), 13 slots, and the per-frame
// engine update FUN_0042aee0 that switches between three pitched loops. See docs/re/audio.md §5.
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include <glm/vec3.hpp>

#include "audio/sound_system.h"

namespace hr::audio {

enum class SoundSet { Junker, Medium, Turbo };
// hp = vehicle horse_power modifier (+0x384, 0..1): > 0.6 turbo, > 0.2 medium, else junker.
SoundSet soundSetFor(float horsepower);
const char* soundSetPrefix(SoundSet s); // "CARSND_JUNKER_" ...

enum class CarSound : int {
    Idle, GearShift, Drive, TopDrive, Rev, Nitro, BrakeSoft, BrakeMedium, BrakeHard, Burnout, Roar, Crash, Blowout,
    Count
};

// Constants of FUN_0042aee0.
inline constexpr float kEnginePitchPerTach = 0.01f;     // [0x4798b0] idle and drive loops
inline constexpr float kTopDrivePitchPerTach = 0.005f;  // [0x4798a8]
inline constexpr float kTopDriveMinTach = 50.0f;        // [0x4798ac], and gear > 3 (5th)
inline constexpr float kRoarMinHorsepower = 0.9f;       // [0x477df0]
inline constexpr float kRoarVolume = 0.8f;              // 0x3f4ccccd

class EngineSound {
public:
    // `burnoutPick` replaces the original rand() % 3 that picks BURNOUT1/2/3 once per car.
    EngineSound(SoundSystem& sys, float horsepower, int burnoutPick, std::string* errors = nullptr);
    ~EngineSound();
    EngineSound(const EngineSound&) = delete;
    EngineSound& operator=(const EngineSound&) = delete;

    void setPosition(glm::vec3 carPos); // all slots are parented to the car node at offset 0

    // tach = FUN_004695e0 (0..100: free-rev rpm in neutral / before the green light, in-race tach otherwise),
    // gear = -1 neutral, 0..4 = 1st..5th. throttle drives the neutral blip (REV.WAV once per press).
    void update(float tach, int gear, bool throttle);

    void play(CarSound s);       // FUN_0042acf0: restart (shift: GearShift, nitro: Nitro, crash: Crash)
    void playIfIdle(CarSound s); // FUN_0042ac90
    void stop(CarSound s);       // FUN_0042ad30
    // First throttle in gear (once per race): burnout, plus ROAR at 0.8 when hp >= 0.9.
    void launch();

    SoundSet soundSet() const { return set_; }
    SoundSystem::Handle handle(CarSound s) const { return slots_[static_cast<int>(s)]; }

private:
    SoundSystem& sys_;
    SoundSet set_;
    float hp_;
    bool revLatched_ = false; // vehicle +0x3c0
    std::array<SoundSystem::Handle, static_cast<int>(CarSound::Count)> slots_{};
};

} // namespace hr::audio
