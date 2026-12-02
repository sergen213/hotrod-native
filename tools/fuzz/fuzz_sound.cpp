// Sound decoders (audio/sample.cpp): stb_vorbis OGG and SDL WAV via decodeSound, the path SampleCache uses.
#include "audio/sample.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    std::string err;
    const auto in = hr::fuzz::bytes(data, size);
    if (auto s = hr::audio::decodeSound(in, err))
        if (s->channels < 1 || s->channels > 2 || s->data.size() % std::size_t(s->channels)) __builtin_trap();
    (void)hr::audio::decodeOgg(in, err); // without the "OggS" dispatch check
    return 0;
}
