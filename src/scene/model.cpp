#include "scene/model.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <unordered_map>

#include "core/log.h"
#include "scene/space.h"

namespace hr::scene {

namespace cmx = formats::cmx;

SurfaceKind classifyTexture(std::string_view name)
{
    // dx.dll renderMeshModel: strstr(name, "CANDYCOAT_") @1009cc1c, strstr(name, "CHROMEEFFECT_") @1009cc0c.
    if (name.find("CANDYCOAT_") != std::string_view::npos) return SurfaceKind::CandyCoat;
    if (name.find("CHROMEEFFECT_") != std::string_view::npos) return SurfaceKind::Chrome;
    return SurfaceKind::Normal;
}

ShaderMapping mapShader(const cmx::ShaderState& s, const cmx::Mesh& mesh)
{
    using render::BlendMode;
    ShaderMapping m;
    const auto src = s.srcBlend(); // ZERO, ONE, SRC_ALPHA, INV_SRC_ALPHA
    const auto dst = s.dstBlend(); // ZERO, ONE, SRC_COLOR, INV_SRC_COLOR, SRC_ALPHA, INV_SRC_ALPHA
    if (src == 1 && dst == 0) m.blend = s.alphaTest() ? BlendMode::AlphaTest : BlendMode::Opaque;
    // SRC_ALPHA/ONE + alpha test (only HUD_Tach_Needle, 0x80c533) is drawn unblended: trace frame_race @5540916.
    else if (dst == 1) m.blend = s.alphaTest() ? BlendMode::AlphaTest : BlendMode::Additive; // SRC_ALPHA/ONE, ONE/ONE
    else if (src == 0 && dst == 2) m.blend = BlendMode::Modulate;     // ZERO/SRC_COLOR
    else m.blend = s.alphaTest() && !s.blended() ? BlendMode::AlphaTest : BlendMode::AlphaBlend;
    m.depthTest = s.depthFunc() != 7; // ALWAYS
    m.depthWrite = s.depthWrite();
    m.fog = s.fog() != 0;
    m.textured = s.texturing();
    m.vertexColor = s.gradient() != 0;
    // D3D culls counter-clockwise (front = clockwise); upload reverses winding, so "front" maps to Back culling.
    const bool front = mesh.frontFaces, back = mesh.backFaces;
    if (mesh.useFrontAsTwoSided || (front && back)) m.cull = render::CullMode::None;
    else if (back && !front) m.cull = render::CullMode::Front;
    else m.cull = render::CullMode::Back;
    return m;
}

namespace {

std::uint32_t packColor(glm::vec4 c)
{
    auto b = [](float x) { return static_cast<std::uint32_t>(std::lround(std::clamp(x, 0.f, 1.f) * 255.f)); };
    return b(c.r) | b(c.g) << 8 | b(c.b) << 16 | b(c.a) << 24;
}

std::vector<glm::vec3> smoothNormals(const cmx::Mesh& mesh, const std::vector<glm::vec3>& pos)
{
    std::unordered_map<std::uint32_t, glm::vec3> groupNormal;
    auto group = [&](int v) { return mesh.shadeIndex.empty() ? static_cast<std::uint32_t>(v) : mesh.shadeIndex[v]; };
    for (const auto& t : mesh.triangles) {
        const glm::vec3 fn = glm::cross(pos[t[1]] - pos[t[0]], pos[t[2]] - pos[t[0]]);
        for (int k = 0; k < 3; ++k) groupNormal[group(t[k])] += fn;
    }
    std::vector<glm::vec3> vn(pos.size());
    for (std::size_t v = 0; v < pos.size(); ++v) {
        const glm::vec3 n = groupNormal[group(static_cast<int>(v))];
        const float l = glm::length(n);
        vn[v] = l > 1e-20f ? n / l : glm::vec3{0, 1, 0};
    }
    return vn;
}

double materialOpacity(const cmx::Material& m, double t)
{
    if (m.keys.empty()) return m.opacity;
    if (t <= m.keys.front().time) return m.keys.front().opacity;
    if (t >= m.keys.back().time) return m.keys.back().opacity;
    auto it = std::upper_bound(m.keys.begin(), m.keys.end(), t,
                               [](double v, const cmx::MaterialKey& k) { return v < k.time; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const double u = b.time > a.time ? (t - a.time) / (b.time - a.time) : 0.0;
    return a.opacity + (b.opacity - a.opacity) * u;
}

} // namespace

Model::Model(TextureCache& textures, cmx::Scene scene, std::string name)
    : r_(textures.renderer()), name_(std::move(name)), scene_(std::move(scene))
{
    for (const auto& t : scene_.textures) textures_.push_back(textures.cmxTexture(t.name));
    for (const auto& n : scene_.nodes) animLength_ = std::max(animLength_, n.keys.empty() ? 0.0 : n.animLength);
    for (const auto& m : scene_.materials) animLength_ = std::max(animLength_, m.keys.empty() ? 0.0 : m.animLength);
    meshes_.resize(scene_.meshes.size());
    for (std::size_t mi = 0; mi < scene_.meshes.size(); ++mi) {
        const cmx::Mesh& mesh = scene_.meshes[mi];
        GpuMesh& g = meshes_[mi];
        g.prelit = !mesh.vertexColor.empty() || !mesh.vertexIntensity.empty();
        if (!mesh.keys.empty()) animLength_ = std::max(animLength_, mesh.animLength);
        const auto vn = smoothNormals(mesh, mesh.positions);
        // Group triangles by (texture, material, shader) in first-use order.
        std::map<std::tuple<int, int, std::uint32_t>, std::size_t> partIdx;
        struct Build {
            std::vector<std::uint32_t> idx;
            std::unordered_map<std::uint64_t, std::uint32_t> remap;
        };
        std::vector<Build> builds;
        std::vector<render::Vertex> verts;
        std::vector<glm::ivec2> source;
        for (std::size_t p = 0; p < mesh.triangles.size(); ++p) {
            const auto& t = mesh.triangles[p];
            const int tex = mesh.polyTexture.empty() ? mesh.texture : mesh.polyTexture[p];
            const int mat = mesh.vertexMaterial.empty() ? mesh.material : mesh.vertexMaterial[t[0]];
            const std::uint32_t sh = mesh.polyShader.empty() ? mesh.shader.raw : mesh.polyShader[p];
            auto [it, fresh] = partIdx.try_emplace({tex, mat, sh}, g.parts.size());
            if (fresh) {
                Part part;
                part.texture = tex;
                part.material = mat;
                if (tex >= 0) {
                    part.tex = textures_[tex];
                    part.kind = classifyTexture(scene_.textures[tex].name);
                }
                part.state = mapShader(cmx::ShaderState{sh}, mesh);
                g.parts.push_back(part);
                builds.emplace_back();
            }
            const Part& part = g.parts[it->second];
            Build& b = builds[it->second];
            // Reverse winding (see space.h): corners 0, 2, 1.
            for (int k : {0, 2, 1}) {
                const int v = t[k];
                const int uv = mesh.uvTriangles.empty() ? -1 : mesh.uvTriangles[p][k];
                const std::uint64_t key = static_cast<std::uint64_t>(static_cast<std::uint32_t>(v)) << 32 |
                                          static_cast<std::uint32_t>(uv);
                auto [vi, isNew] = b.remap.try_emplace(key, 0u);
                if (isNew) {
                    render::Vertex rv;
                    rv.position = toRender(mesh.positions[v]);
                    rv.normal = toRender(vn[v]);
                    if (uv >= 0) rv.uv0 = rv.uv1 = mesh.uvs[uv];
                    glm::vec4 col{1};
                    if (!mesh.vertexIntensity.empty()) col = glm::vec4(mesh.vertexIntensity[v], 1);
                    if (!mesh.vertexColor.empty()) col = mesh.vertexColor[v];
                    // Candy coat stage 0 does not read DIFFUSE colour; gradient DISABLE ignores it too.
                    if (part.kind == SurfaceKind::CandyCoat || !part.state.vertexColor) col = glm::vec4(1, 1, 1, col.a);
                    rv.color = packColor(col);
                    vi->second = static_cast<std::uint32_t>(verts.size()); // provisional: per-part ranges below
                    verts.push_back(rv);
                    source.emplace_back(v, uv);
                }
                b.idx.push_back(vi->second);
            }
        }
        // Concatenate part index lists (vertices are shared in one buffer).
        std::vector<std::uint32_t> indices;
        for (std::size_t i = 0; i < g.parts.size(); ++i) {
            Part& part = g.parts[i];
            part.firstIndex = static_cast<std::uint32_t>(indices.size());
            part.indexCount = static_cast<std::uint32_t>(builds[i].idx.size());
            glm::vec3 lo(1e30f), hi(-1e30f);
            for (auto ix : builds[i].idx) {
                lo = glm::min(lo, verts[ix].position);
                hi = glm::max(hi, verts[ix].position);
            }
            part.center = part.indexCount ? (lo + hi) * 0.5f : glm::vec3(0);
            indices.insert(indices.end(), builds[i].idx.begin(), builds[i].idx.end());
        }
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const auto& v : verts) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
        g.center = verts.empty() ? glm::vec3(0) : (lo + hi) * 0.5f;
        for (const auto& v : verts) g.radius = std::max(g.radius, glm::length(v.position - g.center));
        if (verts.empty()) continue;
        g.animated = !mesh.keys.empty();
        render::MeshDesc d;
        d.vertices = verts;
        d.indices = indices;
        d.debugName = name_ + ":" + mesh.name;
        g.handle = r_.createMesh(d);
        if (g.animated) {
            g.vertices = std::move(verts);
            g.indices = std::move(indices);
            g.source = std::move(source);
        }
    }
}

Model::~Model()
{
    for (auto& g : meshes_)
        if (g.handle) r_.destroyMesh(g.handle);
}

std::shared_ptr<const Model> SceneContext::model(std::string_view path, std::string* error)
{
    std::string key = core::normalisePath(path);
    if (auto it = models_.find(key); it != models_.end()) return it->second;
    std::string err;
    std::shared_ptr<const Model> m;
    if (auto bytes = vfs().read(key)) {
        if (auto file = cmx::parse(*bytes, err)) {
            if (auto scene = cmx::buildScene(*file, err)) m = std::make_shared<Model>(textures, std::move(*scene), key);
        }
    } else {
        err = "not found";
    }
    if (!m) {
        core::log::warn("model {}: {}", key, err);
        if (error) *error = key + ": " + err;
        return nullptr;
    }
    models_.emplace(key, m);
    return m;
}

std::shared_ptr<const Model> SceneContext::model(std::string key, cmx::Scene scene)
{
    if (auto it = models_.find(key); it != models_.end()) return it->second;
    auto m = std::make_shared<Model>(textures, std::move(scene), key);
    models_.emplace(std::move(key), m);
    return m;
}

// ---- instance ------------------------------------------------------------------------------------------

ModelInstance::ModelInstance(std::shared_ptr<const Model> model) : model_(std::move(model))
{
    nodeHidden_.assign(model_->scene().nodes.size(), 0);
    nodeDetail_.assign(model_->scene().nodes.size(), 0);
    dynamicMeshes_.assign(model_->meshes().size(), 0);
    auto& r = model_->renderer();
    for (std::size_t i = 0; i < model_->meshes().size(); ++i) {
        const auto& g = model_->meshes()[i];
        if (!g.animated) continue;
        render::MeshDesc d;
        d.vertices = g.vertices;
        d.indices = g.indices;
        d.dynamic = true;
        d.debugName = model_->name() + ":anim";
        dynamicMeshes_[i] = r.createMesh(d);
    }
}

ModelInstance::~ModelInstance()
{
    for (auto h : dynamicMeshes_)
        if (h) model_->renderer().destroyMesh(h);
}

void ModelInstance::setTime(double frames)
{
    const double len = model_->animLength();
    if (looping_ && len > 0) {
        frames = std::fmod(frames, len);
        if (frames < 0) frames += len;
    }
    if (frames != time_) worldsValid_ = false;
    time_ = frames;
}

int ModelInstance::findNode(std::string_view name) const
{
    const auto& nodes = model_->scene().nodes;
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].name.size() == name.size() &&
            std::equal(name.begin(), name.end(), nodes[i].name.begin(),
                       [](char a, char b) { return std::toupper(static_cast<unsigned char>(a)) ==
                                                   std::toupper(static_cast<unsigned char>(b)); }))
            return static_cast<int>(i);
    return -1;
}

