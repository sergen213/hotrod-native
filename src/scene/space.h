// The ONE place where Cine (Direct3D, left-handed: +X right, +Y up, +Z forward) data becomes render space
// (right-handed, GL-style, see render/renderer.h). Render space = Cine space mirrored on Z:
//   p_render = S * p_cine, M_render = S * M_cine * S, S = diag(1, 1, -1).
// Mirroring keeps the projected image identical (a Cine camera looking down +Z becomes a render camera looking
// down -Z) but turns D3D's clockwise front faces into the clockwise faces of a GL camera, so model upload
// (model.cpp) also reverses every triangle's winding. Units are unchanged (1 unit = 2.54 m, docs/re/levels.md).
#pragma once

#include <glm/glm.hpp>

namespace hr::scene {

inline glm::vec3 toRender(const glm::vec3& p) { return {p.x, p.y, -p.z}; }

inline glm::mat4 toRender(const glm::mat4& m)
{
    glm::mat4 r = m;
    // S*M*S negates row 2 and column 2 (the [2][2] element twice => unchanged).
    for (int c = 0; c < 4; ++c) r[c][2] = -r[c][2];
    r[2] = -r[2];
    return r;
}

// Inverse of toRender (it is an involution).
inline glm::mat4 toCine(const glm::mat4& m) { return toRender(m); }
inline glm::vec3 toCine(const glm::vec3& p) { return toRender(p); }

} // namespace hr::scene
