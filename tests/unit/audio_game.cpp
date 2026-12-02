// Tests against the original game data (skipped when absent): every sound decodes, the cpGameSounds table and the
// engine model resolve, and an offline engine sweep follows the tach like cpJeep::updateEngineSound (0x42aee0).
#include <cmath>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "audio/engine_sound.h"
#include "audio/game_sounds.h"
#include "audio/sample.h"
#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"

using namespace hr::audio;

namespace {

struct GameAudio {
    hr::core::Vfs vfs;
    bool ok = false;
    GameAudio()
    {
        auto dir = hr::test::gameDir();
        std::string err;
        ok = dir && hr::core::mountGameVfs(vfs, *dir, {}, err);
    }
};

// Rising zero crossings per second of the left channel.
double crossingRate(const std::vector<float>& stereo, int rate)
{
    int n = 0;
    for (std::size_t i = 2; i < stereo.size(); i += 2)
        if (stereo[i - 2] < 0 && stereo[i] >= 0) ++n;
    return n * rate / (stereo.size() / 2.0);
}

double rms(const std::vector<float>& stereo)
{
    double s = 0;
    for (float v : stereo) s += double(v) * v;
    return std::sqrt(s / stereo.size());
}

} // namespace

TEST(AudioGame, EveryOriginalSoundDecodes)
{
    GameAudio g;
    if (!g.ok) GTEST_SKIP() << "original game data not found";
    int count = 0;
    for (const char* dir : {"sounds", "ogg"}) {
        for (const auto& f : g.vfs.list(dir)) {
            if (!f.path.ends_with(".wav") && !f.path.ends_with(".ogg")) continue;
            auto bytes = g.vfs.read(f.path);
            ASSERT_TRUE(bytes) << f.path;
            std::string err;
            auto s = decodeSound(*bytes, err);
            ASSERT_TRUE(s) << f.path << ": " << err;
            EXPECT_GT(s->frames(), 100u) << f.path;
            EXPECT_TRUE(s->rate == 22050 || s->rate == 44100 || s->rate == 48000) << f.path << " " << s->rate;
            float peak = 0;
            for (float v : s->data) peak = std::max(peak, std::abs(v));
            // LOADING.WAV and Revs.WAV ship as silent placeholders.
            if (f.path != "sounds/loading.wav" && f.path != "sounds/revs.wav") {
                EXPECT_GT(peak, 0.001f) << f.path;
            }
            EXPECT_LE(peak, 1.0f) << f.path;
            ++count;
        }
    }
    EXPECT_GE(count, 61 + 15);
}

TEST(AudioGame, GameSoundTableAndCarSetsResolve)
{
    GameAudio g;
    if (!g.ok) GTEST_SKIP() << "original game data not found";
    SampleCache cache(g.vfs);
    Mixer mixer(22050);
    SoundSystem sys(mixer, cache);
    std::string errors;
    GameSounds sounds(sys, &errors);
    EXPECT_EQ(errors, "");
    for (float hp : {0.1f, 0.5f, 0.9f}) {
        EngineSound car(sys, hp, 2, &errors);
        EXPECT_EQ(errors, "") << hp;
    }
    sounds.setVoiceTipsEnabled(false);
    sounds.play(GameSound::TipGarage);
    EXPECT_FALSE(sounds.isPlaying(GameSound::TipGarage));
    sounds.play(GameSound::ButtonClick);
    EXPECT_TRUE(sounds.isPlaying(GameSound::ButtonClick));
}

TEST(AudioGame, SoundSetByHorsepower)
{
    EXPECT_EQ(soundSetFor(0.2f), SoundSet::Junker);
    EXPECT_EQ(soundSetFor(0.21f), SoundSet::Medium);
    EXPECT_EQ(soundSetFor(0.6f), SoundSet::Medium);
    EXPECT_EQ(soundSetFor(0.61f), SoundSet::Turbo);
}