void ModelInstance::computeWorlds() const
{
    if (worldsValid_) return;
    const auto& nodes = model_->scene().nodes;
    worlds_.assign(nodes.size(), glm::mat4(1));
    std::vector<char> done(nodes.size(), 0);
    // Parents may appear after children in the chunk order: resolve recursively with a depth guard.
    auto solve = [&](auto&& self, int i, int depth) -> const glm::mat4& {
        if (!done[i]) {
            glm::mat4 local = cmx::sampleNode(nodes[i], time_);
            const int p = nodes[i].parent;
            worlds_[i] = (p >= 0 && depth < 256) ? self(self, p, depth + 1) * local : local;
            done[i] = 1;
        }
        return worlds_[i];
    };
    for (std::size_t i = 0; i < nodes.size(); ++i) solve(solve, static_cast<int>(i), 0);
    for (auto& w : worlds_) w = toRender(w);
    worldsValid_ = true;
}

glm::mat4 ModelInstance::nodeWorld(int node) const
{
    computeWorlds();
    if (node < 0 || node >= static_cast<int>(worlds_.size())) return transform_;
    return transform_ * worlds_[node];
}

void ModelInstance::worldBounds(glm::vec3& lo, glm::vec3& hi) const
{
    const auto& sc = model_->scene();
    for (std::size_t i = 0; i < sc.nodes.size(); ++i) {
        if (sc.nodes[i].mesh < 0) continue;
        const auto& g = model_->meshes()[sc.nodes[i].mesh];
        const glm::vec3 c = glm::vec3(nodeWorld(static_cast<int>(i)) * glm::vec4(g.center, 1));
        lo = glm::min(lo, c - glm::vec3(g.radius));
        hi = glm::max(hi, c + glm::vec3(g.radius));
    }
}

