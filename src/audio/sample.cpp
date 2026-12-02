#include "audio/sample.h"

#include <cstring>

#include <SDL3/SDL.h>

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include "core/vfs.h"

namespace hr::audio {

std::optional<Sample> decodeWav(std::span<const std::uint8_t> bytes, std::string& error)
{
    SDL_IOStream* io = SDL_IOFromConstMem(bytes.data(), bytes.size());
    SDL_AudioSpec spec{};
    Uint8* buf = nullptr;
    Uint32 len = 0;
    if (!io || !SDL_LoadWAV_IO(io, true, &spec, &buf, &len)) {
        error = std::string("WAV: ") + SDL_GetError();
        return std::nullopt;
    }
    const SDL_AudioSpec dst{SDL_AUDIO_F32, spec.channels, spec.freq};
    Uint8* out = nullptr;
    int outLen = 0;
    const bool ok = SDL_ConvertAudioSamples(&spec, buf, static_cast<int>(len), &dst, &out, &outLen);
    SDL_free(buf);
    if (!ok) {
        error = std::string("WAV convert: ") + SDL_GetError();
        return std::nullopt;
    }
    if (spec.channels < 1 || spec.channels > 2) {
        SDL_free(out);
        error = "WAV: unsupported channel count";
        return std::nullopt;
    }
    Sample s{spec.freq, spec.channels, std::vector<float>(static_cast<std::size_t>(outLen) / sizeof(float))};
    std::memcpy(s.data.data(), out, s.data.size() * sizeof(float));
    SDL_free(out);
    return s;
}

std::optional<Sample> decodeOgg(std::span<const std::uint8_t> bytes, std::string& error)
{
    int channels = 0, rate = 0;
    short* pcm = nullptr;
    const int frames = stb_vorbis_decode_memory(bytes.data(), static_cast<int>(bytes.size()), &channels, &rate, &pcm);
    if (frames < 0 || !pcm) {
        error = "OGG: invalid Vorbis stream";
        return std::nullopt;
    }
    if (channels < 1 || channels > 2) {
        std::free(pcm);
        error = "OGG: unsupported channel count";
        return std::nullopt;
    }
    Sample s{rate, channels, std::vector<float>(static_cast<std::size_t>(frames) * channels)};
    for (std::size_t i = 0; i < s.data.size(); ++i) s.data[i] = pcm[i] / 32768.0f;
    std::free(pcm);
    return s;
}

std::optional<Sample> decodeSound(std::span<const std::uint8_t> bytes, std::string& error)
{
    if (bytes.size() >= 4 && std::memcmp(bytes.data(), "OggS", 4) == 0) return decodeOgg(bytes, error);
    if (bytes.size() >= 4 && std::memcmp(bytes.data(), "RIFF", 4) == 0) return decodeWav(bytes, error);
    error = "unknown sound format";
    return std::nullopt;
}

std::shared_ptr<const Sample> SampleCache::get(std::string_view name, std::string* error)
{
    const std::string key = core::normalisePath(name);
    std::lock_guard lock(mutex_);
    if (auto it = samples_.find(key); it != samples_.end()) return it->second;
    std::string err;
    std::shared_ptr<const Sample> result;
    if (auto bytes = vfs_.read(key)) {
        if (auto s = decodeSound(*bytes, err)) result = std::make_shared<const Sample>(std::move(*s));
    } else {
        err = "not found";
    }
    if (!result) {
        if (error) *error = std::string(name) + ": " + err;
        return nullptr;
    }
    samples_.emplace(key, result);
    return result;
}

void SampleCache::clear()
{
    std::lock_guard lock(mutex_);
    samples_.clear();
}

} // namespace hr::audio