// Renders the car after an engine update, with an optional loop muted.
struct CarRig {
    SampleCache cache;
    Mixer mixer{22050};
    SoundSystem sys{mixer, cache, 7};
    EngineSound car{sys, 0.5f, 0};
    explicit CarRig(const hr::core::Vfs& vfs) : cache(vfs) {}
    std::vector<float> run(float tach, int gear, std::optional<CarSound> mute = {}, std::size_t frames = 22050)
    {
        car.update(tach, gear, false);
        sys.update();
        if (mute) mixer.setGain(sys.voice(car.handle(*mute)), 0.0f);
        std::vector<float> out(frames * 2);
        mixer.render(out.data(), frames);
        return out;
    }
    // Zero-crossing rate over exactly two passes of the selected loop at pitch factor k (whatever the sample's
    // content, the count per pass is fixed, so the rate scales with k).
    double pitchProbe(CarSound loop, float tach, int gear, float k)
    {
        const auto s = cache.get(std::string(soundSetPrefix(car.soundSet())) +
                                 (loop == CarSound::Idle ? "IDLE.WAV" : loop == CarSound::Drive ? "DRIVE.WAV" : "TOPDRIVE.WAV"));
        const auto frames = static_cast<std::size_t>(2.0 * s->frames() * 22050 / (s->rate * k));
        return crossingRate(run(tach, gear, {}, frames), 22050);
    }
};

TEST(AudioGame, EngineSweepFollowsTach)
{
    GameAudio g;
    if (!g.ok) GTEST_SKIP() << "original game data not found";
    CarRig r(g.vfs);
    // In gear the drive loop plays at orig * (1 + tach * 0.01).
    const double lo = r.pitchProbe(CarSound::Drive, 20.0f, 1, 1.2f);
    const double hi = r.pitchProbe(CarSound::Drive, 80.0f, 1, 1.8f);
    // 1.8x decimates into the 22.05 kHz mix, so a few crossings above Nyquist are lost: allow 5 %.
    EXPECT_NEAR(hi / lo, 1.8 / 1.2, 0.075) << lo << " " << hi;
    // 5th gear >= 50 %: top-drive loop at orig * (1 + tach * 0.005).
    const double t60 = r.pitchProbe(CarSound::TopDrive, 60.0f, 4, 1.3f);
    const double t100 = r.pitchProbe(CarSound::TopDrive, 100.0f, 4, 1.5f);
    EXPECT_NEAR(t100 / t60, 1.5 / 1.3, 0.05) << t60 << " " << t100;
    // Neutral: idle loop at orig * (1 + rpm * 0.01).
    const double i10 = r.pitchProbe(CarSound::Idle, 10.5f, -1, 1.105f);
    const double i50 = r.pitchProbe(CarSound::Idle, 50.0f, -1, 1.5f);
    EXPECT_NEAR(i50 / i10, 1.5 / 1.105, 0.05) << i10 << " " << i50;
}

TEST(AudioGame, EngineSelectsOneLoop)
{
    GameAudio g;
    if (!g.ok) GTEST_SKIP() << "original game data not found";
    CarRig r(g.vfs);
    ASSERT_TRUE(r.sys.isPlaying(r.car.handle(CarSound::Idle)) && r.sys.isPlaying(r.car.handle(CarSound::Drive)) &&
                r.sys.isPlaying(r.car.handle(CarSound::TopDrive)));
    // All three loops keep running; the unselected ones get max volume 0 (-10000 mB = silent).
    const struct {
        float tach;
        int gear;
        CarSound loop;
    } cases[] = {{30, -1, CarSound::Idle}, {30, 2, CarSound::Drive}, {70, 4, CarSound::TopDrive},
                 {40, 4, CarSound::Drive}};
    for (const auto& c : cases) {
        EXPECT_GT(rms(r.run(c.tach, c.gear)), 1e-3) << c.gear;
        EXPECT_LT(rms(r.run(c.tach, c.gear, c.loop)), 1e-7) << c.gear;
    }
}

TEST(AudioGame, NeutralRevOncePerPress)
{
    GameAudio g;
    if (!g.ok) GTEST_SKIP() << "original game data not found";
    SampleCache cache(g.vfs);
    Mixer mixer(22050);
    SoundSystem sys(mixer, cache);
    EngineSound car(sys, 0.5f, 0);
    const auto rev = car.handle(CarSound::Rev);
    car.update(50, -1, true);
    ASSERT_TRUE(sys.isPlaying(rev));
    const VoiceId first = sys.voice(rev);
    car.update(60, -1, true); // still held: no restart
    EXPECT_EQ(sys.voice(rev), first);
    std::vector<float> out(22050 * 2 * 4);
    mixer.render(out.data(), 22050 * 4); // let it finish
    car.update(60, -1, true);             // held: latched, no new rev
    EXPECT_FALSE(sys.isPlaying(rev));
    car.update(20, -1, false);
    car.update(50, -1, true);
    EXPECT_TRUE(sys.isPlaying(rev));
    const VoiceId second = sys.voice(rev);
    car.update(50, 0, false);
    car.update(50, 0, true); // press in gear: no rev restart
    EXPECT_EQ(sys.voice(rev), second);
}