void ModelInstance::setNodeDetail(int node, bool d)
{
    const auto& nodes = model_->scene().nodes;
    for (std::size_t i = 0; i < nodes.size(); ++i)
        for (int p = static_cast<int>(i), guard = 0; p >= 0 && guard < 256; p = nodes[p].parent, ++guard)
            if (p == node) {
                nodeDetail_[i] = d;
                break;
            }
}

void ModelInstance::setNodeHidden(int node, bool h)
{
    if (node >= 0 && node < static_cast<int>(nodeHidden_.size())) nodeHidden_[node] = h;
}

void ModelInstance::attach(int node, ModelInstance* child, const glm::mat4& local)
{
    detach(child);
    attachments_.push_back({node, child, local});
}

void ModelInstance::detach(ModelInstance* child)
{
    std::erase_if(attachments_, [&](const Attachment& a) { return a.child == child; });
}

void ModelInstance::setAttachmentLocal(ModelInstance* child, const glm::mat4& local)
{
    for (auto& a : attachments_)
        if (a.child == child) a.local = local;
}

void ModelInstance::updateAnimatedMeshes()
{
    if (meshesTime_ == time_) return;
    meshesTime_ = time_;
    for (std::size_t i = 0; i < dynamicMeshes_.size(); ++i) {
        if (!dynamicMeshes_[i]) continue;
        const cmx::Mesh& mesh = model_->scene().meshes[i];
        const auto& g = model_->meshes()[i];
        // Linear interpolation of VertexLoc / UVs between neighbouring keys (cpPBAnimation::interpolate*).
        const auto& keys = mesh.keys;
        std::size_t a = 0, b = 0;
        float u = 0;
        if (time_ >= keys.back().time) a = b = keys.size() - 1;
        else if (time_ > keys.front().time) {
            b = static_cast<std::size_t>(std::upper_bound(keys.begin(), keys.end(), time_,
                                                          [](double v, const cmx::MeshKey& k) { return v < k.time; }) -
                                         keys.begin());
            a = b - 1;
            u = static_cast<float>((time_ - keys[a].time) / std::max(keys[b].time - keys[a].time, 1e-9));
        }
        auto pos = [&](int v) {
            const auto& pa = keys[a].positions.empty() ? mesh.positions : keys[a].positions;
            const auto& pb = keys[b].positions.empty() ? mesh.positions : keys[b].positions;
            return toRender(pa[v] + (pb[v] - pa[v]) * u);
        };
        auto uvAt = [&](int t) {
            const auto& ua = keys[a].uvs.empty() ? mesh.uvs : keys[a].uvs;
            const auto& ub = keys[b].uvs.empty() ? mesh.uvs : keys[b].uvs;
            return ua[t] + (ub[t] - ua[t]) * u;
        };
        std::vector<render::Vertex> v = g.vertices;
        for (std::size_t k = 0; k < v.size(); ++k) {
            v[k].position = pos(g.source[k].x);
            if (g.source[k].y >= 0) v[k].uv0 = v[k].uv1 = uvAt(g.source[k].y);
        }
        model_->renderer().updateMesh(dynamicMeshes_[i], v, g.indices);
    }
}

