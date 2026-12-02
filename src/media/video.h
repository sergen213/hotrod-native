// Title video playback (videos/title.avi: AVI, MS-MPEG4 v2 "MP42", 320x240, 29.97 fps, no audio track; the original
// plays it through AVIFIL32 + MPG4C32.DLL while Title.ogg runs as game sound 0x0f, docs/re/audio.md §7).
// Decoded with FFmpeg (libavformat/libavcodec/libswscale) from memory, converted to RGBA8 top row first.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "render/renderer.h"

namespace hr::core {
class Vfs;
}

namespace hr::media {

struct VideoFrame {
    int width = 0, height = 0;
    double time = 0; // seconds from start
    std::vector<std::uint8_t> rgba;
};

class VideoDecoder {
public:
    VideoDecoder();
    ~VideoDecoder();
    VideoDecoder(const VideoDecoder&) = delete;
    VideoDecoder& operator=(const VideoDecoder&) = delete;

    bool open(std::vector<std::uint8_t> bytes, std::string& error);
    int width() const;
    int height() const;
    double fps() const;
    double duration() const; // seconds, 0 when unknown
    // Decodes the next frame; false at the end of the stream or on error.
    bool next(VideoFrame& out);

private:
    struct Impl;
    Impl* impl_;
};

// Streams a video into one renderer texture (same size as the video, Linear/Clamp, no mips).
class VideoPlayer {
public:
    bool open(const core::Vfs& vfs, std::string_view path, std::string& error);
    // Advances the clock by dt and uploads the newest due frame. Returns false once finished (end or skip()).
    bool update(double dt, render::IRenderer& renderer);
    void skip() { done_ = true; }
    bool finished() const { return done_; }
    render::TextureHandle texture() const { return texture_; }
    int width() const { return decoder_.width(); }
    int height() const { return decoder_.height(); }
    void release(render::IRenderer& renderer);

private:
    VideoDecoder decoder_;
    VideoFrame frame_, shown_; // decoded-ahead frame, frame currently in the texture
    bool havePending_ = false, done_ = false;
    double clock_ = 0;
    render::TextureHandle texture_ = 0;
};

} // namespace hr::media
