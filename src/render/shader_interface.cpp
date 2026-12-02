#include "render/shader_interface.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace hr::render {

bool blendWritesDepth(BlendMode b)
{
    return b == BlendMode::Opaque || b == BlendMode::AlphaTest;
}

bool castsShadow(const Material& m)
{
    return blendWritesDepth(m.blend) && m.depthWrite;
}

bool sceneNeedsShadowMap(const SceneParams& p, std::span<const DrawItem> items)
{
    if (!p.shadows || p.shadowRadius <= 0.0f || glm::dot(p.sun.color, p.sun.color) <= 0.0f)
        return false;
    return std::ranges::any_of(items, [](const DrawItem& d) { return castsShadow(d.material); });
}

glm::mat4 sunLightViewProj(const SceneParams& p)
{
    const float r = p.shadowRadius;
    const glm::vec3 d = glm::normalize(p.sun.direction);
    const glm::vec3 up = std::abs(d.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const glm::mat4 view = glm::lookAt(p.shadowCenter - d * (2.0f * r), p.shadowCenter, up);
    return glm::ortho(-r, r, -r, r, 0.0f, 4.0f * r) * view;
}

FrameUBO makeFrameUBO(const SceneParams& p, bool shadowMapValid)
{
    FrameUBO f{};
    f.view = p.view;
    f.proj = p.projection;
    f.lightViewProj = shadowMapValid ? sunLightViewProj(p) : glm::mat4(1.0f);
    f.cameraPos = glm::vec4(p.cameraPosition, 1.0f);
    f.ambient = glm::vec4(p.ambient, 0.0f);
    f.sunDir = glm::vec4(glm::normalize(p.sun.direction), 0.0f);
    f.sunColor = glm::vec4(p.sun.color, shadowMapValid ? 1.0f : 0.0f);
    f.fogColor = glm::vec4(p.fogColor, 1.0f);
    f.fogParams = glm::vec4(p.fogStart, p.fogEnd, p.fogEnd > p.fogStart ? 1.0f : 0.0f, 0.0f);
    f.shadowParams = glm::vec4(1.0f / kShadowMapSize, 0.0015f, 0.004f, 0.0f);
    const int n = std::min<int>(int(p.points.size()), kMaxPointLights);
    f.counts = glm::ivec4(n, 0, 0, 0);
    for (int i = 0; i < n; ++i) {
        f.pointPos[i] = glm::vec4(p.points[i].position, p.points[i].range);
        f.pointColor[i] = glm::vec4(p.points[i].color, 0.0f);
    }
    return f;
}

DrawUBO makeDrawUBO(const DrawItem& item)
{
    const Material& m = item.material;
    DrawUBO d{};
    d.model = item.model;
    d.normalMat = glm::mat4(glm::transpose(glm::inverse(glm::mat3(item.model))));
    d.color = m.color;
    d.specular = glm::vec4(m.specularColor, m.specularPower);
    d.params = glm::vec4(m.envAmount, m.alphaRef, float(m.envMapping == EnvMapping::ReflectionLerp), 0.0f);
    d.flags0 = glm::ivec4(m.blend == BlendMode::AlphaTest, m.lit, m.fog, int(m.blend));
    d.flags1 = glm::ivec4(m.secondTexture != 0, m.decalBlend, m.envTexture != 0, m.lit);
    d.params2 = glm::vec4(m.mipBias, m.minMipLevel, float(int(m.mipFilter)), float(m.vertexColorLit));
    return d;
}

std::vector<std::uint32_t> drawOrder(std::span<const DrawItem> items)
{
    std::vector<std::uint32_t> order;
    order.reserve(items.size());
    auto add = [&](auto pred) {
        for (std::uint32_t i = 0; i < items.size(); ++i)
            if (pred(items[i].material.blend))
                order.push_back(i);
    };
    add([](BlendMode b) { return blendWritesDepth(b); });
    add([](BlendMode b) { return b == BlendMode::Modulate; });
    const auto firstBlended = order.size();
    add([](BlendMode b) { return b == BlendMode::AlphaBlend || b == BlendMode::Additive; });
    std::stable_sort(order.begin() + std::ptrdiff_t(firstBlended), order.end(),
                     [&](std::uint32_t a, std::uint32_t b) { return items[a].sortDepth > items[b].sortDepth; });
    return order;
}

} // namespace hr::render
