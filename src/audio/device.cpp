#include "audio/device.h"

#include <SDL3/SDL.h>

#include "audio/mixer.h"

namespace hr::audio {

void AudioDevice::callback(void* user, SDL_AudioStream* stream, int additional, int)
{
    auto* self = static_cast<AudioDevice*>(user);
    const std::size_t frames = static_cast<std::size_t>(additional) / (2 * sizeof(float));
    if (frames == 0) return;
    self->scratch_.resize(frames * 2);
    self->mixer_->render(self->scratch_.data(), frames);
    SDL_PutAudioStreamData(stream, self->scratch_.data(), static_cast<int>(frames * 2 * sizeof(float)));
}

bool AudioDevice::open(Mixer& mixer, const std::string& deviceName, std::string& error, const std::string& driver)
{
    close();
    if (!driver.empty()) SDL_SetHint(SDL_HINT_AUDIO_DRIVER, driver.c_str());
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        error = std::string("SDL audio init: ") + SDL_GetError();
        return false;
    }
    SDL_AudioDeviceID dev = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
    if (!deviceName.empty()) {
        int n = 0;
        if (SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n)) {
            for (int i = 0; i < n; ++i)
                if (const char* name = SDL_GetAudioDeviceName(ids[i]); name && deviceName == name) dev = ids[i];
            SDL_free(ids);
        }
    }
    mixer_ = &mixer;
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, mixer.outputRate()};
    stream_ = SDL_OpenAudioDeviceStream(dev, &spec, &AudioDevice::callback, this);
    if (!stream_ || !SDL_ResumeAudioStreamDevice(stream_)) {
        error = std::string("SDL audio open: ") + SDL_GetError();
        close();
        return false;
    }
    return true;
}

void AudioDevice::setPaused(bool paused)
{
    if (stream_) paused ? SDL_PauseAudioStreamDevice(stream_) : SDL_ResumeAudioStreamDevice(stream_);
}

bool AudioDevice::paused() const { return stream_ && SDL_AudioDevicePaused(SDL_GetAudioStreamDevice(stream_)); }

void AudioDevice::close()
{
    if (!mixer_) return; // never opened: the subsystem was not initialised by us
    if (stream_) SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
    mixer_ = nullptr;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

std::vector<std::string> AudioDevice::playbackDevices()
{
    std::vector<std::string> out;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return out;
    int n = 0;
    if (SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n)) {
        for (int i = 0; i < n; ++i)
            if (const char* name = SDL_GetAudioDeviceName(ids[i])) out.emplace_back(name);
        SDL_free(ids);
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return out;
}

} // namespace hr::audio
