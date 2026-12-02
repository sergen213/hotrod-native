// cmxdump: inspect CMX models, batch-validate, export OBJ/MTL+PNG and render offline previews.
//
//   cmxdump [opts] <file.cmx | cmx/NAME.CMX (VFS path)>
//   cmxdump --all <dir>                      parse every *.cmx in dir (exit 1 on any failure)
// Options:
//   --fields            dump every field of every chunk (and keys with --keys)
//   --keys              include animation keys in --fields output
//   --game-dir <dir>    game dir for VFS (default $HR_GAME_DIR, else ./_orig/game)
//   --obj <dir>         export <dir>/<name>.obj/.mtl and textures as PNG
//   --render <png>      software-rasterised preview (textured, z-buffered)
//   --size WxH          preview size (default 1024x768)
//   --yaw D --pitch D   preview camera angles in degrees (default 35 / 20)
//   --attach NODE=FILE  place another CMX at a node of the main model (repeatable; e.g. wheels)
//   --tex NAME=FILE     substitute a texture by name (image file path or VFS path)
//   --time T            sample node animation at time T (default: rest pose)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <print>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "core/image.h"
#include "core/paths.h"
#include "core/vfs.h"
#include "formats/cmx.h"

namespace fs = std::filesystem;
using namespace hr::formats::cmx;

