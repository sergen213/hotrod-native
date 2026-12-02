// Image decoders: our TGA reader and stb (JPEG/PNG/BMP) via decodeImage (core/image.cpp).
#include "core/image.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    std::string err;
    const auto in = hr::fuzz::bytes(data, size);
    if (auto img = hr::core::decodeTga(in, err))
        if (img->rgba.size() != std::size_t(img->width) * img->height * 4) __builtin_trap();
    if (auto img = hr::core::decodeImage(in, "fuzz.jpg", err))
        if (img->rgba.size() != std::size_t(img->width) * img->height * 4) __builtin_trap();
    (void)hr::core::decodeImage(in, "fuzz.tga", err);
    return 0;
}
