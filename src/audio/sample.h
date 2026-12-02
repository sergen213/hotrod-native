// Decoded sound data and the Vfs-backed sample cache.
// The original keeps every sound fully decoded in a DirectSound buffer (cpWavSample / cpOggSample in CineSound.dll,
// docs/re/audio.md §2); we do the same with float PCM. WAV is decoded by SDL (PCM, ADPCM, ...), OGG by stb_vorbis.
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace hr::core {
class Vfs;
}

namespace hr::audio {

struct Sample {
    int rate = 0;            // frames per second
    int channels = 0;        // 1 or 2
    std::vector<float> data; // interleaved, [-1,1]
    std::size_t frames() const { return channels > 0 ? data.size() / static_cast<std::size_t>(channels) : 0; }
    double seconds() const { return rate > 0 ? static_cast<double>(frames()) / rate : 0.0; }
};

std::optional<Sample> decodeWav(std::span<const std::uint8_t> bytes, std::string& error);
std::optional<Sample> decodeOgg(std::span<const std::uint8_t> bytes, std::string& error);
// Chooses the decoder from the content ("RIFF" / "OggS").
std::optional<Sample> decodeSound(std::span<const std::uint8_t> bytes, std::string& error);

// Thread-safe cache of decoded samples keyed by the normalised Vfs path. Names are looked up like the original
// (resource.rod first, then the addPath dirs "sounds", "ogg", ..., case-insensitive), so "Title.ogg" and
// "ButtonClick.WAV" resolve without a directory.
class SampleCache {
public:
    explicit SampleCache(const core::Vfs& vfs) : vfs_(vfs) {}
    std::shared_ptr<const Sample> get(std::string_view name, std::string* error = nullptr);
    void clear();

private:
    const core::Vfs& vfs_;
    std::mutex mutex_;
    std::unordered_map<std::string, std::shared_ptr<const Sample>> samples_;
};

} // namespace hr::audio