namespace {

struct Ctx {
    hr::core::Vfs vfs;
    bool haveVfs = false;
    std::map<std::string, std::string> texOverride;
    std::map<std::string, std::optional<hr::core::Image>> texCache;
};

std::optional<std::vector<std::uint8_t>> readAny(Ctx& ctx, const std::string& p)
{
    if (fs::is_regular_file(p)) {
        std::ifstream f(p, std::ios::binary);
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
    }
    if (ctx.haveVfs) return ctx.vfs.read(p);
    return std::nullopt;
}

// images/<name> (Cine3D cpTextureFileIOHandler::import), then the loose Candycoats/ folder [INFERENCE].
const hr::core::Image* texture(Ctx& ctx, const std::string& name)
{
    auto it = ctx.texCache.find(name);
    if (it != ctx.texCache.end()) return it->second ? &*it->second : nullptr;
    std::optional<std::vector<std::uint8_t>> data;
    std::string hint = name;
    if (auto o = ctx.texOverride.find(name); o != ctx.texOverride.end()) {
        data = readAny(ctx, o->second);
        hint = o->second;
    }
    for (const char* dir : {"images/", "candycoats/"})
        if (!data && ctx.haveVfs) data = ctx.vfs.read(std::string(dir) + name);
    std::optional<hr::core::Image> img;
    if (data) {
        std::string err;
        img = hr::core::decodeImage(*data, hint, err);
        if (!img) std::println(stderr, "texture {}: {}", name, err);
    } else {
        std::println(stderr, "texture {}: not found", name);
    }
    return (ctx.texCache[name] = std::move(img)) ? &*ctx.texCache[name] : nullptr;
}

std::string hexBytes(const std::vector<std::uint8_t>& v, std::size_t max = 16)
{
    std::string s;
    for (std::size_t i = 0; i < std::min(v.size(), max); ++i) s += std::format("{:02x}", v[i]);
    if (v.size() > max) s += std::format("..(+{})", v.size() - max);
    return s;
}

std::string fieldValue(const Field& f)
{
    switch (f.type) {
    case 1: case 4: return std::to_string(f.asInt());
    case 7: return std::format("0x{:x}", f.asUInt());
    case 8: case 9: return std::format("{}", f.asDouble());
    case 11: { auto v = f.asVec3(); return std::format("({}, {}, {})", v.x, v.y, v.z); }
    case 12: { auto v = f.asVec4(); return std::format("({}, {}, {}, {})", v.x, v.y, v.z, v.w); }
    case 16: return '"' + f.asString() + '"';
    case 0x130: return std::format("-> mode {} class 0x{:x} chunk 0x{:x}", f.ptrMode, f.ptrClass, f.ptrChunk);
    case 0x259: {
        std::string s = std::format("-> [{}] class 0x{:x} unique:", f.ptrIndex.size(), f.ptrClass);
        for (auto c : f.ptrUniqueChunk) s += std::format(" 0x{:x}", c);
        return s;
    }
    default:
        if (arrayElementSize(f.type)) return std::format("[{}] {}", f.count, hexBytes(f.value));
        return hexBytes(f.value);
    }
}

void dumpBlock(const ParamBlock& pb, const char* indent)
{
    for (const auto& f : pb.fields) {
        std::println("{}0x{:04x} {:<36} t=0x{:x} {}", indent, f.id, f.name, f.type, fieldValue(f));
        for (const auto& u : f.unknownTags) std::println("{}  unknown tag {} ({} bytes)", indent, u.tag, u.bytes.size());
    }
}

void printSummary(const File& file, const Scene& s, bool fields, bool keys)
{
    std::println("chunks: {}  unknown tags: {}", file.chunks.size(), file.unknownTagCount);
    for (const auto& c : file.chunks) {
        std::println("chunk 0x{:04x} {:<16} @0x{:06x}-0x{:06x} '{}'{}", c.id, className(c.classId), c.offset, c.end,
                     c.name, c.hasAnimation ? std::format(" anim len={} keys={}", c.animLength, c.keys.size()) : "");
        if (fields && c.params) dumpBlock(*c.params, "    ");
        if (fields && keys)
            for (const auto& k : c.keys) {
                std::println("    key t={}", k.time);
                dumpBlock(k.params, "      ");
            }
    }
    std::println("scene graph:");
    auto rec = [&](auto&& self, int i, int depth) -> void {
        const Node& n = s.nodes[i];
        const auto p = glm::vec3(s.worldTransform(i)[3]);
        std::println("{:{}}{} '{}' world=({:.4f}, {:.4f}, {:.4f}){}{}{}", "", depth * 2, className(n.classId), n.name, p.x,
                     p.y, p.z, n.mesh >= 0 ? " mesh='" + s.meshes[n.mesh].name + "'" : "", n.aligned ? " billboard" : "",
                     n.keys.empty() ? "" : std::format(" keys={}", n.keys.size()));
        for (int j = 0; j < static_cast<int>(s.nodes.size()); ++j)
            if (s.nodes[j].parent == i) self(self, j, depth + 1);
    };
    rec(rec, 0, 1);
    for (std::size_t i = 0; i < s.nodes.size(); ++i)
        if (i && s.nodes[i].parent < 0) std::println("  (unparented) {} '{}'", className(s.nodes[i].classId), s.nodes[i].name);
    for (const auto& m : s.meshes) {
        std::println("mesh '{}': {} verts {} tris {} uvs shader {}{}{}", m.name, m.positions.size(), m.triangles.size(),
                     m.uvs.size(), m.shader.describe(), m.keys.empty() ? "" : std::format(" keys={}", m.keys.size()),
                     m.lods[0] >= 0 ? " LODs" : "");
        for (const auto& sm : buildRenderMesh(s, m))
            std::println("   submesh tex={} mat={} {} verts {} tris", sm.texture >= 0 ? s.textures[sm.texture].name : "-",
                         sm.material >= 0 ? s.materials[sm.material].name : "-", sm.vertices.size(), sm.indices.size() / 3);
    }
    for (const auto& m : s.materials)
        std::println("material '{}': diffuse=({:.3f},{:.3f},{:.3f},{:.3f}) opacity={} shininess={} env={}", m.name,
                     m.diffuse.r, m.diffuse.g, m.diffuse.b, m.diffuse.a, m.opacity, m.shininess, m.environmentMap);
    for (const auto& t : s.textures) std::println("texture '{}'", t.name);
    for (const auto& w : s.warnings) std::println("warning: {}", w);
}

struct Loaded {
    File file;
    Scene scene;
};

std::optional<Loaded> load(Ctx& ctx, const std::string& path, std::string& err)
{
    auto data = readAny(ctx, path);
    if (!data) {
        err = "cannot read " + path;
        return std::nullopt;
    }
    auto file = parse(*data, err);
    if (!file) return std::nullopt;
    auto scene = buildScene(*file, err);
    if (!scene) return std::nullopt;
    return Loaded{std::move(*file), std::move(*scene)};
}

// A drawable instance: one mesh with its world matrix.
struct Draw {
    const Scene* scene;
    const Mesh* mesh;
    glm::mat4 world;
};

std::vector<Draw> collectDraws(const Scene& s, const glm::mat4& base, double time)
{
    std::vector<Draw> out;
    std::vector<glm::mat4> world(s.nodes.size());
    for (std::size_t i = 0; i < s.nodes.size(); ++i) {
        glm::mat4 m{1};
        for (int j = static_cast<int>(i), g = 0; j >= 0 && g < 256; j = s.nodes[j].parent, ++g)
            m = (time >= 0 ? sampleNode(s.nodes[j], time) : s.nodes[j].local) * m;
        world[i] = base * m;
        if (s.nodes[i].mesh >= 0) out.push_back({&s, &s.meshes[s.nodes[i].mesh], world[i] * s.nodes[i].meshOffset});
    }
    return out;
}

std::string sanitize(std::string n)
{
    for (auto& c : n)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '-') c = '_';
    return n;
}

