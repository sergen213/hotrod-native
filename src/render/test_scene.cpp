#include "render/test_scene.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numbers>

#include <glm/gtc/matrix_transform.hpp>

#include "render/canvas.h"

namespace hr::render {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;

using PixelFn = std::function<glm::vec4(float u, float v, int x, int y)>;

std::vector<std::uint8_t> makeImage(int w, int h, const PixelFn& fn)
{
    std::vector<std::uint8_t> px(std::size_t(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const std::uint32_t c = packColor(fn((x + 0.5f) / w, (y + 0.5f) / h, x, y));
            std::uint8_t* p = &px[(std::size_t(y) * w + x) * 4];
            p[0] = std::uint8_t(c), p[1] = std::uint8_t(c >> 8), p[2] = std::uint8_t(c >> 16), p[3] = std::uint8_t(c >> 24);
        }
    return px;
}

struct MeshBuilder {
    std::vector<Vertex> v;
    std::vector<std::uint32_t> i;

    void quad(glm::vec3 o, glm::vec3 du, glm::vec3 dv, glm::vec3 n, glm::vec2 uvScale = {1, 1},
              std::uint32_t color = 0xFFFFFFFFu)
    {
        // o = top-left corner; du right, dv down; CCW when viewed from +n.
        const auto base = std::uint32_t(v.size());
        const glm::vec3 p[4] = {o, o + dv, o + du + dv, o + du};
        const glm::vec2 t[4] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
        for (int k = 0; k < 4; ++k)
            v.push_back({p[k], n, t[k] * uvScale, t[k], color});
        i.insert(i.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }

    // Axis-aligned box centred at c with half-extents e; one 0..1 uv square per face.
    void box(glm::vec3 c, glm::vec3 e, std::uint32_t topColor = 0xFFFFFFFFu, std::uint32_t sideColor = 0xFFFFFFFFu)
    {
        const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
        auto face = [&](glm::vec3 n, glm::vec3 right, glm::vec3 up, std::uint32_t col) {
            const glm::vec3 ext = glm::abs(n) * e;
            const float er = glm::dot(glm::abs(right), e), eu = glm::dot(glm::abs(up), e);
            const glm::vec3 center = c + n * (ext.x + ext.y + ext.z);
            quad(center - right * er + up * eu, right * (2 * er), -up * (2 * eu), n, {1, 1}, col);
        };
        face(Z, X, Y, sideColor);
        face(-Z, -X, Y, sideColor);
        face(X, -Z, Y, sideColor);
        face(-X, Z, Y, sideColor);
        face(Y, X, -Z, topColor);
        face(-Y, X, Z, sideColor);
    }

    // Cylinder along +z centred at c (radius r, half-width hw), capped.
    void cylinderZ(glm::vec3 c, float r, float hw, int seg)
    {
        for (int s = 0; s < seg; ++s) {
            const float a0 = 2 * kPi * s / seg, a1 = 2 * kPi * (s + 1) / seg;
            const glm::vec3 n0{std::cos(a0), std::sin(a0), 0}, n1{std::cos(a1), std::sin(a1), 0};
            const auto b = std::uint32_t(v.size());
            v.push_back({c + n0 * r + glm::vec3(0, 0, hw), n0, {float(s) / seg, 0}, {}, 0xFFFFFFFFu});
            v.push_back({c + n0 * r - glm::vec3(0, 0, hw), n0, {float(s) / seg, 1}, {}, 0xFFFFFFFFu});
            v.push_back({c + n1 * r - glm::vec3(0, 0, hw), n1, {float(s + 1) / seg, 1}, {}, 0xFFFFFFFFu});
            v.push_back({c + n1 * r + glm::vec3(0, 0, hw), n1, {float(s + 1) / seg, 0}, {}, 0xFFFFFFFFu});
            i.insert(i.end(), {b, b + 2, b + 1, b, b + 3, b + 2});
            for (float side : {1.0f, -1.0f}) {
                const auto cb = std::uint32_t(v.size());
                const glm::vec3 n{0, 0, side}, off{0, 0, side * hw};
                v.push_back({c + off, n, {0.5f, 0.5f}, {}, 0xFFFFFFFFu});
                v.push_back({c + off + n0 * r, n, {0.5f + n0.x * 0.5f, 0.5f - n0.y * 0.5f}, {}, 0xFFFFFFFFu});
                v.push_back({c + off + n1 * r, n, {0.5f + n1.x * 0.5f, 0.5f - n1.y * 0.5f}, {}, 0xFFFFFFFFu});
                if (side > 0)
                    i.insert(i.end(), {cb, cb + 1, cb + 2});
                else
                    i.insert(i.end(), {cb, cb + 2, cb + 1});
            }
        }
    }

    void sphere(glm::vec3 c, float r, int rings, int segs)
    {
        const auto b = std::uint32_t(v.size());
        for (int y = 0; y <= rings; ++y)
            for (int x = 0; x <= segs; ++x) {
                const float th = kPi * y / rings, ph = 2 * kPi * x / segs;
                const glm::vec3 n{std::sin(th) * std::cos(ph), std::cos(th), -std::sin(th) * std::sin(ph)};
                v.push_back({c + n * r, n, {float(x) / segs, float(y) / rings}, {}, 0xFFFFFFFFu});
            }
        for (int y = 0; y < rings; ++y)
            for (int x = 0; x < segs; ++x) {
                const std::uint32_t a = b + y * (segs + 1) + x, d = a + segs + 1;
                i.insert(i.end(), {a, d, a + 1, a + 1, d, d + 1});
            }
    }
};

glm::vec4 rgba(std::uint32_t hex, float a = 1.0f)
{
    return {((hex >> 16) & 255) / 255.0f, ((hex >> 8) & 255) / 255.0f, (hex & 255) / 255.0f, a};
}

void buildFlag(std::vector<Vertex>& v, std::vector<std::uint32_t>& idx, float t)
{
    constexpr int NX = 12, NY = 6;
    v.clear();
    idx.clear();
    for (int y = 0; y <= NY; ++y)
        for (int x = 0; x <= NX; ++x) {
            const float u = float(x) / NX, w = float(y) / NY;
            const float wave = 0.18f * u * std::sin(u * 7.0f - t * 4.0f);
            const float dwdu = 0.18f * (std::sin(u * 7.0f - t * 4.0f) + u * 7.0f * std::cos(u * 7.0f - t * 4.0f));
            const glm::vec3 n = glm::normalize(glm::vec3(-dwdu / 1.6f, 0, 1));
            v.push_back({{u * 1.6f, -w * 1.0f, wave}, n, {u, w}, {}, 0xFFFFFFFFu});
        }
    for (int y = 0; y < NY; ++y)
        for (int x = 0; x < NX; ++x) {
            const std::uint32_t a = y * (NX + 1) + x, d = a + NX + 1;
            idx.insert(idx.end(), {a, d, d + 1, a, d + 1, a + 1});
        }
}

} // namespace

bool TestScene::create(IRenderer& r, std::string& error)
{
    destroy();
    r_ = &r;
    auto tex = [&](int w, int h, Wrap wrap, Filter f, const PixelFn& fn, const char* name) {
        const auto px = makeImage(w, h, fn);
        TextureDesc d;
        d.width = std::uint32_t(w);
        d.height = std::uint32_t(h);
        d.wrapU = d.wrapV = wrap;
        d.filter = f;
        d.generateMips = f == Filter::Trilinear;
        d.pixels = px;
        d.debugName = name;
        const TextureHandle t = r.createTexture(d);
        if (t)
            textures_.push_back(t);
        else if (error.empty())
            error = std::string("createTexture failed: ") + name;
        return t;
    };

    texGround_ = tex(256, 256, Wrap::Repeat, Filter::Trilinear, [](float u, float v, int, int) {
        const bool chk = (int(u * 4) + int(v * 4)) % 2;
        const float line = (std::fmod(u * 4, 1.0f) < 0.04f || std::fmod(v * 4, 1.0f) < 0.04f) ? 0.55f : 1.0f;
        const float g = (chk ? 0.62f : 0.48f) * line;
        return glm::vec4(g, g * 0.97f, g * 0.9f, 1);
    }, "ground");
    texLightmap_ = tex(64, 64, Wrap::Clamp, Filter::Linear, [](float u, float v, int, int) {
        const float d = glm::length(glm::vec2(u, v) - 0.5f);
        const float warm = 0.75f + 0.25f * std::cos(d * 40.0f);
        return glm::vec4(1.0f, 0.75f + 0.25f * warm, 0.55f + 0.45f * warm, 1);
    }, "lightmap");
    texPaint_ = tex(128, 128, Wrap::Repeat, Filter::Trilinear, [](float, float v, int, int) {
        const bool stripe = std::abs(v - 0.5f) < 0.12f && std::abs(v - 0.5f) > 0.04f;
        return stripe ? glm::vec4(0.95f, 0.95f, 0.95f, 1) : rgba(0xB01818);
    }, "paint");
    texDecal_ = tex(128, 128, Wrap::Clamp, Filter::Trilinear, [](float u, float v, int, int) {
        const float d = glm::length(glm::vec2(u, v) - 0.5f);
        if (d > 0.48f)
            return glm::vec4(0, 0, 0, 0);
        if (d > 0.40f)
            return glm::vec4(0.05f, 0.05f, 0.05f, 1);
        const bool seven = (v > 0.25f && v < 0.36f && u > 0.3f && u < 0.7f) ||
                           (v >= 0.36f && v < 0.75f && std::abs(u - (0.7f - (v - 0.36f) * 0.6f)) < 0.06f);
        return seven ? glm::vec4(0.05f, 0.05f, 0.05f, 1) : glm::vec4(1.0f, 0.85f, 0.1f, 1);
    }, "decal");
    texFence_ = tex(64, 64, Wrap::Repeat, Filter::Trilinear, [](float u, float v, int, int) {
        const float a = std::fmod(u + v, 0.25f), b = std::fmod(u - v + 1.0f, 0.25f);
        const bool wire = a < 0.035f || b < 0.035f;
        return wire ? glm::vec4(0.75f, 0.78f, 0.8f, 1) : glm::vec4(0.3f, 0.3f, 0.3f, 0);
    }, "fence");
    texEnv_ = tex(128, 128, Wrap::Clamp, Filter::Linear, [](float u, float v, int, int) {
        const glm::vec2 p = glm::vec2(u, v) * 2.0f - 1.0f; // sphere-map disc
        const float y = -p.y;                              // up in view space
        glm::vec3 c = y > 0 ? glm::mix(glm::vec3(0.95f), glm::vec3(0.35f, 0.55f, 0.95f), std::sqrt(y))
                            : glm::mix(glm::vec3(0.8f, 0.75f, 0.65f), glm::vec3(0.3f, 0.25f, 0.2f), std::sqrt(-y));
        const float sun = glm::length(p - glm::vec2(-0.35f, -0.45f));
        c += glm::vec3(1.0f, 0.95f, 0.8f) * std::max(0.0f, 1.0f - sun * 6.0f);
        return glm::vec4(glm::min(c, glm::vec3(1)), 1);
    }, "env");
    texCrate_ = tex(128, 128, Wrap::Repeat, Filter::Trilinear, [](float u, float v, int, int) {
        const bool edge = u < 0.08f || u > 0.92f || v < 0.08f || v > 0.92f || std::abs(u - v) < 0.05f;
        const float grain = 0.85f + 0.15f * std::sin(v * 60.0f + std::sin(u * 9.0f) * 2.0f);
        return edge ? glm::vec4(0.35f, 0.22f, 0.1f, 1) : glm::vec4(0.75f * grain, 0.55f * grain, 0.3f * grain, 1);
    }, "crate");
    texGlow_ = tex(64, 64, Wrap::Clamp, Filter::Linear, [](float u, float v, int, int) {
        const float d = glm::length(glm::vec2(u, v) - 0.5f) * 2.0f;
        const float a = std::clamp(1.0f - d, 0.0f, 1.0f);
        return glm::vec4(1, 1, 1, a * a);
    }, "glow");
    texBlob_ = tex(64, 64, Wrap::Clamp, Filter::Linear, [](float u, float v, int, int) {
        const float d = std::clamp(glm::length(glm::vec2(u, v) - 0.5f) * 2.0f, 0.0f, 1.0f);
        const float g = 0.35f + 0.65f * d * d;
        return glm::vec4(g, g, g, 1);
    }, "blob");
    texFlag_ = tex(64, 32, Wrap::Clamp, Filter::Trilinear, [](float u, float v, int, int) {
        const bool chk = (int(u * 8) + int(v * 4)) % 2;
        return chk ? glm::vec4(0.05f, 0.05f, 0.05f, 1) : glm::vec4(0.95f, 0.95f, 0.95f, 1);
    }, "flag");
    texPanel_ = tex(64, 64, Wrap::Clamp, Filter::Nearest, [](float, float, int x, int y) {
        const bool border = x < 3 || y < 3 || x > 60 || y > 60;
        return border ? glm::vec4(0.9f, 0.75f, 0.2f, 1) : glm::vec4(0.1f, 0.15f, 0.35f, 0.75f);
    }, "panel");
    texBar_ = tex(128, 8, Wrap::Clamp, Filter::Linear, [](float u, float, int, int) {
        return glm::vec4(glm::mix(glm::vec3(0.1f, 0.9f, 0.1f), glm::vec3(1.0f, 0.1f, 0.05f), u), 1);
    }, "bar");

    auto mesh = [&](MeshBuilder& b, PrimitiveTopology topo, const char* name, bool dynamic = false) {
        MeshDesc d;
        d.vertices = b.v;
        d.indices = b.i;
        d.topology = topo;
        d.dynamic = dynamic;
        d.debugName = name;
        const MeshHandle m = r.createMesh(d);
        if (m)
            meshes_.push_back(m);
        else if (error.empty())
            error = std::string("createMesh failed: ") + name;
        return m;
    };

    {
        MeshBuilder b; // 160 x 160 ground, texture repeats every 4 units, lightmap over the central 40 x 40.
        const float H = 80.0f;
        b.quad({-H, 0, -H}, {2 * H, 0, 0}, {0, 0, 2 * H}, {0, 1, 0}, {40, 40});
        for (auto& v : b.v)
            v.uv1 = glm::vec2(v.position.x, v.position.z) / 40.0f + 0.5f;
        meshGround_ = mesh(b, PrimitiveTopology::Triangles, "ground");
    }
    {
        MeshBuilder b;
        b.box({0, 0.62f, 0}, {2.1f, 0.34f, 0.95f});
        meshBody_ = mesh(b, PrimitiveTopology::Triangles, "body");
    }
    {
        MeshBuilder b;
        b.box({-0.3f, 1.22f, 0}, {1.1f, 0.27f, 0.8f}, packColor(rgba(0x8090A0)), packColor(rgba(0xC0C8D0)));
        meshCabin_ = mesh(b, PrimitiveTopology::Triangles, "cabin");
    }
    {
        MeshBuilder b;
        for (float x : {-1.35f, 1.35f})
            for (float z : {-0.95f, 0.95f})
                b.cylinderZ({x, 0.4f, z}, 0.4f, 0.16f, 20);
        meshWheels_ = mesh(b, PrimitiveTopology::Triangles, "wheels");
    }
    {
        MeshBuilder b; // door decal, 1 cm off the +z side
        b.quad({-0.55f, 0.92f, 0.96f}, {1.1f, 0, 0}, {0, -0.6f, 0}, {0, 0, 1});
        meshDecal_ = mesh(b, PrimitiveTopology::Triangles, "decal");
    }
    {
        MeshBuilder b;
        b.box({0, 0, 0}, {0.75f, 0.75f, 0.75f}, packColor(rgba(0xFFE070)), packColor(rgba(0xFFFFFF)));
        b.v[0].color = b.v[1].color = packColor(rgba(0x60A0FF)); // vertex colour gradient on the +z face
        meshCube_ = mesh(b, PrimitiveTopology::Triangles, "cube");
    }
    {
        MeshBuilder b;
        b.sphere({0, 0, 0}, 1.0f, 24, 48);
        meshSphere_ = mesh(b, PrimitiveTopology::Triangles, "sphere");
    }
    {
        MeshBuilder b;
        b.quad({-7, 2.2f, -4.5f}, {14, 0, 0}, {0, -2.2f, 0}, {0, 0, 1}, {14, 2.2f});
        meshFence_ = mesh(b, PrimitiveTopology::Triangles, "fence");
    }
    {
        MeshBuilder b; // unit quad as a 4-vertex strip in the xy plane, facing +z
        b.v = {{{-0.5f, 0.5f, 0}, {0, 0, 1}, {0, 0}, {}, 0xFFFFFFFFu},
               {{-0.5f, -0.5f, 0}, {0, 0, 1}, {0, 1}, {}, 0xFFFFFFFFu},
               {{0.5f, 0.5f, 0}, {0, 0, 1}, {1, 0}, {}, 0xFFFFFFFFu},
               {{0.5f, -0.5f, 0}, {0, 0, 1}, {1, 1}, {}, 0xFFFFFFFFu}};
        meshQuadStrip_ = mesh(b, PrimitiveTopology::TriangleStrip, "quadstrip");
    }
    {
        MeshBuilder b;
        b.quad({-1.4f, 0.01f, -1.4f}, {2.8f, 0, 0}, {0, 0, 2.8f}, {0, 1, 0});
        meshBlob_ = mesh(b, PrimitiveTopology::Triangles, "blob");
    }
    {
        MeshBuilder b;
        const std::uint32_t cols[3] = {0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u};
        for (int a = 0; a < 3; ++a) {
            glm::vec3 d(0);
            d[a] = 1.2f;
            b.v.push_back({{0, 0, 0}, {0, 1, 0}, {}, {}, cols[a]});
            b.v.push_back({d, {0, 1, 0}, {}, {}, cols[a]});
        }
        meshAxes_ = mesh(b, PrimitiveTopology::Lines, "axes");
    }
    {
        MeshBuilder b;
        buildFlag(b.v, b.i, 0.0f);
        meshFlag_ = mesh(b, PrimitiveTopology::Triangles, "flag", true);
    }
    if (!error.empty()) {
        destroy();
        return false;
    }
    return true;
}

void TestScene::destroy()
{
    if (!r_)
        return;
    for (auto t : textures_)
        r_->destroyTexture(t);
    for (auto m : meshes_)
        r_->destroyMesh(m);
    textures_.clear();
    meshes_.clear();
    r_ = nullptr;
}

void TestScene::drawWorld(const glm::mat4& view, float t, bool full)
{
    IRenderer& r = *r_;
    auto sortDepth = [&](const glm::mat4& model) { return -(view * model * glm::vec4(0, 0, 0, 1)).z; };

    DrawItem ground;
    ground.mesh = meshGround_;
    ground.material.baseTexture = texGround_;
    ground.material.secondTexture = texLightmap_;
    ground.material.specularColor = glm::vec3(0.1f);
    r.draw(ground);

    // Car: env-mapped Blinn-Phong paint, darker glass cabin, unlit-ish dark wheels, decal-blended door.
    const glm::mat4 car = glm::rotate(glm::mat4(1), glm::radians(8.0f), glm::vec3(0, 1, 0));
    DrawItem body;
    body.mesh = meshBody_;
    body.model = car;
    body.material.baseTexture = texPaint_;
    body.material.envTexture = texEnv_;
    body.material.envAmount = 0.35f;
    body.material.specularColor = glm::vec3(0.8f);
    body.material.specularPower = 32.0f;
    r.draw(body);
    DrawItem cabin = body;
    cabin.mesh = meshCabin_;
    cabin.material.baseTexture = 0;
    cabin.material.color = glm::vec4(0.25f, 0.28f, 0.35f, 1);
    cabin.material.envAmount = 0.6f;
    cabin.material.specularPower = 64.0f;
    r.draw(cabin);
    DrawItem wheels;
    wheels.mesh = meshWheels_;
    wheels.model = car;
    wheels.material.color = glm::vec4(0.08f, 0.08f, 0.08f, 1);
    wheels.material.specularColor = glm::vec3(0.3f);
    r.draw(wheels);
    DrawItem decal = body;
    decal.mesh = meshDecal_;
    decal.material.secondTexture = texDecal_;
    decal.material.decalBlend = true;
    r.draw(decal);
    if (!full)
        return;

    DrawItem cube;
    cube.mesh = meshCube_;
    cube.model = glm::rotate(glm::translate(glm::mat4(1), {-3.4f, 0.75f, -1.6f}), glm::radians(35.0f), {0, 1, 0});
    cube.material.baseTexture = texCrate_;
    cube.material.specularColor = glm::vec3(0.15f);
    r.draw(cube);

    DrawItem sphere;
    sphere.mesh = meshSphere_;
    sphere.model = glm::translate(glm::mat4(1), {3.0f, 1.0f, 1.6f});
    sphere.material.color = glm::vec4(0.55f, 0.57f, 0.6f, 1);
    sphere.material.envTexture = texEnv_;
    sphere.material.envAmount = 0.7f;
    sphere.material.specularColor = glm::vec3(1.0f);
    sphere.material.specularPower = 64.0f;
    r.draw(sphere);

    DrawItem fence;
    fence.mesh = meshFence_;
    fence.material.baseTexture = texFence_;
    fence.material.blend = BlendMode::AlphaTest;
    fence.material.alphaRef = 0.5f;
    fence.material.cull = CullMode::None;
    r.draw(fence);

    DrawItem flag;
    flag.mesh = meshFlag_;
    flag.model = glm::translate(glm::mat4(1), {4.0f, 3.0f, -4.3f});
    flag.material.baseTexture = texFlag_;
    flag.material.cull = CullMode::None;
    r.draw(flag);

    DrawItem axes;
    axes.mesh = meshAxes_;
    axes.model = glm::translate(glm::mat4(1), {-1.0f, 0.02f, 2.6f});
    axes.material.lit = false;
    r.draw(axes);

    // Modulate blob shadow under the sphere.
    DrawItem blob;
    blob.mesh = meshBlob_;
    blob.model = glm::translate(glm::mat4(1), {3.0f, 0.0f, 1.6f});
    blob.material.baseTexture = texBlob_;
    blob.material.blend = BlendMode::Modulate;
    blob.material.lit = false;
    blob.material.depthWrite = false;
    blob.material.cull = CullMode::None;
    r.draw(blob);

    // Alpha-blended panes, deliberately submitted near-to-far: the backend must sort them.
    const glm::mat4 face = glm::rotate(glm::mat4(1), glm::radians(-40.0f), {0, 1, 0});
    const glm::vec3 panePos[2] = {{-3.0f, 1.2f, 3.4f}, {-3.6f, 1.45f, 2.6f}};
    const glm::vec4 paneCol[2] = {{1.0f, 0.15f, 0.15f, 0.5f}, {0.15f, 0.35f, 1.0f, 0.5f}};
    for (int k = 0; k < 2; ++k) {
        DrawItem pane;
        pane.mesh = meshQuadStrip_;
        pane.model = glm::scale(glm::translate(glm::mat4(1), panePos[k]) * face, {1.6f, 1.2f, 1.0f});
        pane.material.color = paneCol[k];
        pane.material.blend = BlendMode::AlphaBlend;
        pane.material.lit = false;
        pane.material.cull = CullMode::None;
        pane.sortDepth = sortDepth(pane.model);
        r.draw(pane);
    }

    // Additive glow billboards at the point lights.
    const glm::mat3 camRot = glm::transpose(glm::mat3(view));
    const glm::vec3 glowPos[3] = {{-2.2f, 0.6f, 1.9f}, {1.6f, 0.5f, -1.4f}, {-4.6f, 0.8f, 0.2f}};
    const glm::vec3 glowCol[3] = {{1.0f, 0.3f, 0.2f}, {0.25f, 0.45f, 1.0f}, {0.3f, 1.0f, 0.35f}};
    for (int k = 0; k < 3; ++k) {
        DrawItem g;
        g.mesh = meshQuadStrip_;
        g.model = glm::translate(glm::mat4(1), glowPos[k]) * glm::mat4(camRot) *
                  glm::scale(glm::mat4(1), glm::vec3(0.9f + 0.1f * std::sin(t)));
        g.material.baseTexture = texGlow_;
        g.material.color = glm::vec4(glowCol[k], 1.0f);
        g.material.blend = BlendMode::Additive;
        g.material.lit = false;
        g.material.cull = CullMode::None;
        g.sortDepth = sortDepth(g.model);
        r.draw(g);
    }
}

bool TestScene::renderFrame(int width, int height, float t)
{
    IRenderer& r = *r_;
    const glm::vec3 fog(0.62f, 0.68f, 0.75f);
    if (!r.beginFrame(glm::vec4(fog, 1.0f)))
        return false;

    {
        std::vector<Vertex> v;
        std::vector<std::uint32_t> idx;
        buildFlag(v, idx, t);
        r.updateMesh(meshFlag_, v, idx);
    }

    SceneParams sp;
    sp.cameraPosition = {-6.5f, 4.2f, 8.5f};
    sp.view = glm::lookAt(sp.cameraPosition, glm::vec3(0.3f, 0.6f, 0.0f), glm::vec3(0, 1, 0));
    sp.projection = glm::perspective(glm::radians(50.0f), float(width) / float(height), 0.1f, 150.0f);
    sp.ambient = glm::vec3(0.32f);
    sp.sun.direction = glm::normalize(glm::vec3(0.7f, -1.0f, -0.25f));
    sp.sun.color = glm::vec3(0.85f, 0.82f, 0.75f);
    sp.points = {{{-2.2f, 0.6f, 1.9f}, {1.0f, 0.3f, 0.2f}, 5.0f},
                 {{1.6f, 0.5f, -1.4f}, {0.25f, 0.45f, 1.0f}, 5.0f},
                 {{-4.6f, 0.8f, 0.2f}, {0.3f, 1.0f, 0.35f}, 4.0f}};
    sp.fogColor = fog;
    sp.fogStart = 12.0f;
    sp.fogEnd = 45.0f;
    sp.shadows = true;
    sp.shadowCenter = {0.0f, 0.0f, 0.0f};
    sp.shadowRadius = 9.0f;
    r.setViewport({0, 0, width, height});
    r.setScene(sp);
    drawWorld(sp.view, t, true);

    // Second pass: "mirror" inset top-right (setViewport clears depth in the new rect).
    const Rect inset{width - width / 4 - 8, 8, width / 4, height / 5};
    SceneParams mp = sp;
    mp.cameraPosition = {7.0f, 2.5f, 0.0f};
    mp.view = glm::lookAt(mp.cameraPosition, glm::vec3(0, 0.6f, 0), glm::vec3(0, 1, 0));
    mp.projection = glm::perspective(glm::radians(45.0f), float(inset.w) / float(inset.h), 0.1f, 150.0f);
    r.setViewport(inset);
    r.setScene(mp);
    drawWorld(mp.view, t, false);

    // 2D overlay in the 800x600 canvas, pillarboxed/letterboxed into the window.
    const Rect canvas = fitCanvas(kCanvas, width, height);
    r.setViewport({0, 0, width, height});
    r.setCanvas(kCanvas, canvas);
    auto spr = [&](TextureHandle tex, glm::vec2 pos, glm::vec2 size, glm::vec4 col, BlendMode blend,
                   glm::vec2 uv0 = {0, 0}, glm::vec2 uv1 = {1, 1}) {
        Sprite s;
        s.texture = tex;
        s.pos = pos;
        s.size = size;
        s.color = col;
        s.blend = blend;
        s.uvMin = uv0;
        s.uvMax = uv1;
        r.sprite(s);
    };
    const glm::vec4 frame(1, 1, 1, 0.9f);
    spr(0, {0, 0}, {800, 4}, frame, BlendMode::AlphaBlend);
    spr(0, {0, 596}, {800, 4}, frame, BlendMode::AlphaBlend);
    spr(0, {0, 4}, {4, 592}, frame, BlendMode::AlphaBlend);
    spr(0, {796, 4}, {4, 592}, frame, BlendMode::AlphaBlend);
    spr(texPanel_, {16, 16}, {300, 96}, glm::vec4(1), BlendMode::AlphaBlend);
    spr(0, {32, 40}, {260, 18}, glm::vec4(0, 0, 0, 0.6f), BlendMode::AlphaBlend);
    spr(texBar_, {32, 40}, {260 * 0.7f, 18}, glm::vec4(1), BlendMode::Opaque, {0, 0}, {0.7f, 1});
    spr(texBar_, {32, 70}, {260 * 0.35f, 18}, glm::vec4(0.6f, 0.8f, 1, 1), BlendMode::AlphaBlend, {0, 0}, {0.35f, 1});
    spr(texGlow_, {700, 24}, {80, 80}, glm::vec4(1.0f, 0.6f, 0.1f, 1), BlendMode::Additive);
    spr(texFlag_, {24, 504}, {128, 72}, glm::vec4(1), BlendMode::Opaque, {0.25f, 0}, {0.75f, 1});
    spr(texBlob_, {168, 504}, {96, 72}, glm::vec4(1), BlendMode::Modulate);
    spr(texFence_, {664, 488}, {112, 96}, glm::vec4(1), BlendMode::AlphaTest);
    r.endFrame();
    return true;
}

} // namespace hr::render
