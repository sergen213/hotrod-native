#include "formats/level.h"

#include <cstring>
#include <format>
#include <map>
#include <unordered_set>
#include <unordered_map>

namespace hr::formats::level {

std::string_view className(std::uint32_t c)
{
    switch (static_cast<ClassId>(c)) {
    case ClassId::PhyEnvironment: return "cpPhyEnvironment";
    case ClassId::PhyRealObject: return "cpPhyRealObject";
    case ClassId::PhyMaterial: return "cpPhyMaterial";
    case ClassId::Sound3D: return "cpSound3D";
    case ClassId::CMXEntity: return "cpCMXEntity";
    case ClassId::GraphicEntity: return "cpGraphicEntity";
    case ClassId::SoundEntity: return "cpSoundEntity";
    case ClassId::Entity: return "cpEntity";
    case ClassId::ClipEntity: return "cpClipEntity";
    case ClassId::LevelEntity: return "cpLevelEntity";
    case ClassId::ParticleSystemEntity: return "cpParticleSystemEntity";
    case ClassId::ZoneEntity: return "cpZoneEntity";
    case ClassId::PackageEntity: return "cpPackageEntity";
    case ClassId::CameraEntity: return "cpCameraEntity";
    case ClassId::PhysicsEntity: return "cpPhysicsEntity";
    case ClassId::ClipBSP: return "cpClipBSP";
    }
    return cmx::className(c);
}

// ---- IVP_Compact_Surface --------------------------------------------------------------------------------

namespace {

template <class T> bool rd(std::span<const std::uint8_t> d, std::uint64_t off, T& v)
{
    if (off > d.size() || d.size() - off < sizeof(T)) return false;
    std::memcpy(&v, d.data() + off, sizeof(T));
    return true;
}

} // namespace

std::optional<CompactSurface> parseCompactSurface(std::span<const std::uint8_t> d, std::string& error)
{
    CompactSurface s;
    std::uint32_t packed = 0;
    if (!rd(d, 0, s.massCenter) || !rd(d, 12, s.rotationInertia) || !rd(d, 24, s.upperLimitRadius) ||
        !rd(d, 28, packed) || !rd(d, 32, s.ledgetreeRoot)) {
        error = "compact surface header truncated";
        return std::nullopt;
    }
    s.maxDeviation = packed & 0xff;
    s.byteSize = packed >> 8;
    if (s.byteSize != d.size()) {
        error = std::format("compact surface byte_size {} != array size {}", s.byteSize, d.size());
        return std::nullopt;
    }
    std::map<std::uint64_t, std::uint32_t> pointIndex; // absolute point offset -> points index
    std::vector<std::uint64_t> stack{s.ledgetreeRoot};
    // A ledgetree is a tree with one ledge per leaf: offsets that converge (a DAG) would be walked
    // exponentially often and duplicate triangles, so a second visit means a corrupt surface.
    std::unordered_set<std::uint64_t> visited;
    while (!stack.empty()) {
        const std::uint64_t node = stack.back();
        stack.pop_back();
        if (!visited.insert(node).second) {
            error = std::format("ledgetree node 0x{:x} reached twice", node);
            return std::nullopt;
        }
        std::int32_t right = 0, ledgeRel = 0;
        if (node < 48 || !rd(d, node, right) || !rd(d, node + 4, ledgeRel)) {
            error = std::format("ledgetree node 0x{:x} out of range", node);
            return std::nullopt;
        }
        if (right != 0) { // inner node: left child follows (28 bytes), right child at node+right
            if (right < 0 || stack.size() > 4096) {
                error = std::format("ledgetree node 0x{:x}: bad right offset {}", node, right);
                return std::nullopt;
            }
            stack.push_back(node + 28);
            stack.push_back(node + static_cast<std::uint64_t>(right));
            continue;
        }
        const std::int64_t ledge = static_cast<std::int64_t>(node) + ledgeRel;
        std::int32_t pointRel = 0;
        std::uint16_t ntri = 0;
        if (ledge < 48 || !rd(d, ledge, pointRel) || !rd(d, ledge + 12, ntri)) {
            error = std::format("ledge at {} out of range", ledge);
            return std::nullopt;
        }
        if (!visited.insert(static_cast<std::uint64_t>(ledge) | 1ull << 63).second) {
            error = std::format("ledge at {} shared by two leaves", ledge);
            return std::nullopt;
        }
        const std::int64_t pointBase = ledge + pointRel;
        ++s.ledgeCount;
        for (std::uint32_t t = 0; t < ntri; ++t) {
            const std::uint64_t to = static_cast<std::uint64_t>(ledge) + 16 + 16ull * t;
            std::uint32_t w0 = 0;
            if (!rd(d, to, w0)) {
                error = "ledge triangle out of range";
                return std::nullopt;
            }
            CompactSurface::Triangle tri;
            tri.material = (w0 >> 24) & 0x7f;
            for (int e = 0; e < 3; ++e) {
                std::uint32_t edge = 0;
                rd(d, to + 4 + 4 * e, edge);
                const std::int64_t po = pointBase + 16ll * (edge & 0xffff);
                glm::vec3 p;
                if (po < 0 || !rd(d, static_cast<std::uint64_t>(po), p)) {
                    error = "compact point out of range";
                    return std::nullopt;
                }
                auto [it, fresh] = pointIndex.try_emplace(static_cast<std::uint64_t>(po), static_cast<std::uint32_t>(s.points.size()));
                if (fresh) s.points.push_back(p);
                if (it->second > 0xffff) {
                    error = "too many compact points";
                    return std::nullopt;
                }
                tri.v[e] = static_cast<std::uint16_t>(it->second);
            }
            s.triangles.push_back(tri);
        }
    }
    return s;
}

std::int32_t ClipBSP::pointInfo(const glm::vec3& p) const
{
    std::int32_t n = nodes.empty() ? -1 : 0;
    for (std::size_t guard = 0; n >= 0 && guard <= nodes.size(); ++guard) {
        if (static_cast<std::size_t>(n) >= nodes.size()) return -1;
        const Node& nd = nodes[n];
        if (nd.plane < 0 || static_cast<std::size_t>(nd.plane) >= planes.size()) return -1;
        const Plane& pl = planes[nd.plane];
        n = glm::dot(pl.normal, p) - pl.dist >= 0.f ? nd.front : nd.back;
    }
    return n;
}

// ---- level ----------------------------------------------------------------------------------------------

namespace {

using cmx::ParamBlock;

glm::mat4 nodeLocal(const ParamBlock& pb)
{
    glm::mat4 m{1};
    for (int i = 0; i < 3; ++i)
        if (auto* f = pb.find(0x1002u + i)) m[i] = glm::vec4(f->asVec3(), 0);
    if (auto* f = pb.find(0x1001u)) m[3] = glm::vec4(f->asVec3(), 1);
    return m;
}

std::string str(const ParamBlock& pb, std::uint32_t id)
{
    auto* f = pb.find(id);
    return f ? f->asString() : std::string{};
}
double num(const ParamBlock& pb, std::uint32_t id, double def)
{
    auto* f = pb.find(id);
    return f && f->hasValue ? f->asDouble() : def;
}
std::uint32_t u32(const ParamBlock& pb, std::uint32_t id, std::uint32_t def = 0)
{
    auto* f = pb.find(id);
    if (!f) return def;
    if (f->type == 17) return f->enumValue; // Parser
    return f->hasValue ? f->asUInt() : def;
}
bool flag(const ParamBlock& pb, std::uint32_t id, bool def)
{
    auto* f = pb.find(id);
    return f && f->hasValue ? f->asBool() : def;
}
glm::vec3 vec(const ParamBlock& pb, std::uint32_t id, glm::vec3 def)
{
    auto* f = pb.find(id);
    return f && f->hasValue ? f->asVec3() : def;
}
std::uint32_t ptr(const ParamBlock& pb, std::uint32_t id)
{
    auto* f = pb.find(id);
    return f ? f->ptrChunk : 0;
}

} // namespace

const Entity* Level::findEntity(std::string_view name) const
{
    for (const auto& e : entities)
        if (e.name == name) return &e;
    return nullptr;
}

std::optional<Level> parse(std::span<const std::uint8_t> data, std::string& error)
{
    auto file = cmx::parse(data, error);
    if (!file) return std::nullopt;
    auto scene = cmx::buildScene(*file, error);
    if (!scene) return std::nullopt;
    Level lv;
    lv.file = std::move(*file);
    lv.scene = std::move(*scene);
    const auto& F = lv.file;

    std::unordered_map<std::uint32_t, int> nodeOf;
    for (std::size_t i = 0; i < lv.scene.nodes.size(); ++i) nodeOf.emplace(lv.scene.nodes[i].chunk, static_cast<int>(i));
    auto params = [&](std::uint32_t chunk, ClassId cls) -> const ParamBlock* {
        const auto* c = F.find(chunk);
        return c && c->classId == static_cast<std::uint32_t>(cls) && c->params ? &*c->params : nullptr;
    };

    // Root: the first LevelEntity / PackageEntity chunk in directory order.
    const cmx::Chunk* root = nullptr;
    for (const auto& c : F.chunks)
        if ((c.classId == std::uint32_t(ClassId::LevelEntity) || c.classId == std::uint32_t(ClassId::PackageEntity)) && c.params) {
            root = &c;
            break;
        }
    if (!root) {
        error = "no cpLevelEntity/cpPackageEntity root chunk";
        return std::nullopt;
    }
    lv.rootClass = root->classId;
    lv.rootChunk = root->id;
    const bool isLevel = root->classId == std::uint32_t(ClassId::LevelEntity);
    lv.cdTrack = isLevel ? u32(*root->params, 0x5601) : 0;
    if (!isLevel) lv.packageName = str(*root->params, 0x5b01);

    // Physics objects and clip volumes are indexed by chunk so entities can reference them.
    std::unordered_map<std::uint32_t, int> phyOf, clipOf;
    for (const auto& c : F.chunks) {
        if (!c.params) continue;
        const ParamBlock& pb = *c.params;
        if (c.classId == std::uint32_t(ClassId::PhyRealObject)) {
            PhysicsObject o;
            o.chunk = c.id;
            o.name = c.name;
            o.local = nodeLocal(pb);
            o.noCollisionGroup = str(pb, 0x3101);
            o.unmoveable = flag(pb, 0x3102, false);
            o.ball = flag(pb, 0x3103, false);
            o.ballRadius = num(pb, 0x3104, 1);
            o.startsAlive = flag(pb, 0x3105, true);
            o.collisionEnabled = flag(pb, 0x3106, true);
            o.mass = num(pb, 0x3109, 1);
            o.rotationInertia = vec(pb, 0x310b, glm::vec3{1});
            o.speedDamping = num(pb, 0x310c, 0);
            o.rotationSpeedDamping = vec(pb, 0x310d, glm::vec3{0});
            o.extraRadius = num(pb, 0x310e, 0);
            o.phantom = flag(pb, 0x310f, false);
            if (auto* m = params(ptr(pb, 0x3108), ClassId::PhyMaterial)) {
                o.friction = num(*m, 0x3201, 1);
                o.elasticity = num(*m, 0x3202, 0);
            }
            if (auto* f = pb.find(0x3110u); f && !f->value.empty()) {
                std::string e;
                o.surface = parseCompactSurface(f->value, e);
                if (!o.surface) {
                    error = std::format("chunk 0x{:x} '{}': {}", c.id, c.name, e);
                    return std::nullopt;
                }
            }
            phyOf[c.id] = static_cast<int>(lv.physicsObjects.size());
            lv.physicsObjects.push_back(std::move(o));
        } else if (c.classId == std::uint32_t(ClassId::ClipBSP)) {
            ClipBSP b;
            b.chunk = c.id;
            b.contents = u32(pb, 0xf001);
            b.mins = vec(pb, 0xf002, glm::vec3{0});
            b.maxs = vec(pb, 0xf003, glm::vec3{0});
            const auto* nf = pb.find(0xf005u);
            const auto* pf = pb.find(0xf007u);
            const std::uint32_t nn = u32(pb, 0xf004), np = u32(pb, 0xf006);
            if (!nf || !pf || nf->value.size() != std::size_t(nn) * 12 || pf->value.size() != std::size_t(np) * 20) {
                error = std::format("cpClipBSP 0x{:x}: node/plane array size mismatch", c.id);
                return std::nullopt;
            }
            b.nodes.resize(nn);
            b.planes.resize(np);
            for (std::uint32_t i = 0; i < nn; ++i) std::memcpy(&b.nodes[i], nf->value.data() + 12 * i, 12);
            for (std::uint32_t i = 0; i < np; ++i) {
                const auto* p = pf->value.data() + 20 * i;
                std::memcpy(&b.planes[i].type, p, 4);
                std::memcpy(&b.planes[i].normal, p + 4, 12);
                std::memcpy(&b.planes[i].dist, p + 16, 4);
            }
            for (const auto& n : b.nodes)
                if (n.plane < 0 || std::uint32_t(n.plane) >= np || (n.front >= 0 && std::uint32_t(n.front) >= nn) ||
                    (n.back >= 0 && std::uint32_t(n.back) >= nn)) {
                    error = std::format("cpClipBSP 0x{:x}: node index out of range", c.id);
                    return std::nullopt;
                }
            clipOf[c.id] = static_cast<int>(lv.clips.size());
            lv.clips.push_back(std::move(b));
        } else if (c.classId == std::uint32_t(ClassId::PhyEnvironment)) {
            lv.gravity = vec(pb, 0x3001, lv.gravity);
        } else if (c.classId == static_cast<std::uint32_t>(cmx::ClassId::Fog) && !lv.fog.present) {
            lv.fog.present = true;
            lv.fog.density = static_cast<float>(num(pb, 0x1401, 0));
            lv.fog.start = num(pb, 0x1402, 0);
            lv.fog.end = num(pb, 0x1403, 0);
            lv.fog.color = lv.scene.fogColor;
        }
    }

    // Entities: the root's Entities pointer array (0x5602 level / 0x5b02 package), in file order.
    std::vector<std::uint32_t> ids;
    if (auto* f = root->params->find(isLevel ? 0x5602u : 0x5b02u)) ids = f->pointerTargets();
    for (std::uint32_t id : ids) {
        const auto* c = F.find(id);
        if (!c || !c->params) {
            lv.warnings.push_back(std::format("entity chunk 0x{:x} missing", id));
            continue;
        }
        const ParamBlock& pb = *c->params;
        Entity e;
        e.chunk = id;
        e.classId = c->classId;
        e.name = str(pb, 0x5001);
        e.targetName = str(pb, 0x500a);
        e.nodeChunk = ptr(pb, 0x5015);
        if (auto it = nodeOf.find(e.nodeChunk); e.nodeChunk && it != nodeOf.end()) e.node = it->second;
        switch (static_cast<ClassId>(c->classId)) {
        case ClassId::CameraEntity:
            if (auto* cp = params(ptr(pb, 0x5c01), static_cast<ClassId>(cmx::ClassId::Camera))) {
                Camera cam;
                cam.chunk = ptr(pb, 0x5c01);
                cam.local = nodeLocal(*cp);
                cam.nearClip = num(*cp, 0x1701, cam.nearClip);
                cam.farClip = num(*cp, 0x1702, cam.farClip);
                cam.umax = num(*cp, 0x1707, cam.umax);
                cam.umin = num(*cp, 0x1708, cam.umin);
                cam.vmax = num(*cp, 0x1709, cam.vmax);
                cam.vmin = num(*cp, 0x170a, cam.vmin);
                cam.dist = num(*cp, 0x170b, cam.dist);
                cam.projection = u32(*cp, 0x170c);
                e.camera = cam;
            }
            e.dynamicFov = flag(pb, 0x5c02, false);
            break;
        case ClassId::PhysicsEntity:
            if (auto it = phyOf.find(ptr(pb, 0x5d02)); it != phyOf.end()) e.physicsObject = it->second;
            e.cmxGraphic = str(pb, 0x5d04);
            e.useMeshAsGraphic = flag(pb, 0x5d05, false);
            e.collisionWav = str(pb, 0x5d06);
            e.wavVolume = num(pb, 0x5d07, 1);
            e.wavRange = num(pb, 0x5d08, 0);
            e.occluder = flag(pb, 0x5d09, false);
            e.keyframed = flag(pb, 0x5d0a, false);
            e.maxTransForce = num(pb, 0x5d0b, 0);
            break;
        case ClassId::ClipEntity:
            if (auto it = clipOf.find(ptr(pb, 0x5503)); it != clipOf.end()) e.clip = it->second;
            e.exportGraphic = flag(pb, 0x5502, false);
            e.contents = u32(pb, 0x5504);
            e.animatedClip = flag(pb, 0x5505, false);
            break;
        case ClassId::SoundEntity:
            if (auto* sp = params(ptr(pb, 0x5301), ClassId::Sound3D)) {
                Sound3D s;
                s.chunk = ptr(pb, 0x5301);
                s.name = F.find(s.chunk)->name;
                s.local = nodeLocal(*sp);
                s.wav = str(*sp, 0x4002);
                s.volume = static_cast<float>(num(*sp, 0x4003, 1));
                s.range = num(*sp, 0x4004, 0);
                s.type = u32(*sp, 0x4005);
                e.sound = s;
            }
            break;
        case ClassId::CMXEntity:
            e.cmxGraphic = str(pb, 0x5101);
            break;
        case ClassId::ParticleSystemEntity: {
            ParticleSystem p;
            p.cmx = str(pb, 0x5701);
            p.maxParticles = u32(pb, 0x5702);
            p.emitRate = static_cast<float>(num(pb, 0x5703, 0));
            p.emitTimeVar = static_cast<float>(num(pb, 0x5704, 0));
            p.emitVariance = vec(pb, 0x5705, glm::vec3{0});
            p.gravity = vec(pb, 0x5706, glm::vec3{0});
            p.maxVelocity = static_cast<float>(num(pb, 0x5707, 0));
            p.ejectForce = static_cast<float>(num(pb, 0x5708, 0));
            p.chaos = static_cast<float>(num(pb, 0x5709, 0));
            e.particles = p;
            break;
        }
        default: break;
        }
        lv.entities.push_back(std::move(e));
    }
    return lv;
}

// ---- track semantics ------------------------------------------------------------------------------------

TrackInfo trackInfo(const Level& lv, std::string_view base)
{
    TrackInfo t;
    const auto& nodes = lv.scene.nodes;
    auto place = [&](std::string_view name) -> std::optional<Placement> {
        for (std::size_t i = 0; i < nodes.size(); ++i)
            if (nodes[i].name == name) {
                const glm::mat4 w = lv.scene.worldTransform(static_cast<int>(i));
                return Placement{static_cast<int>(i), glm::vec3(w[3]), glm::mat3(w)};
            }
        return std::nullopt;
    };
    t.spawn[0] = place("SPAWNPOINT01");
    t.spawn[1] = place("SPAWNPOINT02");
    t.startCam = place("STARTCAM");
    t.endCam = place("ENDCAM");
    t.finishLine = place(std::format("FINISH_LINE_NEW_{}", base));
    if (auto sky = place(std::format("SKYBOX_{}", base))) t.skybox = sky->node;
    for (const auto& e : lv.entities)
        if (e.classId == std::uint32_t(ClassId::ClipEntity) && e.clip >= 0) {
            t.finishTrigger = &lv.clips[e.clip];
            break;
        }
    for (std::string_view n : {"RACE_3", "RACE_2", "RACE_1", "RACE_GO"}) {
        int idx = -1;
        for (std::size_t i = 0; i < lv.entities.size(); ++i)
            if (lv.entities[i].name == n) idx = static_cast<int>(i);
        if (idx >= 0) t.startLights.push_back(idx);
    }
    if (t.spawn[0] && t.finishLine) t.raceLength = t.finishLine->position.z - t.spawn[0]->position.z;
    return t;
}

std::vector<glm::vec3> collisionTriangles(const PhysicsObject& o)
{
    std::vector<glm::vec3> out;
    if (!o.surface) return out;
    out.reserve(o.surface->triangles.size() * 3);
    for (const auto& tr : o.surface->triangles)
        for (auto v : tr.v) out.push_back(glm::vec3(o.local * glm::vec4(o.surface->points[v], 1)));
    return out;
}

} // namespace hr::formats::level