bool exportObj(Ctx& ctx, const std::vector<Draw>& draws, const fs::path& dir, const std::string& stem)
{
    fs::create_directories(dir);
    std::ofstream obj(dir / (stem + ".obj")), mtl(dir / (stem + ".mtl"));
    obj << "# cmxdump export\nmtllib " << stem << ".mtl\n";
    std::map<std::string, bool> written;
    std::size_t base = 1;
    for (const auto& d : draws) {
        obj << "o " << sanitize(d.mesh->name) << "\n";
        const glm::mat3 nm = glm::transpose(glm::inverse(glm::mat3(d.world)));
        for (const auto& sm : buildRenderMesh(*d.scene, *d.mesh)) {
            const std::string tex = sm.texture >= 0 ? d.scene->textures[sm.texture].name : "";
            const std::string matName = sanitize(std::format("{}_{}", sm.material >= 0 ? d.scene->materials[sm.material].name : "nomat", tex));
            if (!written[matName]) {
                written[matName] = true;
                glm::vec4 kd = sm.material >= 0 ? d.scene->materials[sm.material].diffuse : glm::vec4{1};
                mtl << "newmtl " << matName << "\nKd " << kd.r << ' ' << kd.g << ' ' << kd.b << "\n";
                if (!tex.empty()) {
                    if (const auto* img = texture(ctx, tex)) {
                        const std::string png = sanitize(tex) + ".png";
                        std::string err;
                        if (!fs::exists(dir / png) && !hr::core::writePng(dir / png, *img, err)) std::println(stderr, "{}", err);
                        mtl << "map_Kd " << png << "\n";
                    }
                }
            }
            obj << "usemtl " << matName << "\n";
            for (const auto& v : sm.vertices) {
                const glm::vec3 p = glm::vec3(d.world * glm::vec4(v.position, 1));
                const glm::vec3 n = glm::normalize(nm * v.normal);
                obj << std::format("v {} {} {}\nvt {} {}\nvn {} {} {}\n", p.x, p.y, p.z, v.uv0.x, 1.f - v.uv0.y, n.x, n.y, n.z);
            }
            for (std::size_t i = 0; i < sm.indices.size(); i += 3) {
                obj << 'f';
                for (int k = 0; k < 3; ++k) obj << ' ' << base + sm.indices[i + k] << '/' << base + sm.indices[i + k] << '/' << base + sm.indices[i + k];
                obj << '\n';
            }
            base += sm.vertices.size();
        }
    }
    return true;
}

// ---- offline rasteriser -------------------------------------------------------------------------------

glm::vec4 sample(const hr::core::Image* img, glm::vec2 uv)
{
    if (!img || !img->width) return glm::vec4{1};
    float u = uv.x - std::floor(uv.x), v = uv.y - std::floor(uv.y); // wrap (D3D: v down, image top row first)
    const auto x = std::min<std::uint32_t>(static_cast<std::uint32_t>(u * img->width), img->width - 1);
    const auto y = std::min<std::uint32_t>(static_cast<std::uint32_t>(v * img->height), img->height - 1);
    const auto* p = &img->rgba[(std::size_t(y) * img->width + x) * 4];
    return glm::vec4(p[0], p[1], p[2], p[3]) / 255.f;
}

