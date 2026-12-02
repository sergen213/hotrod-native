#include "formats/menumap.h"

namespace hr::formats::menumap {

namespace {

std::uint32_t rd32(const std::uint8_t* p)
{
    return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 | std::uint32_t(p[3]) << 24;
}

void wr32(std::vector<std::uint8_t>& out, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i) out.push_back(std::uint8_t(v >> (8 * i)));
}

} // namespace

std::optional<std::vector<Rect>> parse(std::span<const std::uint8_t> data, std::string& error)
{
    if (data.size() % kRecordSize != 0) {
        error = "menumap: size " + std::to_string(data.size()) + " is not a multiple of 20";
        return std::nullopt;
    }
    std::vector<Rect> out;
    out.reserve(data.size() / kRecordSize);
    for (std::size_t off = 0; off < data.size(); off += kRecordSize) {
        const std::uint8_t* p = data.data() + off;
        Rect r{rd32(p), rd32(p + 4), rd32(p + 8), rd32(p + 12), rd32(p + 16)};
        if (r.x1 < r.x0 || r.y1 < r.y0) {
            error = "menumap: inverted rect at record " + std::to_string(off / kRecordSize);
            return std::nullopt;
        }
        out.push_back(r);
    }
    return out;
}

std::vector<std::uint8_t> serialize(std::span<const Rect> rects)
{
    std::vector<std::uint8_t> out;
    out.reserve(rects.size() * kRecordSize);
    for (const Rect& r : rects)
        for (std::uint32_t v : {r.x0, r.y0, r.x1, r.y1, r.value}) wr32(out, v);
    return out;
}

std::vector<Rect> scanColourMap(const core::Image& img)
{
    const int w = int(img.width), h = int(img.height);
    auto px = [&](int x, int y) -> const std::uint8_t* { return &img.rgba[(std::size_t(y) * w + x) * 4]; };
    // The original pixel getter returns 0 outside the surface.
    auto set = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h) return false;
        const std::uint8_t* p = px(x, y);
        return (p[0] | p[1] | p[2]) != 0;
    };
    std::vector<Rect> out;
    for (int y = 0; y < h - 2; ++y) {
        for (int x = 1; x < w - 2; ++x) {
            if (!set(x, y) || set(x, y - 1) || set(x - 1, y) || !set(x + 1, y) || !set(x, y + 1)) continue;
            int bottom = y + 1;
            while (set(x, bottom)) ++bottom;
            --bottom;
            int right = x;
            while (set(right, bottom)) ++right;
            --right;
            const std::uint8_t* p = px(x, y);
            const std::uint32_t value = (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8);
            out.push_back({std::uint32_t(x), std::uint32_t(y), std::uint32_t(right), std::uint32_t(bottom), value});
        }
    }
    return out;
}

std::uint32_t hitTest(std::span<const Rect> hits, int x, int y)
{
    for (const Rect& r : hits)
        if (r.contains(x, y)) return r.value;
    return 0;
}

std::string companionPath(std::string_view tgaPath, Kind kind)
{
    std::string s(tgaPath.size() >= 4 ? tgaPath.substr(0, tgaPath.size() - 4) : tgaPath);
    return s + (kind == Kind::Ref ? ".REF" : ".HIT");
}

} // namespace hr::formats::menumap
