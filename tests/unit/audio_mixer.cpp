#include <cmath>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

#include "audio/mixer.h"
#include "audio/sound_system.h"

using namespace hr::audio;

namespace {

std::shared_ptr<const Sample> constant(float v, std::size_t frames, int rate = 22050)
{
    return std::make_shared<const Sample>(Sample{rate, 1, std::vector<float>(frames, v)});
}

std::shared_ptr<const Sample> sine(float hz, std::size_t frames, int rate = 22050)
{
    Sample s{rate, 1, std::vector<float>(frames)};
    for (std::size_t i = 0; i < frames; ++i) s.data[i] = std::sin(2 * std::numbers::pi_v<float> * hz * i / rate);
    return std::make_shared<const Sample>(std::move(s));
}

std::vector<float> render(Mixer& m, std::size_t frames)
{
    std::vector<float> out(frames * 2);
    m.render(out.data(), frames);
    return out;
}

// Rising zero crossings of the left channel per second.
double frequency(const std::vector<float>& stereo, int rate)
{
    int n = 0;
    for (std::size_t i = 2; i < stereo.size(); i += 2)
        if (stereo[i - 2] < 0 && stereo[i] >= 0) ++n;
    return n * rate / (stereo.size() / 2.0);
}

} // namespace

TEST(AudioMixer, DirectSoundLaws)
{
    EXPECT_FLOAT_EQ(millibelsToGain(0), 1.0f);
    EXPECT_NEAR(millibelsToGain(-2000), 0.1f, 1e-6);
    EXPECT_EQ(millibelsToGain(-10000), 0.0f);
    float l, r;
    panGains(6.0f, l, r); // right: left channel attenuated 6 dB
    EXPECT_NEAR(l, 0.501f, 1e-3);
    EXPECT_FLOAT_EQ(r, 1.0f);
    panGains(-20.0f, l, r);
    EXPECT_FLOAT_EQ(l, 1.0f);
    EXPECT_NEAR(r, 0.1f, 1e-6);
}

TEST(AudioMixer, GainPanAndCategories)
{
    Mixer m(22050);
    PlayParams p;
    p.gain = 0.5f;
    p.panDb = -20.0f;
    p.loop = true;
    p.category = Category::Music;
    const VoiceId v = m.play(constant(0.8f, 100), p);
    ASSERT_NE(v, 0u);
    auto out = render(m, 10);
    EXPECT_NEAR(out[0], 0.4f, 1e-6);
    EXPECT_NEAR(out[1], 0.04f, 1e-6);
    m.setCategoryVolume(Category::Music, 0.5f);
    m.setMasterVolume(0.5f);
    out = render(m, 10);
    EXPECT_NEAR(out[0], 0.1f, 1e-6);
    m.setCategoryVolume(Category::Sfx, 0.0f); // other category: no effect
    EXPECT_NEAR(render(m, 1)[0], 0.1f, 1e-6);
}

TEST(AudioMixer, PitchResamplesByRate)
{
    Mixer m(22050);
    PlayParams p;
    p.loop = true;
    const VoiceId v = m.play(sine(441.0f, 22050), p);
    EXPECT_NEAR(frequency(render(m, 22050), 22050), 441.0, 3.0);
    m.setRate(v, 44100.0f); // double speed
    EXPECT_NEAR(frequency(render(m, 22050), 22050), 882.0, 3.0);
    m.setRate(v, 11025.0f);
    EXPECT_NEAR(frequency(render(m, 22050), 22050), 220.5, 3.0);
    // A 44.1 kHz sample on a 22.05 kHz mixer plays at its own speed.
    Mixer m2(22050);
    m2.play(sine(441.0f, 44100, 44100), p);
    EXPECT_NEAR(frequency(render(m2, 22050), 22050), 441.0, 3.0);
}

