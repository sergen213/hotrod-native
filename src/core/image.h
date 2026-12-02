// Image decode to RGBA8 (top row first). TGA is decoded by our own reader (types 1/2/3/9/10/11,
// 8/15/16/24/32 bpp, RLE, both origins); JPEG/PNG/BMP via stb_image.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hr::core {

struct Image {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba; // width*height*4, top row first
};

std::optional<Image> decodeTga(std::span<const std::uint8_t> data, std::string& error);
// Dispatches on content (TGA has no magic: chosen by ".tga" in nameHint or when stb rejects the data).
std::optional<Image> decodeImage(std::span<const std::uint8_t> data, std::string_view nameHint, std::string& error);
std::optional<Image> loadImageFile(const std::filesystem::path& p, std::string& error);
bool writePng(const std::filesystem::path& p, const Image& img, std::string& error);
bool writeJpg(const std::filesystem::path& p, const Image& img, int quality, std::string& error);

} // namespace hr::core
