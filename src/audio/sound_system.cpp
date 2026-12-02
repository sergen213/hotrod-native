#include "audio/sound_system.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

#include "audio/sample.h"

namespace hr::audio {

Effect compute3dEffect(SoundType type, glm::vec3 soundPos, double range, float maxVolume, bool forceVolume,
                       glm::vec3 listenerPos, glm::vec3 listenerRight)
{
    const glm::vec3 delta = soundPos - listenerPos;
    double d = glm::length(delta);
    if (d == 0.0) d = 0.01f; // [0x1001bf98]
    float v = 0.0f;
    if (d <= range) {
        const double k = d / range + 1.0;
        v = static_cast<float>(1.0 / (k * k));
    }
    if (type == SoundType::Flat) v = 1.0f;
    if (type == SoundType::Loop) v *= 1.75f;       // [0x1001bf90]
    if (type == SoundType::Positional) v *= 1.2f;  // [0x1001bf88]
    v = std::clamp(v, 0.0f, 1.0f);
    if (type != SoundType::Flat) v *= 0.925f;      // [0x1001bf78]
    if (maxVolume < v) v = maxVolume;
    Effect e;
    if (type == SoundType::Loop && d > range * 0.1) { // [0x1001bf70]
        const float x = glm::dot(glm::normalize(delta), listenerRight);
        e.pan = -(x * x * x) * 50.0f;                   // [0x1001bf68]
    }
    if (forceVolume) v = maxVolume;
    e.volume = v;
    return e;
}

float cineVolumeToGain(float volume)
{
    // fsubr 1.0; fadd st,st; fmul 5000.0; ftol; fchs
    return millibelsToGain(-std::trunc((1.0f - volume) * 2.0f * 5000.0f));
}

float cinePanToDb(float pan)
{
    return std::trunc(std::clamp(pan, -100.0f, 100.0f) * 10.0f) / 100.0f;
}

float cineClampFrequency(float hz)
{
    return std::clamp(hz, 1000.0f, 45000.0f);
}

SoundSystem::Sound* SoundSystem::find(Handle h)
{
    for (auto& s : sounds_)
        if (s.handle == h) return &s;
    return nullptr;
}

const SoundSystem::Sound* SoundSystem::find(Handle h) const
{
    for (auto& s : sounds_)
        if (s.handle == h) return &s;
    return nullptr;
}

SoundSystem::Handle SoundSystem::create(const Def& def, std::string* error)
{
    auto sample = cache_.get(def.name, error);
    if (!sample) return 0;
    Sound s;
    s.handle = next_++;
    s.def = def;
    s.loopStart = static_cast<double>(rng_() % sample->frames());
    s.sample = std::move(sample);
    sounds_.push_back(std::move(s));
    return sounds_.back().handle;
}

void SoundSystem::destroy(Handle h)
{
    stop(h);
    std::erase_if(sounds_, [h](const Sound& s) { return s.handle == h; });
}

void SoundSystem::apply(Sound& s)
{
    const Effect e = compute3dEffect(s.def.type, s.pos, s.def.range, s.def.maxVolume, s.force, listenerPos_,
                                     listenerRight_);
    mixer_.setGain(s.voice, cineVolumeToGain(e.volume));
    mixer_.setPan(s.voice, cinePanToDb(e.pan));
}

void SoundSystem::play(Handle h)
{
    Sound* s = find(h);
    if (!s) return;
    mixer_.stop(s->voice);
    PlayParams p;
    p.loop = s->def.type == SoundType::Loop;
    p.startFrame = p.loop ? s->loopStart : 0.0;
    p.rate = s->freq;
    p.category = s->def.category;
    p.gain = 0.0f;
    s->voice = mixer_.play(s->sample, p);
    apply(*s);
}

void SoundSystem::stop(Handle h)
{
    if (Sound* s = find(h)) {
        mixer_.stop(s->voice);
        s->voice = 0;
    }
}

bool SoundSystem::isPlaying(Handle h) const
{
    const Sound* s = find(h);
    return s && mixer_.playing(s->voice);
}

void SoundSystem::setPosition(Handle h, glm::vec3 p)
{
    if (Sound* s = find(h)) s->pos = p;
}

void SoundSystem::setMaxVolume(Handle h, float v)
{
    if (Sound* s = find(h)) s->def.maxVolume = v;
}

void SoundSystem::setForceVolume(Handle h, bool on)
{
    if (Sound* s = find(h)) s->force = on;
}

void SoundSystem::setFrequency(Handle h, float hz)
{
    if (Sound* s = find(h)) {
        s->freq = cineClampFrequency(hz);
        mixer_.setRate(s->voice, s->freq);
    }
}

float SoundSystem::originalFrequency(Handle h) const
{
    const Sound* s = find(h);
    return s ? static_cast<float>(s->sample->rate) : 0.0f;
}

VoiceId SoundSystem::voice(Handle h) const
{
    const Sound* s = find(h);
    return s ? s->voice : 0;
}

void SoundSystem::setListener(glm::vec3 position, glm::vec3 right)
{
    listenerPos_ = position;
    listenerRight_ = right;
}

void SoundSystem::update()
{
    for (auto& s : sounds_)
        if (s.voice && mixer_.playing(s.voice)) apply(s);
}

} // namespace hr::audio
