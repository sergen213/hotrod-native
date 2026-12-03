#include "core/image.h"

#include <climits>
#include <cstring>
#include <fstream>

#include <stb_image.h>
#include <stb_image_write.h>

namespace hr::core {

namespace {

bool hasTgaExt(std::string_view name)
{
    if (name.size() < 4) return false;
    std::string_view e = name.substr(name.size() - 4);
    return (e[0] == '.') && (e[1] | 0x20) == 't' && (e[2] | 0x20) == 'g' && (e[3] | 0x20) == 'a';
}

} // namespace

std::optional<Image> decodeTga(std::span<const std::uint8_t> d, std::string& error)
{
    if (d.size() < 18) {
        error = "TGA: truncated header";
        return std::nullopt;
    }
    const unsigned idLen = d[0], cmType = d[1], type = d[2];
    const unsigned cmFirst = d[3] | (d[4] << 8), cmLen = d[5] | (d[6] << 8), cmBits = d[7];
    const unsigned w = d[12] | (d[13] << 8), h = d[14] | (d[15] << 8), bpp = d[16], desc = d[17];
    const bool rle = type >= 9;
    const unsigned base = rle ? type - 8 : type; // 1 colour-mapped, 2 truecolour, 3 greyscale
    if ((base != 1 && base != 2 && base != 3) || type > 11 || w == 0 || h == 0 || cmType > 1) {
        error = "TGA: unsupported image type " + std::to_string(type);
        return std::nullopt;
    }
    if ((base == 1 && (bpp != 8 || cmType != 1)) || (base == 2 && bpp != 15 && bpp != 16 && bpp != 24 && bpp != 32) ||
        (base == 3 && bpp != 8 && bpp != 16)) {
        error = "TGA: unsupported pixel depth " + std::to_string(bpp) + " for type " + std::to_string(type);
        return std::nullopt;
    }
    const unsigned alphaBits = desc & 0x0F;
    std::size_t pos = 18 + idLen;
    // Colour map (palette) converted to RGBA up front.
    std::vector<std::uint8_t> palette;
    if (cmType == 1) {
        const unsigned eb = (cmBits + 7) / 8;
        if (pos + static_cast<std::size_t>(cmLen) * eb > d.size() || (eb != 2 && eb != 3 && eb != 4)) {
            error = "TGA: bad colour map";
            return std::nullopt;
        }
        palette.resize(static_cast<std::size_t>(cmFirst + cmLen) * 4, 0);
        for (unsigned i = 0; i < cmLen; ++i) {
            const std::uint8_t* s = &d[pos + i * eb];
            std::uint8_t* o = &palette[(cmFirst + i) * 4];
            if (eb == 2) {
                const unsigned v = s[0] | (s[1] << 8);
                o[0] = static_cast<std::uint8_t>(((v >> 10) & 31) * 255 / 31);
                o[1] = static_cast<std::uint8_t>(((v >> 5) & 31) * 255 / 31);
                o[2] = static_cast<std::uint8_t>((v & 31) * 255 / 31);
                o[3] = 255;
            } else {
                o[0] = s[2];
                o[1] = s[1];
                o[2] = s[0];
                o[3] = eb == 4 ? s[3] : 255;
            }
        }
        pos += static_cast<std::size_t>(cmLen) * eb;
    }
    const unsigned bytesPP = (bpp + 7) / 8;
    auto toRgba = [&](const std::uint8_t* s, std::uint8_t* o) {
        if (base == 1) {
            const std::size_t idx = s[0];
            if (idx * 4 + 3 < palette.size()) std::memcpy(o, &palette[idx * 4], 4);
            else std::memset(o, 0, 4);
        } else if (base == 3) {
            o[0] = o[1] = o[2] = s[0];
            o[3] = bpp == 16 ? s[1] : 255;
        } else if (bytesPP == 2) {
            const unsigned v = s[0] | (s[1] << 8);
            o[0] = static_cast<std::uint8_t>(((v >> 10) & 31) * 255 / 31);
            o[1] = static_cast<std::uint8_t>(((v >> 5) & 31) * 255 / 31);
            o[2] = static_cast<std::uint8_t>((v & 31) * 255 / 31);
            o[3] = (alphaBits >= 1 && bpp == 16) ? ((v & 0x8000) ? 255 : 0) : 255;
        } else {
            o[0] = s[2];
            o[1] = s[1];
            o[2] = s[0];
            o[3] = bytesPP == 4 ? s[3] : 255;
        }
    };

    const std::size_t count = static_cast<std::size_t>(w) * h;
    // Validate against the input size before allocating: an RLE packet (>= 2 bytes) yields at most 128 pixels,
    // so a 64K x 64K header on a tiny file cannot request gigabytes.
    if (pos > d.size() || (!rle && count * bytesPP > d.size() - pos) || (rle && count > (d.size() - pos) / 2 * 128)) {
        error = rle ? "TGA: truncated RLE data" : "TGA: truncated pixel data";
        return std::nullopt;
    }
    std::vector<std::uint8_t> px(count * 4); // in file order
    if (!rle) {
        for (std::size_t i = 0; i < count; ++i) toRgba(&d[pos + i * bytesPP], &px[i * 4]);
    } else {
        std::size_t i = 0;
        while (i < count) {
            if (pos >= d.size()) {
                error = "TGA: truncated RLE data";
                return std::nullopt;
            }
            const unsigned hdr = d[pos++];
            const std::size_t n = std::min<std::size_t>((hdr & 0x7F) + 1u, count - i);
            if (hdr & 0x80) {
                if (pos + bytesPP > d.size()) {
                    error = "TGA: truncated RLE packet";
                    return std::nullopt;
                }
                std::uint8_t c[4];
                toRgba(&d[pos], c);
                pos += bytesPP;
                for (std::size_t k = 0; k < n; ++k) std::memcpy(&px[(i + k) * 4], c, 4);
            } else {
                if (pos + n * bytesPP > d.size()) {
                    error = "TGA: truncated RLE packet";
                    return std::nullopt;
                }
                for (std::size_t k = 0; k < n; ++k) toRgba(&d[pos + k * bytesPP], &px[(i + k) * 4]);
                pos += n * bytesPP;
            }
            i += n;
        }
    }
    // Descriptor bit 5: top-left origin; bit 4: right-to-left. Default (0) is bottom-left.
    const bool topDown = desc & 0x20, rightToLeft = desc & 0x10;
    Image img;
    img.width = w;
    img.height = h;
    img.rgba.resize(px.size());
    for (unsigned y = 0; y < h; ++y) {
        const unsigned sy = topDown ? y : h - 1 - y;
        for (unsigned x = 0; x < w; ++x) {
            const unsigned sx = rightToLeft ? w - 1 - x : x;
            std::memcpy(&img.rgba[(static_cast<std::size_t>(y) * w + x) * 4],
                        &px[(static_cast<std::size_t>(sy) * w + sx) * 4], 4);
        }
    }
    return img;
}

std::optional<Image> decodeImage(std::span<const std::uint8_t> data, std::string_view nameHint, std::string& error)
{
    if (hasTgaExt(nameHint)) return decodeTga(data, error);
    int w = 0, h = 0, n = 0;
    // stb takes an int length and allocates w*h*4 from the header alone; refuse what no game image needs
    // (largest shipped image: 1024x1024) instead of letting a corrupt header request gigabytes.
    constexpr long long kMaxPixels = 8192LL * 8192;
    const bool sane = data.size() <= INT_MAX &&
                      (!stbi_info_from_memory(data.data(), static_cast<int>(data.size()), &w, &h, &n) ||
                       static_cast<long long>(w) * h <= kMaxPixels);
    stbi_uc* p = sane ? stbi_load_from_memory(data.data(), static_cast<int>(data.size()), &w, &h, &n, 4) : nullptr;
    if (!p) {
        std::string tgaErr;
        if (auto t = decodeTga(data, tgaErr)) return t;
        error = std::string("image decode failed: ") + (sane ? stbi_failure_reason() : "image too large");
        return std::nullopt;
    }
    Image img;
    img.width = static_cast<std::uint32_t>(w);
    img.height = static_cast<std::uint32_t>(h);
    img.rgba.assign(p, p + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(p);
    return img;
}

std::optional<Image> loadImageFile(const std::filesystem::path& p, std::string& error)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) {
        error = "cannot open " + p.string();
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return decodeImage(bytes, p.string(), error);
}

bool writePng(const std::filesystem::path& p, const Image& img, std::string& error)
{
    if (img.rgba.size() != static_cast<std::size_t>(img.width) * img.height * 4 || img.width == 0) {
        error = "writePng: invalid image";
        return false;
    }
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    if (!stbi_write_png(p.string().c_str(), static_cast<int>(img.width), static_cast<int>(img.height), 4, img.rgba.data(),
                        static_cast<int>(img.width * 4))) {
        error = "cannot write " + p.string();
        return false;
    }
    return true;
}

bool writeJpg(const std::filesystem::path& p, const Image& img, int quality, std::string& error)
{
    if (img.rgba.size() != static_cast<std::size_t>(img.width) * img.height * 4 || img.width == 0) {
        error = "writeJpg: invalid image";
        return false;
    }
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    if (!stbi_write_jpg(p.string().c_str(), static_cast<int>(img.width), static_cast<int>(img.height), 4, img.rgba.data(), quality)) {
        error = "cannot write " + p.string();
        return false;
    }
    return true;
}

} // namespace hr::core