bool render(Ctx& ctx, const std::vector<Draw>& draws, const fs::path& out, int W, int H, float yaw, float pitch)
{
    glm::vec3 lo{1e30f}, hi{-1e30f};
    for (const auto& d : draws)
        for (const auto& p : d.mesh->positions) {
            const glm::vec3 w = glm::vec3(d.world * glm::vec4(p, 1));
            lo = glm::min(lo, w);
            hi = glm::max(hi, w);
        }
    if (lo.x > hi.x) return false;
    const glm::vec3 c = (lo + hi) * 0.5f;
    const float r = std::max(glm::length(hi - lo) * 0.5f, 1e-4f);
    const float y = glm::radians(yaw), pt = glm::radians(pitch);
    // CMX space is left-handed (Direct3D): +X right, +Y up, +Z forward. Mirror Z into GL's right-handed space
    // so images match the game; the camera orbits the (mirrored) centre.
    const glm::mat4 toRH = glm::scale(glm::mat4{1}, {1, 1, -1});
    const glm::vec3 cr = glm::vec3(toRH * glm::vec4(c, 1));
    const glm::vec3 eye = cr + r * 2.1f * glm::vec3(std::sin(y) * std::cos(pt), std::sin(pt), std::cos(y) * std::cos(pt));
    const glm::mat4 vp = glm::perspective(glm::radians(45.f), float(W) / H, r * 0.1f, r * 10.f) *
                         glm::lookAt(eye, cr, {0, 1, 0}) * toRH;
    std::vector<float> depth(std::size_t(W) * H, 1e30f);
    hr::core::Image img{static_cast<std::uint32_t>(W), static_cast<std::uint32_t>(H), std::vector<std::uint8_t>(std::size_t(W) * H * 4)};
    for (int i = 0; i < W * H; ++i) {
        img.rgba[i * 4 + 0] = 70; img.rgba[i * 4 + 1] = 80; img.rgba[i * 4 + 2] = 96; img.rgba[i * 4 + 3] = 255;
    }
    const glm::vec3 light = glm::normalize(glm::vec3(0.4f, 0.8f, 0.5f));
    for (int pass = 0; pass < 2; ++pass) // opaque, then blended
        for (const auto& d : draws) {
            const glm::mat4 mvp = vp * d.world;
            const glm::mat3 nm = glm::transpose(glm::inverse(glm::mat3(d.world)));
            for (const auto& sm : buildRenderMesh(*d.scene, *d.mesh)) {
                if (sm.shader.blended() != (pass == 1)) continue;
                const auto* tex = sm.texture >= 0 && sm.shader.texturing() ? texture(ctx, d.scene->textures[sm.texture].name) : nullptr;
                const glm::vec4 kd = sm.material >= 0 ? d.scene->materials[sm.material].diffuse : glm::vec4{1};
                const bool additive = sm.shader.dstBlend() == 1;
                std::vector<glm::vec4> clip(sm.vertices.size());
                for (std::size_t i = 0; i < clip.size(); ++i) clip[i] = mvp * glm::vec4(sm.vertices[i].position, 1);
                for (std::size_t t = 0; t < sm.indices.size(); t += 3) {
                    const RenderVertex* v[3];
                    glm::vec3 s[3];
                    bool ok = true;
                    for (int k = 0; k < 3; ++k) {
                        v[k] = &sm.vertices[sm.indices[t + k]];
                        const glm::vec4 cp = clip[sm.indices[t + k]];
                        if (cp.w <= 1e-6f) ok = false;
                        s[k] = glm::vec3((cp.x / cp.w * 0.5f + 0.5f) * W, (0.5f - cp.y / cp.w * 0.5f) * H, cp.w);
                    }
                    if (!ok) continue;
                    const float area = (s[1].x - s[0].x) * (s[2].y - s[0].y) - (s[2].x - s[0].x) * (s[1].y - s[0].y);
                    if (std::abs(area) < 1e-12f) continue;
                    const int x0 = std::max(0, int(std::floor(std::min({s[0].x, s[1].x, s[2].x}))));
                    const int x1 = std::min(W - 1, int(std::ceil(std::max({s[0].x, s[1].x, s[2].x}))));
                    const int y0 = std::max(0, int(std::floor(std::min({s[0].y, s[1].y, s[2].y}))));
                    const int y1 = std::min(H - 1, int(std::ceil(std::max({s[0].y, s[1].y, s[2].y}))));
                    for (int py = y0; py <= y1; ++py)
                        for (int px = x0; px <= x1; ++px) {
                            const float fx = px + 0.5f, fy = py + 0.5f;
                            float b[3];
                            for (int k = 0; k < 3; ++k) {
                                const auto& a = s[(k + 1) % 3];
                                const auto& bb = s[(k + 2) % 3];
                                b[k] = ((bb.x - a.x) * (fy - a.y) - (fx - a.x) * (bb.y - a.y)) / area;
                            }
                            if (b[0] < 0 || b[1] < 0 || b[2] < 0) continue;
                            // perspective-correct weights
                            float w[3], sw = 0;
                            for (int k = 0; k < 3; ++k) sw += (w[k] = b[k] / s[k].z);
                            for (auto& x : w) x /= sw;
                            const float z = 1.f / sw;
                            float& dz = depth[std::size_t(py) * W + px];
                            if (z >= dz) continue;
                            glm::vec2 uv{0};
                            glm::vec3 n{0};
                            glm::vec4 vc{0};
                            for (int k = 0; k < 3; ++k) {
                                uv += w[k] * v[k]->uv0;
                                n += w[k] * v[k]->normal;
                                const auto cc = v[k]->color;
                                vc += w[k] * glm::vec4(cc & 255, cc >> 8 & 255, cc >> 16 & 255, cc >> 24) / 255.f;
                            }
                            // Material colours are lighting terms (retail diffuse is ~0.2): only used untextured.
                            glm::vec4 col = tex ? sample(tex, uv) : kd;
                            if (sm.shader.gradient() == 1) col *= vc;
                            if (sm.shader.alphaTest() && col.a < 0.5f) continue;
                            n = glm::normalize(nm * n);
                            const float lit = 0.45f + 0.55f * std::abs(glm::dot(n, light));
                            auto* px4 = &img.rgba[(std::size_t(py) * W + px) * 4];
                            if (pass == 0) {
                                dz = z;
                                for (int k = 0; k < 3; ++k) px4[k] = std::uint8_t(std::clamp(col[k] * lit, 0.f, 1.f) * 255);
                            } else {
                                for (int k = 0; k < 3; ++k) {
                                    const float dst = px4[k] / 255.f;
                                    const float o = additive ? dst + col[k] * col.a : dst * (1 - col.a) + col[k] * col.a;
                                    px4[k] = std::uint8_t(std::clamp(o, 0.f, 1.f) * 255);
                                }
                            }
                        }
                }
            }
        }
    std::string err;
    if (!hr::core::writePng(out, img, err)) {
        std::println(stderr, "{}", err);
        return false;
    }
    return true;
}

