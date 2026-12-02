// Backend-neutral 2D helpers shared by both backends so sprite placement is bit-identical.
#pragma once

#include <cstdint>
#include <vector>

#include "render/renderer.h"

namespace hr::render {

// Largest rect with the canvas aspect ratio that fits a winW x winH window, centred
// (pillarbox for wide windows, letterbox for tall ones). Sizes are rounded to the nearest pixel.
Rect fitCanvas(glm::vec2 canvasSize, int winW, int winH);

// Maps a canvas point (top-left origin) to window pixels (top-left origin) for setCanvas(canvas, rect).
glm::vec2 canvasToWindow(glm::vec2 p, glm::vec2 canvasSize, const Rect& windowRect);

// RGBA8, R in the low byte; components clamped to [0,1] and rounded.
std::uint32_t packColor(const glm::vec4& c);

struct SpriteVertex {
    float x, y;          // window pixels, top-left origin
    float u, v;          // v = 0 is the top row of the texture
    std::uint32_t color; // packColor(sprite.color)
};

// Appends two triangles (6 vertices: TL, BL, TR, TR, BL, BR) for one sprite.
void appendSpriteQuad(std::vector<SpriteVertex>& out, const Sprite& s, glm::vec2 canvasSize,
                      const Rect& windowRect);

// Full mip chain below level 0 (2x2 box filter, rounded, edge texels clamped for odd sizes).
// Both backends upload these instead of using GPU mip generation so mip contents match exactly.
std::vector<std::vector<std::uint8_t>> buildMipChain(std::uint32_t width, std::uint32_t height,
                                                     std::span<const std::uint8_t> rgba);

} // namespace hr::render
