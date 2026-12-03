// SDL3 playback device feeding a Mixer from SDL's audio thread. SDL converts/resamples from the mixer rate to the
// device format. The mixer runs at the original's primary-buffer rate by default (22050 Hz, 16-bit stereo,
// CineSound snd_init @10006540), which also reproduces its band limit.
#pragma once

#include <string>
#include <vector>

struct SDL_AudioStream;

namespace hr::audio {

class Mixer;

inline constexpr int kOriginalMixRate = 22050;

class AudioDevice {
public:
    AudioDevice() = default;
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;
    ~AudioDevice() { close(); }

    // deviceName empty (or not found) = default device. driver non-empty = SDL audio driver hint (e.g. "dummy").
    bool open(Mixer& mixer, const std::string& deviceName, std::string& error, const std::string& driver = {});
    void close();
    bool isOpen() const { return stream_ != nullptr; }
    // Stops/resumes playback (settings.json display.pauseOnFocusLoss); the mixer keeps its voices.
    void setPaused(bool paused);
    bool paused() const;

    // Needs the SDL audio subsystem; initialises it temporarily when necessary.
    static std::vector<std::string> playbackDevices();

private:
    SDL_AudioStream* stream_ = nullptr;
    Mixer* mixer_ = nullptr;
    std::vector<float> scratch_;
    static void callback(void* user, SDL_AudioStream* stream, int additional, int total);
};

} // namespace hr::audio