TEST(AudioMixer, LoopingAndOneShot)
{
    Mixer m(22050);
    PlayParams loop;
    loop.loop = true;
    const VoiceId a = m.play(constant(0.25f, 100), loop);
    const VoiceId b = m.play(constant(0.5f, 100), {});
    auto out = render(m, 150);
    EXPECT_NEAR(out[2 * 99], 0.75f, 1e-6);  // both
    EXPECT_NEAR(out[2 * 100], 0.25f, 1e-6); // one-shot ended
    EXPECT_TRUE(m.playing(a));
    EXPECT_FALSE(m.playing(b));
    render(m, 1000);
    EXPECT_TRUE(m.playing(a));
    EXPECT_NEAR(m.position(a), 1150 % 100, 1e-9);
}

TEST(AudioMixer, FadeStopsAndVoiceLimit)
{
    Mixer m(1000);
    PlayParams loop;
    loop.loop = true;
    const VoiceId v = m.play(constant(1.0f, 10), loop);
    m.fade(v, 0.0f, 0.1f, true); // 100 frames
    auto out = render(m, 200);
    EXPECT_NEAR(out[2 * 50], 0.5f, 0.02f);
    EXPECT_FALSE(m.playing(v));
    for (std::size_t i = 0; i < Mixer::kMaxVoices; ++i) EXPECT_NE(m.play(constant(0, 10), loop), 0u);
    EXPECT_EQ(m.play(constant(0, 10), loop), 0u);
}

TEST(AudioCine, VolumePanFrequency)
{
    EXPECT_FLOAT_EQ(cineVolumeToGain(1.0f), 1.0f);
    EXPECT_NEAR(cineVolumeToGain(0.9f), std::pow(10.0f, -0.5f), 1e-4); // -1000 mB
    EXPECT_EQ(cineVolumeToGain(0.0f), 0.0f);
    EXPECT_FLOAT_EQ(cinePanToDb(-50.0f), -5.0f);
    EXPECT_FLOAT_EQ(cinePanToDb(250.0f), 10.0f);
    EXPECT_FLOAT_EQ(cineClampFrequency(0.0f), 1000.0f);
    EXPECT_FLOAT_EQ(cineClampFrequency(90000.0f), 45000.0f);
}

TEST(AudioCine, ThreeDEffect)
{
    const glm::vec3 o{0, 0, 0}, right{1, 0, 0};
    // Flat: full volume at any distance, capped by max volume.
    EXPECT_FLOAT_EQ(compute3dEffect(SoundType::Flat, {1000, 0, 0}, 75, 1.0f, false, o, right).volume, 1.0f);
    EXPECT_FLOAT_EQ(compute3dEffect(SoundType::Flat, {0, 0, 0}, 75, 0.3f, false, o, right).volume, 0.3f);
    // Positional at d = range: 1/(1+1)^2 * 1.2 * 0.925.
    EXPECT_NEAR(compute3dEffect(SoundType::Positional, {0, 0, 25}, 25, 1.0f, false, o, right).volume, 0.2775f, 1e-5);
    EXPECT_FLOAT_EQ(compute3dEffect(SoundType::Positional, {0, 0, 26}, 25, 1.0f, false, o, right).volume, 0.0f);
    // Loop: 1.75 boost clamps to 1 then 0.925; pan -(x^3)*50 beyond 10% of range.
    const Effect e = compute3dEffect(SoundType::Loop, {10, 0, 0}, 75, 1.0f, false, o, right);
    EXPECT_NEAR(e.volume, 0.925f, 1e-6);
    EXPECT_FLOAT_EQ(e.pan, -50.0f);
    EXPECT_FLOAT_EQ(compute3dEffect(SoundType::Loop, {5, 0, 0}, 75, 1.0f, false, o, right).pan, 0.0f);
    // Force volume ignores distance.
    EXPECT_FLOAT_EQ(compute3dEffect(SoundType::Loop, {500, 0, 0}, 25, 0.8f, true, o, right).volume, 0.8f);
}
