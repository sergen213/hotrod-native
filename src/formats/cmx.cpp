#include "formats/cmx.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <map>
#include <tuple>

namespace hr::formats::cmx {

std::string_view className(std::uint32_t c)
{
    switch (static_cast<ClassId>(c)) {
    case ClassId::Light: return "srLight";
    case ClassId::Fog: return "cpFog";
    case ClassId::ModelInstance: return "cpModelInstance";
    case ClassId::HierController: return "cpHierController";
    case ClassId::Node: return "cpNode";
    case ClassId::Scene: return "cpScene";
    case ClassId::Camera: return "cpCamera";
    case ClassId::MeshModel: return "cpMeshModel";
    case ClassId::Material: return "cpMaterial";
    case ClassId::TextureFile: return "cpTextureFile";
    case ClassId::DetailEntity: return "cpDetailEntity";
    }
    return "unknown";
}

// Sizes per the field importers' vtable slot 5 (CineCore 10012e10..10013c30, see docs/re/cmx.md).
std::size_t scalarValueSize(std::uint32_t t)
{
    switch (t) {
    case 2: case 5: return 1;
    case 3: case 6: return 2;
    case 1: case 4: case 7: case 8: return 4;
    case 9: case 10: return 8;
    case 11: case 14: return 12;
    case 12: case 15: return 16;
    default: return 0;
    }
}

std::size_t arrayElementSize(std::uint32_t t)
{
    switch (t) {
    case 0x66: case 0x69: return 1;
    case 0x67: case 0x6a: return 2;
    case 0x65: case 0x68: case 0x6b: case 0x6c: return 4;
    case 0x6d: case 0x6e: return 8;
    case 0x6f: case 0x72: return 12;
    case 0x70: case 0x73: return 16;
    default: return 0;
    }
}

static std::size_t rangeValueSize(std::uint32_t t)
{
    switch (t) {
    case 0xca: case 0xcd: return 1;
    case 0xcb: case 0xce: return 2;
    case 0xc9: case 0xcc: case 0xcf: case 0xd0: return 4;
    case 0xd1: return 8;
    default: return 0;
    }
}

namespace {

struct Reader {
    std::span<const std::uint8_t> d;
    std::size_t p = 0;
    std::string err;

