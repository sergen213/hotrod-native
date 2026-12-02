// Car sounds of cpJeep (HotRod.exe): sound set chosen by horsepower (cpJeep::init (0x4293d0)), 13 slots, and the per-frame
// engine update cpJeep::updateEngineSound (0x42aee0) that switches between three pitched loops. See docs/re/audio.md §5.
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

// Constants of cpJeep::updateEngineSound (0x42aee0).
inline constexpr float kEnginePitchPerTach = 0.01f;     // k_EnginePitchPerTach [0x4798b0] idle and drive loops
inline constexpr float kTopDrivePitchPerTach = 0.005f;  // k_TopDrivePitchPerTach [0x4798a8]
inline constexpr float kTopDriveMinTach = 50.0f;        // k_TopDriveMinTach [0x4798ac], and gear > 3 (5th)
inline constexpr float kRoarMinHorsepower = 0.9f;       // k_RoarMinHorsepower [0x477df0]
inline constexpr float kRoarVolume = 0.8f;              // 0x3f4ccccd

class EngineSound {
public:
    // `burnoutPick` replaces the original rand() % 3 that picks BURNOUT1/2/3 once per car.
    EngineSound(SoundSystem& sys, float horsepower, int burnoutPick, std::string* errors = nullptr);
    ~EngineSound();
    EngineSound(const EngineSound&) = delete;
    EngineSound& operator=(const EngineSound&) = delete;

    void setPosition(glm::vec3 carPos); // all slots are parented to the car node at offset 0

    // tach = Car_UpdateTach (0x4695e0) (0..100: free-rev rpm in neutral / before the green light, in-race tach otherwise),
    // gear = -1 neutral, 0..4 = 1st..5th. throttle drives the neutral blip (REV.WAV once per press).
    void update(float tach, int gear, bool throttle);

    void play(CarSound s);       // cpJeep::restartSound (0x42acf0): restart (shift: GearShift, nitro: Nitro, crash: Crash)
    void playIfIdle(CarSound s); // cpJeep::playSoundIfIdle (0x42ac90)
    void stop(CarSound s);       // cpJeep::stopSound (0x42ad30)
    // First throttle in gear (once per race): burnout, plus ROAR at 0.8 when hp >= 0.9.
    void launch();

    SoundSet soundSet() const { return set_; }
    SoundSystem::Handle handle(CarSound s) const { return slots_[static_cast<int>(s)]; }

private:
    SoundSystem& sys_;
    SoundSet set_;
    float hp_;
    bool revLatched_ = false; // neutral rev already played for this throttle press (vehicle +0x3c0)
    std::array<SoundSystem::Handle, static_cast<int>(CarSound::Count)> slots_{};
};

} // namespace hr::audio
