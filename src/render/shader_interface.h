// CPU side of the shared shader interface (src/render/shaders, docs/RENDERING.md). Both backends fill
// their uniform buffers and order their draws ONLY through these functions so the images match.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "render/renderer.h"

namespace hr::render {

inline constexpr int kShadowMapSize = 2048;
inline constexpr int kMaxPointLights = 8;
// kMaxSpotLights: render/renderer.h (SceneParams fills up to it).

// std140 layouts; every member is 16-byte aligned so the C++ layout is identical.
struct FrameUBO {
    glm::mat4 view;
    glm::mat4 proj;
    glm::mat4 lightViewProj;
    glm::vec4 cameraPos;
    glm::vec4 ambient;
    glm::vec4 sunDir;
    glm::vec4 sunColor;     // w = shadow map valid
    glm::vec4 fogColor;
    glm::vec4 fogParams;    // start, end, enabled
    glm::vec4 shadowParams; // 1/size, constant bias, slope bias (light-space depth), normal offset (world units)
    glm::ivec4 counts;      // x = point lights, y = spot lights
    glm::vec4 pointPos[kMaxPointLights];   // xyz, range
    glm::vec4 pointColor[kMaxPointLights];
    glm::vec4 tint;                        // rgb time-of-day tint of pre-lit colours, w = shadowStrength
    glm::vec4 spotPos[kMaxSpotLights];     // xyz, range
    glm::vec4 spotDir[kMaxSpotLights];     // xyz normalised, cos outer
    glm::vec4 spotColor[kMaxSpotLights];   // rgb, cos inner
};
static_assert(sizeof(FrameUBO) == 3 * 64 + 8 * 16 + 32 * kMaxPointLights + 16 + 48 * kMaxSpotLights);

struct DrawUBO {
    glm::mat4 model;
    glm::mat4 normalMat;
    glm::vec4 color;
    glm::vec4 specular; // rgb, power
    glm::vec4 params;   // envAmount, alphaRef, envMapping == ReflectionLerp
    glm::ivec4 flags0;  // alphaTest, lit, fog, blend
    glm::ivec4 flags1;  // hasSecond, decalBlend, hasEnv, receiveShadow
    glm::vec4 params2;  // mipBias, minMipLevel, mipFilter (0 Linear, 1 Point, 2 None), vertexColorLit
};
static_assert(sizeof(DrawUBO) == 2 * 64 + 6 * 16);

struct SpritePC {
    glm::vec4 target; // width, height, alphaTest, sharp (1 = sharp-bilinear magnification)
};

// True when this pass renders the sun shadow map (shadows on, sun not black, at least one caster).
bool sceneNeedsShadowMap(const SceneParams& p, std::span<const DrawItem> items);
bool castsShadow(const Material& m);
glm::mat4 sunLightViewProj(const SceneParams& p);

FrameUBO makeFrameUBO(const SceneParams& p, bool shadowMapValid);
DrawUBO makeDrawUBO(const DrawItem& item);

// Indices of `items` in draw order: opaque/alpha-test, then modulate (submission order), then
// alpha-blend/additive stable-sorted by sortDepth descending.
std::vector<std::uint32_t> drawOrder(std::span<const DrawItem> items);

bool blendWritesDepth(BlendMode b); // false for AlphaBlend/Additive/Modulate

} // namespace hr::render
