// REF/HIT rectangle maps (formats/menumap.cpp) plus the colour-map scanner on a decoded TGA.
#include "core/image.h"
#include "formats/menumap.h"
#include "fuzz_common.h"

using namespace hr::formats;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    std::string err;
    const auto in = hr::fuzz::bytes(data, size);
    if (auto rects = menumap::parse(in, err)) {
        const auto out = menumap::serialize(*rects);
        if (out.size() != size || !std::equal(out.begin(), out.end(), data)) __builtin_trap();
        for (const auto& r : *rects) (void)menumap::hitTest(*rects, int(r.x0), int(r.y1));
    }
    if (auto img = hr::core::decodeTga(in, err); img && std::size_t(img->width) * img->height <= 1u << 20)
        (void)menumap::scanColourMap(*img);
    (void)menumap::companionPath(std::string_view(reinterpret_cast<const char*>(data), size), menumap::Kind::Hit);
    return 0;
}
