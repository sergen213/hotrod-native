// Self-test ops of hr_audio:
//   {"op": "audio_play", "path": "Title.ogg", "ms": 500, "driver": "dummy"}
// Plays a sound through a real SDL audio device (default driver "dummy": silent, still consumes audio in real time)
// and checks that the device pulled mixed audio and the sound started.
#include "audio/selftest_ops.h"

#include <format>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "audio/device.h"
#include "audio/mixer.h"
#include "audio/sample.h"
#include "core/vfs.h"
#include "devtools/selftest.h"

namespace hr::audio {

void registerSelfTestOps()
{
    devtools::registerOp("audio_play", [](devtools::Context& ctx, const nlohmann::json& a) {
        if (!ctx.vfs) return devtools::StepResult::fail("no game data mounted");
        const std::string path = a.value("path", std::string{});
        const int ms = a.value("ms", 500);
        SampleCache cache(*ctx.vfs);
        std::string err;
        auto sample = cache.get(path, &err);
        if (!sample) return devtools::StepResult::fail(err);
        Mixer mixer(kOriginalMixRate);
        AudioDevice dev;
        if (!dev.open(mixer, {}, err, a.value("driver", std::string("dummy"))))
            return devtools::StepResult::fail(err);
        const VoiceId v = mixer.play(sample, {});
        if (!v) return devtools::StepResult::fail("mixer refused the voice");
        SDL_Delay(static_cast<Uint32>(ms));
        const auto frames = mixer.renderedFrames();
        const double pos = mixer.position(v);
        dev.close();
        if (frames == 0) return devtools::StepResult::fail("device pulled no audio");
        if (pos == 0.0) return devtools::StepResult::fail("voice did not advance");
        return devtools::StepResult::pass(std::format("{} ({} Hz, {} ch, {:.2f} s): {} frames mixed", path,
                                                      sample->rate, sample->channels, sample->seconds(), frames));
    });
}

} // namespace hr::audio
