#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace hr::audio {

float millibelsToGain(float mB)
{
    if (mB <= -10000.0f) return 0.0f;
    return std::pow(10.0f, std::min(mB, 0.0f) / 2000.0f);
}

void panGains(float panDb, float& left, float& right)
{
    left = panDb > 0 ? std::pow(10.0f, -panDb / 20.0f) : 1.0f;
    right = panDb < 0 ? std::pow(10.0f, panDb / 20.0f) : 1.0f;
}

Mixer::Voice* Mixer::find(VoiceId id)
{
    for (auto& v : voices_)
        if (v.id == id) return &v;
    return nullptr;
}

const Mixer::Voice* Mixer::find(VoiceId id) const
{
    for (auto& v : voices_)
        if (v.id == id) return &v;
    return nullptr;
}

VoiceId Mixer::play(std::shared_ptr<const Sample> sample, const PlayParams& p)
{
    if (!sample || sample->frames() == 0) return 0;
    std::lock_guard lock(mutex_);
    if (voices_.size() >= kMaxVoices) return 0;
    Voice v;
    v.id = nextId_++;
    if (nextId_ == 0) nextId_ = 1;
    v.pos = std::clamp(p.startFrame, 0.0, static_cast<double>(sample->frames() - 1));
    v.sample = std::move(sample);
    v.rate = p.rate;
    v.gain = v.fadeTarget = p.gain;
    v.panDb = p.panDb;
    v.loop = p.loop;
    v.category = p.category;
    voices_.push_back(std::move(v));
    return voices_.back().id;
}

void Mixer::stop(VoiceId id)
{
    std::lock_guard lock(mutex_);
    std::erase_if(voices_, [id](const Voice& v) { return v.id == id; });
}

void Mixer::stopAll()
{
    std::lock_guard lock(mutex_);
    voices_.clear();
}

bool Mixer::playing(VoiceId id) const
{
    std::lock_guard lock(mutex_);
    return id != 0 && find(id) != nullptr;
}

void Mixer::setGain(VoiceId id, float gain)
{
    std::lock_guard lock(mutex_);
    if (auto* v = find(id)) {
        v->gain = v->fadeTarget = gain;
        v->fadeStep = 0;
    }
}

void Mixer::setPan(VoiceId id, float panDb)
{
    std::lock_guard lock(mutex_);
    if (auto* v = find(id)) v->panDb = panDb;
}

void Mixer::setRate(VoiceId id, float hz)
{
    std::lock_guard lock(mutex_);
    if (auto* v = find(id)) v->rate = hz;
}

void Mixer::fade(VoiceId id, float target, float seconds, bool stopAtEnd)
{
    std::lock_guard lock(mutex_);
    auto* v = find(id);
    if (!v) return;
    v->fadeTarget = target;
    v->fadeStop = stopAtEnd;
    const float frames = std::max(1.0f, seconds * static_cast<float>(rate_));
    v->fadeStep = (target - v->gain) / frames;
    if (v->fadeStep == 0) v->fadeStep = target >= v->gain ? 1e-9f : -1e-9f; // still completes (and stops)
}

double Mixer::position(VoiceId id) const
{
    std::lock_guard lock(mutex_);
    const auto* v = find(id);
    return v ? v->pos : -1.0;
}

void Mixer::setMasterVolume(float v)
{
    std::lock_guard lock(mutex_);
    master_ = v;
}

void Mixer::setCategoryVolume(Category c, float v)
{
    std::lock_guard lock(mutex_);
    category_[static_cast<int>(c)] = v;
}

float Mixer::categoryVolume(Category c) const
{
    std::lock_guard lock(mutex_);
    return category_[static_cast<int>(c)];
}

std::size_t Mixer::activeVoices() const
{
    std::lock_guard lock(mutex_);
    return voices_.size();
}

std::uint64_t Mixer::renderedFrames() const
{
    std::lock_guard lock(mutex_);
    return rendered_;
}

void Mixer::render(float* out, std::size_t frames)
{
    std::memset(out, 0, frames * 2 * sizeof(float));
    std::lock_guard lock(mutex_);
    rendered_ += frames;
    for (auto& v : voices_) {
        const Sample& s = *v.sample;
        const std::size_t n = s.frames();
        const int ch = s.channels;
        const double step = (v.rate > 0 ? v.rate : static_cast<float>(s.rate)) / static_cast<double>(rate_);
        float gl, gr;
        panGains(v.panDb, gl, gr);
        const float cat = master_ * category_[static_cast<int>(v.category)];
        for (std::size_t f = 0; f < frames; ++f) {
            if (v.pos >= static_cast<double>(n)) {
                if (!v.loop) {
                    v.sample = nullptr; // finished, removed below
                    break;
                }
                v.pos = std::fmod(v.pos, static_cast<double>(n));
            }
            const std::size_t i0 = static_cast<std::size_t>(v.pos);
            std::size_t i1 = i0 + 1;
            if (i1 >= n) i1 = v.loop ? 0 : i0;
            const float t = static_cast<float>(v.pos - static_cast<double>(i0));
            const float* a = &s.data[i0 * ch];
            const float* b = &s.data[i1 * ch];
            const float l = a[0] + (b[0] - a[0]) * t;
            const float r = ch == 2 ? a[1] + (b[1] - a[1]) * t : l;
            const float g = v.gain * cat;
            out[2 * f] += l * g * gl;
            out[2 * f + 1] += r * g * gr;
            v.pos += step;
            if (v.fadeStep != 0) {
                v.gain += v.fadeStep;
                if ((v.fadeStep > 0) == (v.gain >= v.fadeTarget)) {
                    v.gain = v.fadeTarget;
                    v.fadeStep = 0;
                    if (v.fadeStop) {
                        v.sample = nullptr;
                        break;
                    }
                }
            }
        }
    }
    std::erase_if(voices_, [](const Voice& v) { return !v.sample; });
}

} // namespace hr::audio
