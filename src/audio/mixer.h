// Software mixer: float stereo output, N voices with gain / pan / playback rate (linear-interpolated resampling) /
// loop / gain fades, per-category and master volumes. render() is the only thing the device thread calls; every
// method is thread-safe. Without a device, render() is the deterministic offline mode used by tests.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "audio/sample.h"

namespace hr::audio {

enum class Category : std::uint8_t { Sfx, Music, Voice, Count };

using VoiceId = std::uint32_t; // 0 = invalid

struct PlayParams {
    float gain = 1.0f;     // linear amplitude
    float panDb = 0.0f;    // DirectSound-style: > 0 attenuates the left channel by panDb dB, < 0 the right one
    float rate = 0.0f;     // playback frequency in Hz (DirectSound SetFrequency); 0 = the sample's own rate
    bool loop = false;
    double startFrame = 0; // start position (frames of the sample)
    Category category = Category::Sfx;
};

// DirectSound volume law: millibels of attenuation -> linear amplitude (-10000 mB = DSBVOLUME_MIN = silence).
float millibelsToGain(float mB);
// Per-channel gains of a DirectSound pan in dB (only the opposite channel is attenuated).
void panGains(float panDb, float& left, float& right);

class Mixer {
public:
    // CineSound plays at most 32 sounds at once (update_sound_system @10006e60 stops the rest).
    static constexpr std::size_t kMaxVoices = 32;

    explicit Mixer(int outputRate) : rate_(outputRate) {}
    int outputRate() const { return rate_; }

    // Returns 0 when the sample is null/empty or every voice is busy.
    VoiceId play(std::shared_ptr<const Sample> sample, const PlayParams& params);
    void stop(VoiceId id);
    void stopAll();
    bool playing(VoiceId id) const;

    void setGain(VoiceId id, float gain);
    void setPan(VoiceId id, float panDb);
    void setRate(VoiceId id, float hz); // 0 = sample rate
    // Ramps the gain linearly to target over seconds; stops the voice at the end when stopAtEnd.
    void fade(VoiceId id, float target, float seconds, bool stopAtEnd = false);
    double position(VoiceId id) const; // frames of the sample, -1 when not playing

    void setMasterVolume(float v);
    void setCategoryVolume(Category c, float v);
    float categoryVolume(Category c) const;

    std::size_t activeVoices() const;

    // Mixes `frames` stereo frames (interleaved L,R) into out (overwrites). Advances all voices.
    void render(float* out, std::size_t frames);
    // Total frames rendered so far (offline clock / device liveness check).
    std::uint64_t renderedFrames() const;

private:
    struct Voice {
        VoiceId id = 0;
        std::shared_ptr<const Sample> sample;
        double pos = 0;
        float rate = 0;
        float gain = 1, panDb = 0;
        float fadeTarget = 1, fadeStep = 0;
        bool fadeStop = false, loop = false;
        Category category = Category::Sfx;
    };
    Voice* find(VoiceId id);
    const Voice* find(VoiceId id) const;

    mutable std::mutex mutex_;
    int rate_;
    std::vector<Voice> voices_;
    VoiceId nextId_ = 1;
    float master_ = 1.0f;
    float category_[static_cast<int>(Category::Count)] = {1.0f, 1.0f, 1.0f};
    std::uint64_t rendered_ = 0;
};

} // namespace hr::audio