std::uint32_t ModelInstance::meshFor(const DrawContext& ctx, int baseMesh, const glm::mat4& world) const
{
    const cmx::Mesh& base = model_->scene().meshes[baseMesh];
    int lodCount = 0;
    while (lodCount < 4 && base.lods[lodCount] >= 0) ++lodCount;
    if (lodCount == 0) return static_cast<std::uint32_t>(baseMesh);
    if (ctx.lodOverride > 0) {
        const int o = std::min(ctx.lodOverride, 4);
        return static_cast<std::uint32_t>(base.lods[o - 1] >= 0 ? base.lods[o - 1] : baseMesh);
    }
    // cpModelInstance::process @100144c0: r = bounding radius of the base mesh, d = eye distance of the instance.
    const float d = glm::length(glm::vec3(ctx.view * world[3]));
    const float r = model_->meshes()[baseMesh].radius;
    float t[4];
    if (r > 10.0f) {
        t[0] = r * 1.1f, t[1] = r * 1.2f, t[2] = r * 1.3f, t[3] = r * 1.4f;
    } else {
        float f = (r <= 0.1f || 1.8f / r > 1.0f) ? 1.0f : 1.8f / r;
        f *= r;
        t[0] = f * 16.0f * 10.0f, t[1] = f * 24.0f * 10.0f, t[2] = f * 32.0f * 10.0f, t[3] = f * 40.0f * 10.0f;
    }
    int pick = baseMesh;
    for (int i = 0; i < lodCount; ++i)
        if (t[i] < d) pick = base.lods[i];
    return static_cast<std::uint32_t>(pick);
}

