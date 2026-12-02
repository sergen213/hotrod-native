// Reimplementation of CineSound's cpSound3D + sound list (add_sound / update_sound_system, docs/re/audio.md §3).
// A sound has a type (1 loop, 2 positional one-shot, 3 non-positional one-shot), a range, a max volume and a
// "force volume" flag; update() turns position/listener into the CineSound volume (0..1) and pan, which become
// DirectSound millibels exactly like cpSound3D::setSBVolume / setPanning.
// Coordinates are the game's (left-handed D3D) world units; no axis conversion is needed here.
#pragma once

#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include <glm/vec3.hpp>

#include "audio/mixer.h"

namespace hr::audio {

class SampleCache;

enum class SoundType : int { Loop = 1, Positional = 2, Flat = 3 };

struct Effect {
    float volume = 0; // CineSound volume 0..1 (before setSBVolume)
    float pan = 0;    // setPanning argument (clamped to [-100,100] later)
};

// cpSound3D::update_3d_effect @10004680. `listenerRight` is row 0 of the microphone matrix.
Effect compute3dEffect(SoundType type, glm::vec3 soundPos, double range, float maxVolume, bool forceVolume,
                       glm::vec3 listenerPos, glm::vec3 listenerRight);
// setSBVolume @10004570: mB = trunc(-(1 - volume) * 2 * 5000), then DirectSound law.
float cineVolumeToGain(float volume);
// setPanning @100045c0: clamp(pan, -100, 100) * 10 mB, truncated -> dB.
float cinePanToDb(float pan);
// setFreq @10004620: clamp(hz, 1000, 45000).
float cineClampFrequency(float hz);

class SoundSystem {
public:
    using Handle = std::uint32_t; // 0 = invalid

    struct Def {
        std::string name;
        SoundType type = SoundType::Flat;
        double range = 75.0;
        float maxVolume = 1.0f;
        Category category = Category::Sfx;
    };

    SoundSystem(Mixer& mixer, SampleCache& cache, std::uint32_t seed = 1) : mixer_(mixer), cache_(cache), rng_(seed) {}

    // cpSound3D::load: also picks the loop start position rand() % length (loops start mid-sample).
    // Returns 0 when the sample cannot be loaded (error filled).
    Handle create(const Def& def, std::string* error = nullptr);
    void destroy(Handle h);

    // add_sound_no_clone: (re)starts the sound (loops at their load-time random position, others at 0).
    void play(Handle h);
    void stop(Handle h); // remove_sound
    bool isPlaying(Handle h) const;

    void setPosition(Handle h, glm::vec3 p);
    void setMaxVolume(Handle h, float v);   // max volume (cpSound3D +0x20c)
    void setForceVolume(Handle h, bool on); // +0x22b: volume = max volume, no distance attenuation
    void setFrequency(Handle h, float hz);  // clamped like setFreq
    float originalFrequency(Handle h) const; // sample rate (cpSoundSample +0x238 via getOriginalFreq)

    void setListener(glm::vec3 position, glm::vec3 right);
    // update_sound_system: recomputes volume/pan of every playing sound. Call once per frame.
    void update();

    Mixer& mixer() { return mixer_; }
    VoiceId voice(Handle h) const;

private:
    struct Sound {
        Handle handle = 0;
        Def def;
        std::shared_ptr<const Sample> sample;
        glm::vec3 pos{};
        bool force = false;
        float freq = 0; // 0 = original
        double loopStart = 0;
        VoiceId voice = 0;
    };
    Sound* find(Handle h);
    const Sound* find(Handle h) const;
    void apply(Sound& s);

    Mixer& mixer_;
    SampleCache& cache_;
    std::minstd_rand rng_;
    std::vector<Sound> sounds_;
    Handle next_ = 1;
    glm::vec3 listenerPos_{};
    glm::vec3 listenerRight_{1, 0, 0};
};

} // namespace hr::audio
