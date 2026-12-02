#include "audio/engine_sound.h"

namespace hr::audio {

SoundSet soundSetFor(float horsepower)
{
    if (horsepower > 0.2f) return horsepower > 0.6f ? SoundSet::Turbo : SoundSet::Medium; // k_EngineSndMediumHp [0x479898] k_EngineSndTurboHp [0x479894]
    return SoundSet::Junker;
}

const char* soundSetPrefix(SoundSet s)
{
    switch (s) {
    case SoundSet::Turbo: return "CARSND_TURBO_";
    case SoundSet::Medium: return "CARSND_MEDIUM_";
    case SoundSet::Junker: break;
    }
    return "CARSND_JUNKER_";
}

EngineSound::EngineSound(SoundSystem& sys, float horsepower, int burnoutPick, std::string* errors)
    : sys_(sys), set_(soundSetFor(horsepower)), hp_(horsepower)
{
    const std::string p = soundSetPrefix(set_);
    static const char* const kBurnout[] = {"BURNOUT1.WAV", "BURNOUT2.WAV", "BURNOUT3.WAV"};
    using enum SoundType;
    const struct {
        std::string file;
        SoundType type;
    } defs[] = {
        {p + "IDLE.WAV", Loop},     {p + "GEARSHIFT.WAV", Flat}, {p + "DRIVE.WAV", Loop},
        {p + "TOPDRIVE.WAV", Loop}, {p + "REV.WAV", Flat},       {p + "NITRO.WAV", Flat},
        {"CARSND_BRAKESOFT.WAV", Flat}, {"CARSND_BRAKEMEDIUM.WAV", Flat}, {"CARSND_BRAKEHARD.WAV", Flat},
        {p + kBurnout[((burnoutPick % 3) + 3) % 3], Positional}, {"ROAR.WAV", Flat}, {"CarCrash.wav", Flat},
        {p + "BLOWOUT.WAV", Flat},
    };
    for (int i = 0; i < static_cast<int>(CarSound::Count); ++i) {
        std::string err;
        slots_[i] = sys_.create({defs[i].file, defs[i].type, 25.0, 1.0f, Category::Sfx}, &err); // cpJeep::createSoundSlot (0x42ad90)
        if (!slots_[i]) {
            if (errors) *errors += err + "\n";
            continue;
        }
        sys_.setForceVolume(slots_[i], true);
        if (defs[i].type == Loop) sys_.play(slots_[i]); // add_sound at load: the loops run for the car's life
    }
}

EngineSound::~EngineSound()
{
    for (auto h : slots_) sys_.destroy(h);
}

void EngineSound::setPosition(glm::vec3 carPos)
{
    for (auto h : slots_) sys_.setPosition(h, carPos);
}

void EngineSound::update(float tach, int gear, bool throttle)
{
    // Neutral blip (race input Race_UpdatePlayerInput (0x4214f0)): REV once per throttle press while not already playing.
    if (!throttle) {
        revLatched_ = false;
    } else if (!revLatched_ && gear < 0 && !sys_.isPlaying(handle(CarSound::Rev))) {
        sys_.play(handle(CarSound::Rev));
        revLatched_ = true;
    }

    // cpJeep::updateEngineSound (0x42aee0): exactly one loop audible, pitched from its original frequency (unset ones get 0 -> 1000 Hz).
    float idleV = 0, driveV = 0, topV = 0, idleF = 0, driveF = 0, topF = 0;
    const auto pitched = [&](CarSound s, float k) {
        const float orig = sys_.originalFrequency(handle(s));
        return tach * k * orig + orig;
    };
    if (gear < 0) {
        idleV = 1;
        idleF = pitched(CarSound::Idle, kEnginePitchPerTach);
    } else if (gear > 3 && tach >= kTopDriveMinTach) {
        topV = 1;
        topF = pitched(CarSound::TopDrive, kTopDrivePitchPerTach);
    } else {
        driveV = 1;
        driveF = pitched(CarSound::Drive, kEnginePitchPerTach);
    }
    sys_.setMaxVolume(handle(CarSound::Idle), idleV);
    sys_.setMaxVolume(handle(CarSound::Drive), driveV);
    sys_.setMaxVolume(handle(CarSound::TopDrive), topV);
    sys_.setFrequency(handle(CarSound::Idle), idleF);
    sys_.setFrequency(handle(CarSound::Drive), driveF);
    sys_.setFrequency(handle(CarSound::TopDrive), topF);
}

void EngineSound::play(CarSound s)
{
    sys_.play(handle(s));
}

void EngineSound::playIfIdle(CarSound s)
{
    if (!sys_.isPlaying(handle(s))) sys_.play(handle(s));
}

void EngineSound::stop(CarSound s)
{
    sys_.stop(handle(s));
}

void EngineSound::launch()
{
    play(CarSound::Burnout);
    if (hp_ >= kRoarMinHorsepower) {
        sys_.setMaxVolume(handle(CarSound::Roar), kRoarVolume);
        play(CarSound::Roar);
    }
}

} // namespace hr::audio