void ModelInstance::drawMeshNode(const DrawContext& ctx, int ni)
{
    const auto& scene = model_->scene();
    const cmx::Node& node = scene.nodes[ni];
    if (node.mesh < 0) return;
    glm::mat4 world = transform_ * worlds_[ni] * toRender(node.meshOffset);
    if (node.aligned) {
        // Billboard: the camera's rotation, keeping the node's position and scale (cpModelInstance +0x160 & 1).
        const glm::mat3 camRot = glm::transpose(glm::mat3(ctx.view));
        const glm::vec3 s(glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])),
                          glm::length(glm::vec3(world[2])));
        const glm::vec4 pos = world[3];
        world = glm::mat4(glm::vec4(camRot[0] * s.x, 0), glm::vec4(camRot[1] * s.y, 0), glm::vec4(camRot[2] * s.z, 0),
                          pos);
    }
    const cmx::Mesh& base = scene.meshes[node.mesh];
    if (base.clipFarOverride > 0 && base.clipFarOverride * 1.3 < glm::length(glm::vec3(ctx.view * world[3]))) return;
    const std::uint32_t mi = meshFor(ctx, node.mesh, world);
    const auto& g = model_->meshes()[mi];
    const render::MeshHandle handle = dynamicMeshes_[mi] ? dynamicMeshes_[mi] : g.handle;
    if (!handle) return;
    for (const auto& part : g.parts) {
        if (!part.indexCount) continue;
        render::DrawItem item;
        item.mesh = handle;
        item.firstIndex = part.firstIndex;
        item.indexCount = part.indexCount;
        item.model = world;
        const glm::vec3 c = glm::vec3(world * glm::vec4(part.center, 1));
        item.sortDepth = glm::length(c - ctx.eye);
        render::Material& m = item.material;
        m.blend = part.state.blend;
        m.cull = node.aligned ? render::CullMode::None : part.state.cull;
        m.depthTest = part.state.depthTest;
        m.depthWrite = part.state.depthWrite;
        m.fog = part.state.fog;
        // D3D state from the race/garage apitrace (docs/re/reference-harness.md 7.3): ALPHATESTENABLE stays TRUE
        // (ALPHAREF 1, GREATEREQUAL) for all 3D, so even "opaque" shaders drop alpha-0 texels.
        if (m.blend == render::BlendMode::Opaque) m.blend = render::BlendMode::AlphaTest;
        m.alphaRef = 0.5f / 255.0f;
        // Pre-lit meshes: lights off, colour = vertex colour; detail entities: vertex colour + lights;
        // meshes without vertex colours: ambient + lights (material white).
        const bool detail = nodeDetail_[ni] != 0;
        m.lit = !g.prelit || detail;
        m.vertexColorLit = g.prelit && detail;
        // MIPFILTER POINT (NONE for detail entities), MIPMAPLODBIAS -2.0, MAXMIPLEVEL per texture detail.
        m.mipFilter = detail ? render::MipFilter::None : render::MipFilter::Point;
        m.mipBias = -2.0f;
        m.minMipLevel = ctx.maxMipLevel;
        m.anisotropic = ctx.anisotropic;
        const float opacity =
            part.material >= 0 ? static_cast<float>(materialOpacity(scene.materials[part.material], time_)) : 1.0f;
        const bool textured = part.state.textured;
        switch (part.kind) {
        case SurfaceKind::CandyCoat: {
            render::TextureHandle tex = part.tex;
            if (style.textureOverride) tex = style.textureOverride;
            m.color = glm::vec4(style.vertexColor, opacity);
            m.secondTexture = textured ? tex : 0;
            m.decalBlend = true;
            if (ctx.env && ctx.env->envMap && style.envFactor > 0.0f) {
                m.envTexture = ctx.env->envMap;
                m.envAmount = style.envFactor;
                m.envMapping = render::EnvMapping::ReflectionLerp;
            }
            ctx.renderer->draw(item);
            // Paint: TFACTOR replaces the lit colour, so lighting only adds the specular term (lit meshes only).
            m.lit = false;
            m.vertexColorLit = false;
            if (!g.prelit && ctx.env && ctx.env->specularPower > 0.0f && glm::length(ctx.env->specular) > 0.0f) {
                // D3D SPECULARENABLE: specular term added after the texture stages.
                render::DrawItem spec = item;
                spec.material = render::Material{};
                spec.material.color = glm::vec4(0, 0, 0, 1);
                spec.material.specularColor = ctx.env->specular * ctx.specularScale;
                spec.material.specularPower = ctx.env->specularPower;
                spec.material.blend = render::BlendMode::Additive;
                spec.material.depthWrite = false;
                spec.material.cull = m.cull;
                spec.material.fog = m.fog;
                spec.material.lit = true;
                ctx.renderer->draw(spec);
            }
            continue;
        }
        case SurfaceKind::Chrome:
            m.color = glm::vec4(1, 1, 1, opacity);
            m.envTexture = textured ? part.tex : 0;
            m.envAmount = 1.0f;
            m.envMapping = render::EnvMapping::ReflectionLerp;
            m.lit = false; // stage 0 MODULATE(texture, TFACTOR white): lighting unused
            m.vertexColorLit = false;
            break;
        case SurfaceKind::Normal:
            // Override flag: TFACTOR white as COLORARG2 (0x99999996) => full-bright texture. Our vertex colours
            // of car meshes are ~0.996 grey, so the only difference is that 0.4 % (not compensated).
            m.baseTexture = textured ? part.tex : 0;
            m.color = glm::vec4(1, 1, 1, opacity);
            break;
        }
        ctx.renderer->draw(item);
    }
}

