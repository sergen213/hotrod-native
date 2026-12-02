#include "media/video.h"

#include <algorithm>
#include <cstring>
#include <utility>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

#include "core/vfs.h"

namespace hr::media {

struct VideoDecoder::Impl {
    std::vector<std::uint8_t> bytes;
    std::size_t pos = 0;
    AVIOContext* io = nullptr;
    AVFormatContext* fmt = nullptr;
    AVCodecContext* codec = nullptr;
    SwsContext* sws = nullptr;
    AVPacket* pkt = nullptr;
    AVFrame* frame = nullptr;
    int stream = -1;
    bool flushed = false;

    ~Impl()
    {
        sws_freeContext(sws);
        av_frame_free(&frame);
        av_packet_free(&pkt);
        avcodec_free_context(&codec);
        avformat_close_input(&fmt);
        if (io) av_freep(&io->buffer);
        avio_context_free(&io);
    }

    static int read(void* opaque, std::uint8_t* buf, int size)
    {
        auto* self = static_cast<Impl*>(opaque);
        const std::size_t n = std::min<std::size_t>(static_cast<std::size_t>(size), self->bytes.size() - self->pos);
        if (n == 0) return AVERROR_EOF;
        std::memcpy(buf, self->bytes.data() + self->pos, n);
        self->pos += n;
        return static_cast<int>(n);
    }

    static std::int64_t seek(void* opaque, std::int64_t offset, int whence)
    {
        auto* self = static_cast<Impl*>(opaque);
        const auto size = static_cast<std::int64_t>(self->bytes.size());
        if (whence & AVSEEK_SIZE) return size;
        std::int64_t base = 0;
        switch (whence & 3) {
        case SEEK_CUR: base = static_cast<std::int64_t>(self->pos); break;
        case SEEK_END: base = size; break;
        default: break;
        }
        const std::int64_t p = base + offset;
        if (p < 0 || p > size) return -1;
        self->pos = static_cast<std::size_t>(p);
        return p;
    }
};

VideoDecoder::VideoDecoder() : impl_(new Impl) {}
VideoDecoder::~VideoDecoder() { delete impl_; }

bool VideoDecoder::open(std::vector<std::uint8_t> bytes, std::string& error)
{
    delete impl_;
    impl_ = new Impl;
    Impl& d = *impl_;
    d.bytes = std::move(bytes);
    constexpr int kBuf = 64 * 1024;
    auto* buf = static_cast<std::uint8_t*>(av_malloc(kBuf));
    d.io = avio_alloc_context(buf, kBuf, 0, &d, &Impl::read, nullptr, &Impl::seek);
    d.fmt = avformat_alloc_context();
    if (!d.io || !d.fmt) {
        error = "video: out of memory";
        return false;
    }
    d.fmt->pb = d.io;
    if (avformat_open_input(&d.fmt, nullptr, nullptr, nullptr) < 0 || avformat_find_stream_info(d.fmt, nullptr) < 0) {
        error = "video: cannot parse container";
        return false;
    }
    const AVCodec* codec = nullptr;
    d.stream = av_find_best_stream(d.fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (d.stream < 0 || !codec) {
        error = "video: no decodable video stream";
        return false;
    }
    d.codec = avcodec_alloc_context3(codec);
    if (!d.codec || avcodec_parameters_to_context(d.codec, d.fmt->streams[d.stream]->codecpar) < 0 ||
        avcodec_open2(d.codec, codec, nullptr) < 0) {
        error = std::string("video: cannot open codec ") + codec->name;
        return false;
    }
    d.pkt = av_packet_alloc();
    d.frame = av_frame_alloc();
    return d.pkt && d.frame;
}

int VideoDecoder::width() const { return impl_->codec ? impl_->codec->width : 0; }
int VideoDecoder::height() const { return impl_->codec ? impl_->codec->height : 0; }

double VideoDecoder::fps() const
{
    if (!impl_->fmt || impl_->stream < 0) return 0;
    const AVRational r = impl_->fmt->streams[impl_->stream]->avg_frame_rate;
    return r.den ? av_q2d(r) : 0;
}

double VideoDecoder::duration() const
{
    return impl_->fmt && impl_->fmt->duration > 0 ? impl_->fmt->duration / static_cast<double>(AV_TIME_BASE) : 0;
}

bool VideoDecoder::next(VideoFrame& out)
{
    Impl& d = *impl_;
    if (!d.codec) return false;
    for (;;) {
        const int r = avcodec_receive_frame(d.codec, d.frame);
        if (r == 0) break;
        if (r != AVERROR(EAGAIN) || d.flushed) return false;
        // Feed the next packet of our stream (or flush at EOF).
        for (;;) {
            if (av_read_frame(d.fmt, d.pkt) < 0) {
                avcodec_send_packet(d.codec, nullptr);
                d.flushed = true;
                break;
            }
            const bool ours = d.pkt->stream_index == d.stream;
            if (ours) avcodec_send_packet(d.codec, d.pkt);
            av_packet_unref(d.pkt);
            if (ours) break;
        }
    }
    const int w = d.frame->width, h = d.frame->height;
    d.sws = sws_getCachedContext(d.sws, w, h, static_cast<AVPixelFormat>(d.frame->format), w, h, AV_PIX_FMT_RGBA,
                                 SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!d.sws) return false;
    out.width = w;
    out.height = h;
    out.rgba.resize(static_cast<std::size_t>(w) * h * 4);
    std::uint8_t* dst[4] = {out.rgba.data(), nullptr, nullptr, nullptr};
    const int dstStride[4] = {w * 4, 0, 0, 0};
    sws_scale(d.sws, d.frame->data, d.frame->linesize, 0, h, dst, dstStride);
    const std::int64_t ts = d.frame->best_effort_timestamp;
    out.time = ts == AV_NOPTS_VALUE ? 0.0 : ts * av_q2d(d.fmt->streams[d.stream]->time_base);
    av_frame_unref(d.frame);
    return true;
}

bool VideoPlayer::open(const core::Vfs& vfs, std::string_view path, std::string& error)
{
    auto bytes = vfs.read(path);
    if (!bytes) {
        error = std::string(path) + ": not found";
        return false;
    }
    done_ = !decoder_.open(std::move(*bytes), error);
    clock_ = 0;
    havePending_ = false;
    return !done_;
}

bool VideoPlayer::update(double dt, render::IRenderer& renderer)
{
    if (done_) return false;
    clock_ += dt;
    bool due = false;
    // Skip to the newest frame whose time has come (keeps up when the game runs slower than the video); the first
    // frame is always shown immediately.
    for (;;) {
        if (!havePending_) {
            if (!decoder_.next(frame_)) {
                done_ = true;
                break;
            }
            havePending_ = true;
        }
        if (frame_.time > clock_ && (due || texture_ != 0)) break;
        std::swap(frame_, shown_);
        havePending_ = false;
        due = true;
    }
    if (due && texture_ == 0) {
        render::TextureDesc desc;
        desc.width = static_cast<std::uint32_t>(shown_.width);
        desc.height = static_cast<std::uint32_t>(shown_.height);
        desc.filter = render::Filter::Linear;
        desc.wrapU = desc.wrapV = render::Wrap::Clamp;
        desc.generateMips = false;
        desc.pixels = shown_.rgba;
        desc.debugName = "video";
        texture_ = renderer.createTexture(desc);
    } else if (due) {
        renderer.updateTexture(texture_, shown_.rgba);
    }
    return !done_;
}

void VideoPlayer::release(render::IRenderer& renderer)
{
    if (texture_) renderer.destroyTexture(texture_);
    texture_ = 0;
}

} // namespace hr::media
