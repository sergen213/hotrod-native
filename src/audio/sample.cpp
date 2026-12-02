#include "audio/sample.h"

#include <climits>
#include <cstring>
#include <memory>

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
    // Streamed decode with a length cap: stb_vorbis_decode_memory doubles an int buffer for as long as packets
    // keep coming, so a small stream of empty packets overflowed it (negative malloc). The longest shipped
    // track is 54 s; 10 minutes at 48 kHz is far beyond any game sound.
    constexpr std::size_t kMaxFrames = 10 * 60 * 48000;
    int err = 0;
    if (bytes.size() > INT_MAX) {
        error = "OGG: file too large";
        return std::nullopt;
    }
    // All decoder state lives in a fixed arena: codebook sizes come from the stream (16M entries x 256 books in
    // a few header bytes), and stb_vorbis would otherwise malloc whatever the header asks for.
    constexpr int kArena = 8 << 20;
    const auto arena = std::make_unique_for_overwrite<char[]>(kArena);
    const stb_vorbis_alloc alloc{arena.get(), kArena};
    stb_vorbis* v = stb_vorbis_open_memory(bytes.data(), static_cast<int>(bytes.size()), &err, &alloc);
    if (!v) {
        error = "OGG: invalid Vorbis stream";
        return std::nullopt;
    }
    const stb_vorbis_info info = stb_vorbis_get_info(v);
    if (info.channels < 1 || info.channels > 2) {
        stb_vorbis_close(v);
        error = "OGG: unsupported channel count";
        return std::nullopt;
    }
    Sample s{static_cast<int>(info.sample_rate), info.channels, {}};
    short pcm[4096];
    for (;;) {
        const int frames = stb_vorbis_get_samples_short_interleaved(v, info.channels, pcm, 4096);
        if (frames <= 0) break;
        if (s.data.size() / std::size_t(info.channels) + std::size_t(frames) > kMaxFrames) {
            stb_vorbis_close(v);
            error = "OGG: stream longer than 10 minutes";
            return std::nullopt;
        }
        for (int i = 0; i < frames * info.channels; ++i) s.data.push_back(pcm[i] / 32768.0f);
    }
    stb_vorbis_close(v);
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