int runAll(Ctx& ctx, const fs::path& dir)
{
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(dir)) {
        std::string ext = e.path().extension().string();
        std::ranges::transform(ext, ext.begin(), ::tolower);
        if (ext == ".cmx") files.push_back(e.path());
    }
    std::ranges::sort(files);
    int ok = 0;
    std::size_t unknown = 0;
    std::map<std::uint32_t, int> classes;
    for (const auto& f : files) {
        std::string err;
        auto l = load(ctx, f.string(), err);
        if (!l) {
            std::println("FAIL {}: {}", f.filename().string(), err);
            continue;
        }
        ++ok;
        unknown += l->file.unknownTagCount;
        std::size_t tris = 0;
        for (const auto& m : l->scene.meshes) tris += m.triangles.size();
        for (const auto& c : l->file.chunks) ++classes[c.classId];
        std::println("ok   {:<28} chunks={:<4} nodes={:<3} meshes={:<3} tris={:<6} materials={:<3} textures={:<3}{}",
                     f.filename().string(), l->file.chunks.size(), l->scene.nodes.size(), l->scene.meshes.size(), tris,
                     l->scene.materials.size(), l->scene.textures.size(),
                     l->scene.warnings.empty() ? "" : std::format(" warnings={}", l->scene.warnings.size()));
    }
    for (auto [c, n] : classes) std::println("class 0x{:05x} {:<16} {}", c, className(c), n);
    std::println("parsed {}/{} files, unknown tags: {}", ok, files.size(), unknown);
    return ok == static_cast<int>(files.size()) ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    Ctx ctx;
    std::optional<std::string> allDir, objDir, renderOut, gameDir, input;
    bool fields = false, keys = false;
    int W = 1024, H = 768;
    float yaw = 35, pitch = 20;
    double time = -1;
    std::vector<std::pair<std::string, std::string>> attach;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::println(stderr, "{} needs a value", a);
                std::exit(2);
            }
            return argv[++i];
        };
        auto kv = [&](std::string v) {
            auto eq = v.find('=');
            if (eq == std::string::npos) {
                std::println(stderr, "{} expects NAME=VALUE", a);
                std::exit(2);
            }
            return std::pair{v.substr(0, eq), v.substr(eq + 1)};
        };
        if (a == "--all") allDir = next();
        else if (a == "--fields") fields = true;
        else if (a == "--keys") keys = true;
        else if (a == "--game-dir") gameDir = next();
        else if (a == "--obj") objDir = next();
        else if (a == "--render") renderOut = next();
        else if (a == "--size") { auto v = next(); std::sscanf(v.c_str(), "%dx%d", &W, &H); }
        else if (a == "--yaw") yaw = std::stof(next());
        else if (a == "--pitch") pitch = std::stof(next());
        else if (a == "--time") time = std::stod(next());
        else if (a == "--attach") attach.push_back(kv(next()));
        else if (a == "--tex") ctx.texOverride.insert(kv(next()));
        else if (a == "-h" || a == "--help") {
            std::println("usage: cmxdump [--fields [--keys]] [--obj DIR] [--render PNG [--size WxH --yaw D --pitch D]]\n"
                         "               [--attach NODE=FILE]... [--tex NAME=FILE]... [--time T] [--game-dir DIR] FILE\n"
                         "       cmxdump --all DIR");
            return 0;
        } else input = a;
    }
    if (!gameDir) {
        if (const char* e = std::getenv("HR_GAME_DIR")) gameDir = e;
        else if (fs::exists("_orig/game")) gameDir = "_orig/game";
    }
    if (gameDir) {
        std::string err;
        ctx.haveVfs = hr::core::mountGameVfs(ctx.vfs, *gameDir, {}, err);
        if (!ctx.haveVfs) std::println(stderr, "VFS: {}", err);
    }
    if (allDir) return runAll(ctx, *allDir);
    if (!input) {
        std::println(stderr, "no input (see --help)");
        return 2;
    }
    std::string err;
    auto main = load(ctx, *input, err);
    if (!main) {
        std::println(stderr, "{}: {}", *input, err);
        return 1;
    }
    if (!objDir && !renderOut) printSummary(main->file, main->scene, fields, keys);
    std::vector<Loaded> extras;
    extras.reserve(attach.size());
    auto draws = collectDraws(main->scene, glm::mat4{1}, time);
    for (const auto& [node, file] : attach) {
        const Node* n = main->scene.findNode(node);
        if (!n) {
            std::println(stderr, "--attach: no node '{}'", node);
            return 1;
        }
        auto l = load(ctx, file, err);
        if (!l) {
            std::println(stderr, "{}: {}", file, err);
            return 1;
        }
        extras.push_back(std::move(*l));
        const int idx = static_cast<int>(n - main->scene.nodes.data());
        auto more = collectDraws(extras.back().scene, main->scene.worldTransform(idx), time);
        draws.insert(draws.end(), more.begin(), more.end());
    }
    const std::string stem = sanitize(fs::path(*input).stem().string());
    if (objDir) {
        exportObj(ctx, draws, *objDir, stem);
        std::println("wrote {}", (fs::path(*objDir) / (stem + ".obj")).string());
    }
    if (renderOut) {
        if (!render(ctx, draws, *renderOut, W, H, yaw, pitch)) return 1;
        std::println("wrote {}", *renderOut);
    }
    return 0;
}