    bool fail(std::string m)
    {
        if (err.empty()) err = std::format("{} at offset 0x{:x}", m, p);
        return false;
    }
    bool need(std::size_t n) { return n <= d.size() - std::min(p, d.size()) ? true : fail(std::format("truncated ({} bytes needed)", n)); }
    bool u32(std::uint32_t& v)
    {
        if (!need(4)) return false;
        std::memcpy(&v, d.data() + p, 4); // little-endian host assumed (x86/ARM Linux)
        p += 4;
        return true;
    }
    bool f64(double& v)
    {
        if (!need(8)) return false;
        std::memcpy(&v, d.data() + p, 8);
        p += 8;
        return true;
    }
    bool bytes(std::vector<std::uint8_t>& out, std::uint64_t n)
    {
        if (n > d.size() || !need(static_cast<std::size_t>(n))) return fail("byte run exceeds file");
        out.assign(d.begin() + p, d.begin() + p + n);
        p += n;
        return true;
    }
    bool u32s(std::vector<std::uint32_t>& out, std::uint32_t n)
    {
        if (std::uint64_t(n) * 4 > d.size() - std::min(p, d.size())) return fail("dword list exceeds file");
        out.resize(n);
        if (n) std::memcpy(out.data(), d.data() + p, std::size_t(n) * 4); // memcpy(null, ..., 0) is UB
        p += std::size_t(n) * 4;
        return true;
    }
};

bool readParamBlock(Reader& r, ParamBlock& pb, std::size_t& unknownTags)
{
    std::uint32_t v = 0;
    if (!r.u32(v)) return false;
    if (v != kParamBlockMagic) return r.fail(std::format("bad paramblock magic 0x{:08x}", v));
    std::uint32_t n = 0;
    if (!r.u32(n) || !r.u32s(pb.header, n)) return false;
    for (;;) {
        std::uint32_t member = 0;
        if (!r.u32(member)) return false;
        if (member == 0) return true;
        if (member != 4) return r.fail(std::format("bad field member ID {}", member));
        Field f;
        std::uint32_t t4 = 0, t1 = 0, t2 = 0;
        if (!r.u32(t4) || !r.u32(f.type) || !r.u32(t1) || !r.u32(f.tag1) || !r.u32(t2) || !r.u32(f.id)) return false;
        if (t4 != 4 || t1 != 1 || t2 != 2) return r.fail("bad field header");
        for (;;) {
            std::uint32_t tag = 0;
            if (!r.u32(tag)) return false;
            if (tag == 0) break;
            const std::uint32_t t = f.type;
            switch (tag) {
            case 1: if (!r.u32(f.tag1)) return false; continue;
            case 2: if (!r.u32(f.id)) return false; continue;
            case 3: if (!r.u32(f.flags)) return false; continue;
            case 4: if (!r.u32(f.type)) return false; continue;
            case 5: if (!r.u32(f.tag5)) return false; continue;
            case 6: if (!r.u32(f.tag6)) return false; continue;
            case 7: {
                std::uint32_t len = 0;
                std::vector<std::uint8_t> s;
                if (!r.u32(len) || !r.bytes(s, len)) return false;
                f.name.assign(s.begin(), std::find(s.begin(), s.end(), std::uint8_t{0}));
                continue;
            }
            default: break;
            }
            // Type-specific tags (Field::importData default branch -> vtable slot 5).
            bool handled = true;
            if (tag == 200 && scalarValueSize(t)) {
                f.hasValue = true;
                if (!r.bytes(f.value, scalarValueSize(t))) return false;
            } else if (tag == 0x12e && arrayElementSize(t)) {
                if (!r.u32(f.count) || !r.bytes(f.value, std::uint64_t(f.count) * arrayElementSize(t))) return false;
                f.hasValue = true;
            } else if (t == 16 && tag == 0xd2) {
                std::uint32_t len = 0;
                if (!r.u32(len) || !r.bytes(f.value, len)) return false;
                f.hasValue = true;
            } else if (t == 16 && tag == 0xd3) {
                if (!r.u32(f.stringTag)) return false;
            } else if (rangeValueSize(t) && (tag == 400 || tag == 401)) {
                if (!r.bytes(tag == 400 ? f.rangeMin : f.rangeMax, rangeValueSize(t))) return false;
            } else if (rangeValueSize(t) && tag == 402) {
                if (!r.u32(f.rangeTag)) return false;
            } else if ((t == 0x130 || t == 0x259) && tag >= 500 && tag <= 502) {
                if (!r.u32(tag == 500 ? f.ptrMode : tag == 501 ? f.ptrClass : f.ptrChunk)) return false;
            } else if (t == 0x130 && tag == 503) {
                // resolve marker, no payload (CineCore 1000c6b0)
            } else if (t == 0x259 && tag == 503) {
                if (!r.u32(f.ptrUnique)) return false;
            } else if (t == 0x259 && tag == 504) {
                if (!r.u32s(f.ptrIndex, f.ptrChunk)) return false;
            } else if (t == 0x259 && (tag == 505 || tag == 506)) {
                if (!r.u32s(tag == 505 ? f.ptrUniqueClass : f.ptrUniqueChunk, f.ptrUnique)) return false;
            } else if (t == 0x259 && tag == 507) {
                // resolve marker (CineCore 1000c8a0)
            } else if ((t == 17 && tag == 2001) || (t == 18 && (tag == 2021 || tag == 2022))) {
                // CineCore 1000dd70 / 1000de00: dword (always 4, ignored) then the value.
                std::uint32_t len = 0;
                if (!r.u32(len) || !r.u32(t == 17 ? f.enumValue : tag == 2021 ? f.flagMask : f.flagValue)) return false;
            } else if (tag == 100) {
                if (!r.u32(f.tag100)) return false; // srCmxField_importBaseTags (0x1000d8e0)
            } else if (tag == 110) {
                if (!r.u32(f.tag110)) return false;
            } else {
                handled = false;
            }
            if (handled) continue;
            // Unknown: length-prefixed skip, exactly like cpParamBlock::importData.
            RawTag raw{tag, {}};
            std::uint32_t len = 0;
            if (!r.u32(len) || !r.bytes(raw.bytes, len)) return false;
            f.unknownTags.push_back(std::move(raw));
            ++unknownTags;
        }
        pb.fields.push_back(std::move(f));
    }
}

template <class T> std::vector<T> readArray(const Field& f)
{
    std::vector<T> out(f.value.size() / sizeof(T));
    if (!out.empty()) std::memcpy(out.data(), f.value.data(), out.size() * sizeof(T));
    return out;
}

} // namespace

std::int32_t Field::asInt() const
{
    std::int32_t v = 0;
    if (value.size() >= 4) std::memcpy(&v, value.data(), 4);
    else if (value.size() == 2) { std::int16_t s; std::memcpy(&s, value.data(), 2); v = s; }
    else if (value.size() == 1) v = static_cast<std::int8_t>(value[0]);
    return v;
}
std::uint32_t Field::asUInt() const { return static_cast<std::uint32_t>(asInt()); }
float Field::asFloat() const
{
    if (type == 9) return static_cast<float>(asDouble());
    float v = 0;
    if (value.size() >= 4) std::memcpy(&v, value.data(), 4);
    return v;
}
double Field::asDouble() const
{
    if (type != 9) return asFloat();
    double v = 0;
    if (value.size() >= 8) std::memcpy(&v, value.data(), 8);
    return v;
}
glm::vec3 Field::asVec3() const
{
    glm::vec3 v{0};
    if (value.size() >= 12) std::memcpy(&v, value.data(), 12);
    return v;
}
glm::vec4 Field::asVec4() const
{
    glm::vec4 v{0};
    if (value.size() >= 16) std::memcpy(&v, value.data(), 16);
    return v;
}
std::string Field::asString() const
{
    return {value.begin(), std::find(value.begin(), value.end(), std::uint8_t{0})};
}
std::vector<std::uint32_t> Field::uintArray() const { return readArray<std::uint32_t>(*this); }
std::vector<glm::vec2> Field::vec2Array() const { return readArray<glm::vec2>(*this); }
std::vector<glm::vec3> Field::vec3Array() const { return readArray<glm::vec3>(*this); }
std::vector<glm::vec4> Field::vec4Array() const { return readArray<glm::vec4>(*this); }
std::vector<glm::ivec3> Field::ivec3Array() const { return readArray<glm::ivec3>(*this); }
std::vector<std::uint32_t> Field::pointerTargets() const
{
    std::vector<std::uint32_t> out(ptrIndex.size(), 0);
    for (std::size_t i = 0; i < ptrIndex.size(); ++i)
        if (ptrIndex[i] < ptrUniqueChunk.size() && ptrIndex[i] < ptrUniqueClass.size() && ptrUniqueClass[ptrIndex[i]])
            out[i] = ptrUniqueChunk[ptrIndex[i]];
    return out;
}

const Field* ParamBlock::find(std::uint32_t id) const
{
    for (const auto& f : fields)
        if (f.id == id) return &f;
    return nullptr;
}
const Field* ParamBlock::find(std::string_view name) const
{
    for (const auto& f : fields)
        if (f.name == name) return &f;
    return nullptr;
}

const Chunk* File::find(std::uint32_t id) const
{
    auto it = byId.find(id);
    return it == byId.end() ? nullptr : &chunks[it->second];
}

std::optional<File> parse(std::span<const std::uint8_t> data, std::string& error)
{
    Reader r{data, 0, {}};
    if (data.size() < 8) {
        error = "file too small";
        return std::nullopt;
    }
    std::uint32_t dirSize = 0, magic = 0;
    r.p = data.size() - 8;
    r.u32(dirSize);
    r.u32(magic);
    if (magic != kStreamFooterMagic) {
        error = std::format("bad footer magic 0x{:08x}", magic);
        return std::nullopt;
    }
    if (dirSize == 0 || dirSize % 16 || dirSize > data.size() - 8) {
        error = std::format("bad directory size {}", dirSize);
        return std::nullopt;
    }
    const std::size_t dirStart = data.size() - 8 - dirSize;
    File file;
    r.p = dirStart;
    for (std::uint32_t i = 0; i < dirSize / 16; ++i) {
        Chunk c;
        r.u32(c.id);
        r.u32(c.classId);
        r.u32(c.offset);
        r.u32(c.end);
        if (c.offset > dirStart || dirStart - c.offset < kChunkNameSize || c.end > dirStart || c.end < c.offset) {
            error = std::format("chunk 0x{:x}: offset/end out of range", c.id);
            return std::nullopt;
        }
        if (!file.byId.emplace(c.id, file.chunks.size()).second) {
            error = std::format("duplicate chunk id 0x{:x}", c.id);
            return std::nullopt;
        }
        file.chunks.push_back(std::move(c));
    }
    for (auto& c : file.chunks) {
        const auto* n = data.data() + c.offset;
        c.name.assign(reinterpret_cast<const char*>(n), strnlen(reinterpret_cast<const char*>(n), kChunkNameSize));
        Reader cr{data.first(dirStart), c.offset + kChunkNameSize, {}};
        if (cr.p == c.end) continue; // name-only chunk (cpTextureFile)
        ParamBlock pb;
        std::uint32_t m = 0;
        if (!readParamBlock(cr, pb, file.unknownTagCount) || !cr.u32(m)) {
            error = std::format("chunk 0x{:x} '{}': {}", c.id, c.name, cr.err);
            return std::nullopt;
        }
        c.params = std::move(pb);
        if (m != kAnimMagic) {
            error = std::format("chunk 0x{:x} '{}': bad animation magic 0x{:08x}", c.id, c.name, m);
            return std::nullopt;
        }
        c.hasAnimation = true;
        std::uint32_t nkeys = 0;
        if (!cr.f64(c.animLength) || !cr.u32(nkeys)) {
            error = std::format("chunk 0x{:x}: {}", c.id, cr.err);
            return std::nullopt;
        }
        if (nkeys > (dirStart - cr.p) / 12) {
            error = std::format("chunk 0x{:x}: key count {} exceeds file", c.id, nkeys);
            return std::nullopt;
        }
        c.keys.resize(nkeys);
        for (auto& k : c.keys)
            if (!cr.f64(k.time) || !readParamBlock(cr, k.params, file.unknownTagCount)) {
                error = std::format("chunk 0x{:x} '{}' key: {}", c.id, c.name, cr.err);
                return std::nullopt;
            }
    }
    return file;
}

// ---- typed scene ---------------------------------------------------------------------------------------

std::string ShaderState::describe() const
{
    static constexpr const char* kDepth[] = {"NEVER", "LESS", "EQUAL", "LEQUAL", "GREATER", "NOTEQUAL", "GEQUAL", "ALWAYS"};
    static constexpr const char* kSrc[] = {"ZERO", "ONE", "SRC_ALPHA", "INV_SRC_ALPHA"};
    static constexpr const char* kDst[] = {"ZERO", "ONE", "SRC_COLOR", "INV_SRC_COLOR", "SRC_ALPHA", "INV_SRC_ALPHA", "?6", "?7"};
    static constexpr const char* kFog[] = {"off", "on", "scale", "white"};
    static constexpr const char* kGrad[] = {"off", "modulate", "add", "?3"};
    return std::format("0x{:08x} depth={}{} color={} blend={}/{} fog={} gradient={}{} tex={} detail={}/{},{}/{} alphatest={} dither={}",
                       raw, kDepth[depthFunc()], depthWrite() ? "+write" : "", colorWrite() ? 1 : 0, kSrc[srcBlend()],
                       kDst[dstBlend()], kFog[fog()], kGrad[gradient()], secondaryGradient() ? "+2nd" : "",
                       texturing() ? 1 : 0, detailColor(), detailAlpha(), detailColor2(), detailAlpha2(),
                       alphaTest() ? 1 : 0, dither() ? 1 : 0);
}

namespace {

glm::mat4 frame(const ParamBlock& pb, std::string_view loc, std::string_view c0, std::string_view c1,
                std::string_view c2, const glm::mat4& base)
{
    glm::mat4 m = base;
    if (auto* f = pb.find(c0)) m[0] = glm::vec4(f->asVec3(), 0);
    if (auto* f = pb.find(c1)) m[1] = glm::vec4(f->asVec3(), 0);
    if (auto* f = pb.find(c2)) m[2] = glm::vec4(f->asVec3(), 0);
    if (auto* f = pb.find(loc)) m[3] = glm::vec4(f->asVec3(), 1);
    return m;
}

// Node transforms: Location 0x1001, RotColumn0..2 0x1002..0x1004 (some exporters name them Rotation1..3).
glm::mat4 nodeFrame(const ParamBlock& pb, const glm::mat4& base)
{
    glm::mat4 m = base;
    for (int i = 0; i < 3; ++i)
        if (auto* f = pb.find(0x1002u + i)) m[i] = glm::vec4(f->asVec3(), 0);
    if (auto* f = pb.find(0x1001u)) m[3] = glm::vec4(f->asVec3(), 1);
    return m;
}

} // namespace

const Node* Scene::findNode(std::string_view name) const
{
    for (const auto& n : nodes)
        if (n.name == name) return &n;
    return nullptr;
}

glm::mat4 Scene::worldTransform(int i) const
{
    glm::mat4 m{1};
    for (int guard = 0; i >= 0 && i < static_cast<int>(nodes.size()) && guard < 256; ++guard) {
        m = nodes[i].local * m;
        i = nodes[i].parent;
    }
    return m;
}

glm::mat4 sampleNode(const Node& n, double t)
{
    if (n.keys.empty()) return n.local;
    if (t <= n.keys.front().time) return n.keys.front().local;
    if (t >= n.keys.back().time) return n.keys.back().local;
    auto it = std::upper_bound(n.keys.begin(), n.keys.end(), t, [](double v, const NodeKey& k) { return v < k.time; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const float u = b.time > a.time ? static_cast<float>((t - a.time) / (b.time - a.time)) : 0.f;
    glm::mat4 m;
    for (int c = 0; c < 4; ++c) m[c] = a.local[c] + (b.local[c] - a.local[c]) * u;
    return m;
}

std::optional<Scene> buildScene(const File& file, std::string& error)
{
    Scene s;
    std::unordered_map<std::uint32_t, int> nodeIdx, meshIdx, matIdx, texIdx;
    for (const auto& c : file.chunks) {
        switch (static_cast<ClassId>(c.classId)) {
        case ClassId::TextureFile: texIdx[c.id] = static_cast<int>(s.textures.size()); s.textures.push_back({c.id, c.name}); break;
        case ClassId::Material: matIdx[c.id] = static_cast<int>(s.materials.size()); s.materials.emplace_back(); break;
        case ClassId::MeshModel: meshIdx[c.id] = static_cast<int>(s.meshes.size()); s.meshes.emplace_back(); break;
        case ClassId::HierController: case ClassId::Node: case ClassId::ModelInstance: case ClassId::Light:
        case ClassId::Camera: case ClassId::DetailEntity:
            if (!c.params) break;
            if (c.classId == static_cast<std::uint32_t>(ClassId::HierController)) {
                if (!s.nodes.empty() && s.nodes.front().classId == c.classId) {
                    error = "more than one cpHierController";
                    return std::nullopt;
                }
                for (auto& [k, v] : nodeIdx) ++v;
                nodeIdx[c.id] = 0;
                s.nodes.insert(s.nodes.begin(), Node{});
                s.nodes.front().classId = c.classId; // marks the root slot; filled below
            } else {
                nodeIdx[c.id] = static_cast<int>(s.nodes.size());
                s.nodes.emplace_back();
            }
            break;
        default:
            s.warnings.push_back(std::format("chunk 0x{:x} '{}' has unhandled class 0x{:x}", c.id, c.name, c.classId));
        }
    }
    auto lookup = [](const auto& map, std::uint32_t id) {
        auto it = map.find(id);
        return it == map.end() ? -1 : it->second;
    };
    auto ptr = [&](const ParamBlock& pb, std::string_view name, const auto& map) {
        auto* f = pb.find(name);
        return f && f->ptrChunk ? lookup(map, f->ptrChunk) : -1;
    };
    auto ptrArray = [&](const ParamBlock& pb, std::string_view name, const auto& map) {
        std::vector<int> out;
        if (auto* f = pb.find(name); f && !f->ptrIndex.empty()) {
            for (auto id : f->pointerTargets()) out.push_back(id ? lookup(map, id) : -1);
        }
        return out;
    };

    for (const auto& c : file.chunks) {
        if (!c.params) continue;
        const ParamBlock& pb = *c.params;
        const auto cls = static_cast<ClassId>(c.classId);
        if (int ni = lookup(nodeIdx, c.id); ni >= 0) {
            Node& n = s.nodes[ni];
            n.chunk = c.id;
            n.classId = c.classId;
            n.name = c.name;
            n.local = nodeFrame(pb, glm::mat4{1});
            if (auto* f = pb.find("Parent"); f && f->ptrChunk) n.parent = lookup(nodeIdx, f->ptrChunk);
            if (cls == ClassId::HierController) {
                if (auto* f = pb.find("FogColor")) s.fogColor = f->asVec3();
                if (auto* f = pb.find("BackgroundColor")) s.backgroundColor = f->asVec3();
            }
            if (cls == ClassId::ModelInstance) {
                n.mesh = ptr(pb, "Model", meshIdx);
                n.meshOffset = frame(pb, "LocalLocation", "LocalRotCol0", "LocalRotCol1", "LocalRotCol2", glm::mat4{1});
                if (auto* f = pb.find("Alignment")) n.aligned = f->asBool();
                if (auto* f = pb.find("AlignAxis")) n.alignAxis = f->asVec3();
                if (auto* f = pb.find("AlignAngle")) n.alignAngle = f->asDouble();
                if (auto* f = pb.find("ExclusionMask")) n.exclusionMask = f->asUInt();
            }
            if (cls == ClassId::DetailEntity) {
                n.mesh = ptr(pb, "MeshModel", meshIdx);
                n.parent = ptr(pb, "Node", nodeIdx);
                if (auto* f = pb.find("DetailAligned")) n.aligned = f->asBool();
                if (auto* f = pb.find("AlignmentAxis")) n.alignAxis = f->asVec3();
                if (auto* f = pb.find("AlignmentAngle")) n.alignAngle = f->asDouble();
            }
            if (cls == ClassId::Light) {
                Light l;
                auto v3 = [&](std::string_view k, glm::vec3& o) { if (auto* f = pb.find(k)) o = f->asVec3(); };
                auto fl = [&](std::string_view k, float& o) { if (auto* f = pb.find(k)) o = f->asFloat(); };
                auto db = [&](std::string_view k, double& o) { if (auto* f = pb.find(k)) o = f->asDouble(); };
                v3("Ambient", l.ambient); v3("Diffuse", l.diffuse); v3("Specular", l.specular);
                v3("Attenuation", l.attenuation); v3("SpotDirection", l.spotDirection);
                fl("Intensity", l.intensity); fl("SpotAngle", l.spotAngle); fl("SpotExponent", l.spotExponent);
                fl("SafeRange", l.range);
                db("NearAttenuationStart", l.nearStart); db("NearAttenuationEnd", l.nearEnd);
                db("FarAttenuationStart", l.farStart); db("FarAttenuationEnd", l.farEnd);
                if (auto* f = pb.find("AttenuationModel")) l.attenuationModel = f->asUInt();
                if (auto* f = pb.find("SpotEnabled")) l.spot = f->asBool();
                if (auto* f = pb.find("DirectionalEnabled")) l.directional = f->asBool();
                n.light = l;
            }
            n.animLength = c.animLength;
            glm::mat4 prev = n.local;
            for (const auto& k : c.keys) {
                prev = nodeFrame(k.params, prev);
                n.keys.push_back({k.time, prev});
            }
        } else if (int mi = lookup(matIdx, c.id); mi >= 0) {
            Material& m = s.materials[mi];
            m.chunk = c.id;
            m.name = c.name;
            if (auto* f = pb.find("Ambient")) m.ambient = f->asVec4();
            if (auto* f = pb.find("Diffuse")) m.diffuse = f->asVec4();
            if (auto* f = pb.find("Emissive")) m.emissive = f->asVec4();
            if (auto* f = pb.find("Specular")) m.specular = f->asVec4();
            if (auto* f = pb.find("Opacity")) m.opacity = f->asDouble();
            if (auto* f = pb.find("Shininess")) m.shininess = f->asDouble();
            if (auto* f = pb.find("Translucency")) m.translucency = f->asDouble();
            if (auto* f = pb.find("EnvironmentMappingOn")) m.environmentMap = f->asBool();
            m.animLength = c.animLength;
            MaterialKey prev{0, m.diffuse, m.opacity};
            for (const auto& k : c.keys) {
                // A key without Diffuse/Opacity (HUD_BlackFade_01 t=30) is not a sample of those channels: the
                // original interpolates 20 -> 40 straight through it (race start video, docs/FIDELITY.md).
                const auto* d = k.params.find("Diffuse");
                const auto* o = k.params.find("Opacity");
                if (!d && !o) continue;
                prev.time = k.time;
                if (d) prev.diffuse = d->asVec4();
                if (o) prev.opacity = o->asDouble();
                m.keys.push_back(prev);
            }
        } else if (int xi = lookup(meshIdx, c.id); xi >= 0) {
            Mesh& m = s.meshes[xi];
            m.chunk = c.id;
            m.name = c.name;
            auto arr = [&](std::string_view k) { return pb.find(k); };
            if (auto* f = arr("VertexLoc")) m.positions = f->vec3Array();
            if (auto* f = arr("PolyVertex")) m.triangles = f->ivec3Array();
            if (auto* f = arr("PolyUVIndexPass1")) m.uvTriangles = f->ivec3Array();
            if (auto* f = arr("VertexTexCoordsPass1Stage1")) m.uvs = f->vec2Array();
            if (auto* f = arr("VertexDIGPass1")) m.vertexIntensity = f->vec3Array();
            if (auto* f = arr("VertexDCGPass1")) m.vertexColor = f->vec4Array();
            if (auto* f = arr("VertexShadeIndex")) m.shadeIndex = f->uintArray();
            if (auto* f = arr("PolyShaderPass1")) m.polyShader = f->uintArray();
            if (auto* f = arr("PassCount")) m.passCount = f->asUInt();
            if (auto* f = arr("ShaderPass1")) m.shader.raw = f->asUInt();
            if (auto* f = arr("SortBias")) m.sortBias = f->asFloat();
            if (auto* f = arr("FrontFacesEnabled")) m.frontFaces = f->asBool();
            if (auto* f = arr("BackFacesEnabled")) m.backFaces = f->asBool();
            if (auto* f = arr("UseFrontAsTwoSided")) m.useFrontAsTwoSided = f->asBool();
            if (auto* f = arr("SortEnabled")) m.sortEnabled = f->asBool();
            if (auto* f = arr("CLIPFAROVERRIDE")) m.clipFarOverride = f->asDouble();
            m.texture = ptr(pb, "TexturePass1Stage1", texIdx);
            m.polyTexture = ptrArray(pb, "PolyTexturePass1Stage1", texIdx);
            m.material = ptr(pb, "MaterialPass1Front", matIdx);
            m.vertexMaterial = ptrArray(pb, "VertexMaterialPass1Front", matIdx);
            for (int i = 0; i < 4; ++i) m.lods[i] = ptr(pb, std::format("LODMODEL{}", i), meshIdx);
            if (m.passCount > 1)
                s.warnings.push_back(std::format("mesh '{}' has {} passes; only pass 1 is modelled", m.name, m.passCount));
            // Validate everything buildRenderMesh will index.
            const auto nv = m.positions.size();
            auto bad = [&](std::string_view what) {
                error = std::format("mesh 0x{:x} '{}': {}", c.id, c.name, what);
                return std::nullopt;
            };
            for (const auto& t : m.triangles)
                for (int k = 0; k < 3; ++k)
                    if (t[k] < 0 || static_cast<std::size_t>(t[k]) >= nv) return bad("PolyVertex index out of range");
            if (!m.uvTriangles.empty()) {
                if (m.uvTriangles.size() != m.triangles.size()) return bad("PolyUVIndex count != polygon count");
                for (const auto& t : m.uvTriangles)
                    for (int k = 0; k < 3; ++k)
                        if (t[k] < 0 || static_cast<std::size_t>(t[k]) >= m.uvs.size()) return bad("PolyUVIndex out of range");
            }
            if (!m.vertexIntensity.empty() && m.vertexIntensity.size() != nv) return bad("VertexDIG count != vertex count");
            if (!m.vertexColor.empty() && m.vertexColor.size() != nv) return bad("VertexDCG count != vertex count");
            if (!m.shadeIndex.empty() && m.shadeIndex.size() != nv) return bad("VertexShadeIndex count != vertex count");
            if (!m.vertexMaterial.empty() && m.vertexMaterial.size() != nv) return bad("VertexMaterial count != vertex count");
            if (!m.polyTexture.empty() && m.polyTexture.size() != m.triangles.size()) return bad("PolyTexture count != polygon count");
            if (!m.polyShader.empty() && m.polyShader.size() != m.triangles.size()) return bad("PolyShader count != polygon count");
            m.animLength = c.animLength;
            for (const auto& k : c.keys) {
                MeshKey mk{k.time, {}, {}};
                if (auto* f = k.params.find("VertexLoc")) mk.positions = f->vec3Array();
                if (auto* f = k.params.find("VertexTexCoordsPass1Stage1")) mk.uvs = f->vec2Array();
                if ((!mk.positions.empty() && mk.positions.size() != nv) ||
                    (!mk.uvs.empty() && mk.uvs.size() != m.uvs.size()))
                    return bad("animation key array size mismatch");
                m.keys.push_back(std::move(mk));
            }
        }
    }
    if (s.nodes.empty() || s.nodes.front().classId != static_cast<std::uint32_t>(ClassId::HierController)) {
        error = "no cpHierController root chunk";
        return std::nullopt;
    }
    return s;
}

std::vector<Submesh> buildRenderMesh(const Scene& scene, const Mesh& mesh)
{
    const std::size_t nv = mesh.positions.size();
    // Smooth normals per shade group (VertexShadeIndex), area-weighted.
    std::unordered_map<std::uint32_t, glm::vec3> groupNormal;
    std::vector<glm::vec3> vn(nv, glm::vec3{0});
    auto group = [&](int v) { return mesh.shadeIndex.empty() ? static_cast<std::uint32_t>(v) : mesh.shadeIndex[v]; };
    for (const auto& t : mesh.triangles) {
        const glm::vec3 fn = glm::cross(mesh.positions[t[1]] - mesh.positions[t[0]], mesh.positions[t[2]] - mesh.positions[t[0]]);
        for (int k = 0; k < 3; ++k) groupNormal[group(t[k])] += fn;
    }
    for (std::size_t v = 0; v < nv; ++v) {
        glm::vec3 n = groupNormal[group(static_cast<int>(v))];
        const float l = glm::length(n);
        vn[v] = l > 1e-20f ? n / l : glm::vec3{0, 1, 0};
    }
    auto pack = [](glm::vec4 c) {
        auto b = [](float x) { return static_cast<std::uint32_t>(std::lround(std::clamp(x, 0.f, 1.f) * 255.f)); };
        return b(c.r) | b(c.g) << 8 | b(c.b) << 16 | b(c.a) << 24;
    };
    std::map<std::tuple<int, int, std::uint32_t>, std::size_t> subIdx;
    std::vector<Submesh> out;
    std::vector<std::unordered_map<std::uint64_t, std::uint32_t>> remap;
    for (std::size_t p = 0; p < mesh.triangles.size(); ++p) {
        const auto& t = mesh.triangles[p];
        const int tex = mesh.polyTexture.empty() ? mesh.texture : mesh.polyTexture[p];
        const int mat = mesh.vertexMaterial.empty() ? mesh.material : mesh.vertexMaterial[t[0]];
        const std::uint32_t sh = mesh.polyShader.empty() ? mesh.shader.raw : mesh.polyShader[p];
        auto [it, inserted] = subIdx.try_emplace({tex, mat, sh}, out.size());
        if (inserted) {
            out.push_back({tex, mat, ShaderState{sh}, {}, {}});
            remap.emplace_back();
        }
        Submesh& sm = out[it->second];
        auto& rm = remap[it->second];
        for (int k = 0; k < 3; ++k) {
            const int v = t[k];
            const int uv = mesh.uvTriangles.empty() ? -1 : mesh.uvTriangles[p][k];
            const std::uint64_t key = static_cast<std::uint64_t>(static_cast<std::uint32_t>(v)) << 32 | static_cast<std::uint32_t>(uv);
            auto [vi, fresh] = rm.try_emplace(key, static_cast<std::uint32_t>(sm.vertices.size()));
            if (fresh) {
                RenderVertex rv;
                rv.position = mesh.positions[v];
                rv.normal = vn[v];
                if (uv >= 0) rv.uv0 = rv.uv1 = mesh.uvs[uv];
                glm::vec4 col{1};
                if (!mesh.vertexIntensity.empty()) col = glm::vec4(mesh.vertexIntensity[v], 1);
                if (!mesh.vertexColor.empty()) col = mesh.vertexColor[v];
                rv.color = pack(col);
                sm.vertices.push_back(rv);
            }
            sm.indices.push_back(vi->second);
        }
    }
    (void)scene;
    return out;
}

} // namespace hr::formats::cmx