void ModelInstance::draw(const DrawContext& ctx)
{
    if (hidden_) return;
    computeWorlds();
    updateAnimatedMeshes();
    const auto& nodes = model_->scene().nodes;
    std::vector<char> hide(nodes.size(), 0);
    bool anyHidden = false;
    for (char h : nodeHidden_) anyHidden |= h != 0;
    if (anyHidden) {
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            int p = static_cast<int>(i);
            for (int guard = 0; p >= 0 && guard < 256; ++guard, p = nodes[p].parent)
                if (nodeHidden_[p]) {
                    hide[i] = 1;
                    break;
                }
        }
    }
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (!hide[i]) drawMeshNode(ctx, static_cast<int>(i));
    for (auto& a : attachments_) {
        if (a.node >= 0 && hide[a.node]) continue;
        a.child->setTransform(nodeWorld(a.node) * a.local);
        a.child->draw(ctx);
    }
}

void ModelInstance::drawNode(const DrawContext& ctx, int node)
{
    computeWorlds();
    updateAnimatedMeshes();
    const auto& nodes = model_->scene().nodes;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        int p = static_cast<int>(i);
        for (int guard = 0; p >= 0 && guard < 256; ++guard, p = nodes[p].parent)
            if (p == node) {
                drawMeshNode(ctx, static_cast<int>(i));
                break;
            }
    }
}

} // namespace hr::scene
