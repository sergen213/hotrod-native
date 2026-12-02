// lvldump: inspect LVL levels / PKG packages (docs/re/levels.md), export OBJ+PNG and render offline previews.
//
//   lvldump [opts] <file.lvl|file.pkg | levels/NAME.LVL (VFS path)>...
//   lvldump --all <dir>            parse every *.lvl / *.pkg in dir (exit 1 on any failure)
// Options:
//   --game-dir <dir>     game dir for VFS (default $HR_GAME_DIR, else ./_orig/game)
//   --entities           list every entity
//   --obj <dir>          export <dir>/<NAME>.obj/.mtl (render geometry, world space), <NAME>_collision.obj
//                        and textures as PNG
//   --render <png>       software-rasterised preview (textured, z-buffered, sky omitted)
//   --view top|start|finish|EX,EY,EZ,TX,TY,TZ   preview camera (default start)
//   --collision          overlay collision triangles (red wire) and markers on the preview
//   --size WxH           preview size (default 1280x720)
#include <algorithm>
#include <array>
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
#include "formats/level.h"
#include "formats/db.h"

namespace fs = std::filesystem;
using namespace hr::formats;
using level::ClassId;

namespace {

struct Ctx {
    hr::core::Vfs vfs;
    bool haveVfs = false;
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

// Textures resolve through the "images" search path (HotRod.exe FUN_0046de10 addPath list); CANDYCOAT_* car
// paint textures used by parked low-poly cars live loose in the install's Candycoats/ folder [INFERENCE].
const hr::core::Image* texture(Ctx& ctx, const std::string& name)
{
    auto it = ctx.texCache.find(name);
    if (it != ctx.texCache.end()) return it->second ? &*it->second : nullptr;
    std::optional<hr::core::Image> img;
    for (const char* dir : {"images/", "candycoats/"})
        if (auto d = ctx.haveVfs && !img ? ctx.vfs.read(dir + name) : std::nullopt) {
            std::string err;
            img = hr::core::decodeImage(*d, name, err);
            if (!img) std::println(stderr, "texture {}: {}", name, err);
        }
    if (!img) std::println(stderr, "texture {}: not found", name);
    return (ctx.texCache[name] = std::move(img)) ? &*ctx.texCache[name] : nullptr;
}

std::string upperBase(const std::string& path)
{
    std::string b = fs::path(path).stem().string();
    for (auto& c : b) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return b;
}

std::string v3(glm::vec3 v) { return std::format("({:.4f}, {:.4f}, {:.4f})", v.x, v.y, v.z); }

// World-space drawable: one submesh instance.
struct Draw {
    const cmx::Submesh* sub;
    glm::mat4 world;
};

struct Geometry {
    std::vector<std::vector<cmx::Submesh>> meshes; // per Scene::meshes
    std::vector<Draw> draws;
};

Geometry collect(const level::Level& lv, int skipNode)
{
    Geometry g;
    for (const auto& m : lv.scene.meshes) g.meshes.push_back(cmx::buildRenderMesh(lv.scene, m));
    for (std::size_t i = 0; i < lv.scene.nodes.size(); ++i) {
        const auto& n = lv.scene.nodes[i];
        if (n.mesh < 0 || static_cast<int>(i) == skipNode) continue;
        const glm::mat4 w = lv.scene.worldTransform(static_cast<int>(i)) * n.meshOffset;
        for (const auto& s : g.meshes[n.mesh]) g.draws.push_back({&s, w});
    }
    return g;
}

void printSummary(const level::Level& lv, const std::string& base, bool entities)
{
    std::println("{} root={} chunk=0x{:x} chunks={} nodes={} meshes={} materials={} textures={}", base,
                 level::className(lv.rootClass), lv.rootChunk, lv.file.chunks.size(), lv.scene.nodes.size(),
                 lv.scene.meshes.size(), lv.scene.materials.size(), lv.scene.textures.size());
    if (lv.rootClass == std::uint32_t(ClassId::LevelEntity)) std::println("  CDTrack={}", lv.cdTrack);
    else std::println("  PackageName='{}'", lv.packageName);
    std::map<std::string, int> counts;
    for (const auto& e : lv.entities) ++counts[std::string(level::className(e.classId))];
    std::print("  entities={}:", lv.entities.size());
    for (auto& [k, v] : counts) std::print(" {}x{}", k, v);
    std::println("");
    if (lv.fog.present)
        std::println("  fog density={} range={:.3f}..{:.3f} color={} background={}", lv.fog.density, lv.fog.start,
                     lv.fog.end, v3(lv.fog.color), v3(lv.scene.backgroundColor));
    std::println("  gravity={}", v3(lv.gravity));
    for (const auto& n : lv.scene.nodes)
        if (n.light) std::println("  light '{}' dir={} diffuse={}", n.name, n.light->directional, v3(n.light->diffuse));
    for (const auto& o : lv.physicsObjects) {
        std::println("  physics '{}' loc={} unmoveable={} friction={} elasticity={} group='{}' tris={} points={} ledges={}",
                     o.name, v3(glm::vec3(o.local[3])), o.unmoveable, o.friction, o.elasticity, o.noCollisionGroup,
                     o.surface ? o.surface->triangles.size() : 0, o.surface ? o.surface->points.size() : 0,
                     o.surface ? o.surface->ledgeCount : 0);
    }
    for (const auto& c : lv.clips)
        std::println("  clipBSP 0x{:x} contents={} box={}..{} nodes={} planes={}", c.chunk, c.contents, v3(c.mins),
                     v3(c.maxs), c.nodes.size(), c.planes.size());
    for (const auto& e : lv.entities) {
        if (e.sound) std::println("  sound '{}' wav={} volume={} range={} type={}", e.name, e.sound->wav, e.sound->volume, e.sound->range, e.sound->type);
        if (e.particles)
            std::println("  particles cmx={} max={} rate={} eject={} vmax={} chaos={} var={} gravity={}", e.particles->cmx,
                         e.particles->maxParticles, e.particles->emitRate, e.particles->ejectForce,
                         e.particles->maxVelocity, e.particles->chaos, v3(e.particles->emitVariance), v3(e.particles->gravity));
    }
    if (entities)
        for (const auto& e : lv.entities) {
            std::string extra;
            if (e.node >= 0) extra += std::format(" node='{}' world={}", lv.scene.nodes[e.node].name,
                                                  v3(glm::vec3(lv.scene.worldTransform(e.node)[3])));
            if (e.camera) extra += std::format(" camera loc={} clip={}..{}", v3(glm::vec3(e.camera->local[3])), e.camera->nearClip, e.camera->farClip);
            if (e.physicsObject >= 0) extra += std::format(" physics='{}'", lv.physicsObjects[e.physicsObject].name);
            if (e.clip >= 0) extra += std::format(" clip contents={}", e.contents);
            if (!e.cmxGraphic.empty()) extra += std::format(" cmx={}", e.cmxGraphic);
            std::println("    {} 0x{:x} '{}'{}", level::className(e.classId), e.chunk, e.name, extra);
        }
    if (lv.rootClass != std::uint32_t(ClassId::LevelEntity)) return;
    const auto t = level::trackInfo(lv, base);
    auto pl = [&](const char* n, const std::optional<level::Placement>& p) {
        if (p) std::println("  {:<10} {} fwd={}", n, v3(p->position), v3(p->rotation[2]));
    };
    pl("SPAWN1", t.spawn[0]);
    pl("SPAWN2", t.spawn[1]);
    pl("STARTCAM", t.startCam);
    pl("ENDCAM", t.endCam);
    pl("FINISH", t.finishLine);
    if (t.finishTrigger) std::println("  finish trigger box {}..{}", v3(t.finishTrigger->mins), v3(t.finishTrigger->maxs));
    if (t.skybox >= 0) std::println("  skybox '{}'", lv.scene.nodes[t.skybox].name);
    std::print("  start lights:");
    for (int i : t.startLights) std::print(" {}={}", lv.entities[i].name, lv.entities[i].cmxGraphic);
    std::println("");
    if (t.raceLength > 0) std::println("  race length {:.3f} units = {:.1f} m at 2.54 m/unit", t.raceLength, t.raceLength * 2.54);
}

bool exportObj(Ctx& ctx, const level::Level& lv, const Geometry& g, const fs::path& dir, const std::string& base)
{
    fs::create_directories(dir);
    std::ofstream obj(dir / (base + ".obj")), mtl(dir / (base + ".mtl"));
    obj << "mtllib " << base << ".mtl\n";
    std::map<std::string, bool> mats;
    std::size_t vbase = 1;
    std::string err;
    for (const auto& d : g.draws) {
        const auto& s = *d.sub;
        std::string tex = s.texture >= 0 ? lv.scene.textures[s.texture].name : "";
        std::string mname = tex.empty() ? "untextured" : tex;
        if (!mats.count(mname)) {
            mats[mname] = true;
            mtl << "newmtl " << mname << "\nKd 1 1 1\n";
            if (!tex.empty()) {
                std::string png = fs::path(tex).stem().string() + ".png";
                mtl << "map_Kd " << png << "\n";
                if (auto* img = texture(ctx, tex); img && !fs::exists(dir / png) && !hr::core::writePng(dir / png, *img, err))
                    std::println(stderr, "{}", err);
            }
        }
        obj << "usemtl " << mname << "\n";
        const glm::mat3 nm = glm::transpose(glm::inverse(glm::mat3(d.world)));
        for (const auto& v : s.vertices) {
            const glm::vec3 p = glm::vec3(d.world * glm::vec4(v.position, 1));
            const glm::vec3 n = glm::normalize(nm * v.normal);
            obj << std::format("v {} {} {}\nvt {} {}\nvn {} {} {}\n", p.x, p.y, p.z, v.uv0.x, 1 - v.uv0.y, n.x, n.y, n.z);
        }
        for (std::size_t i = 0; i + 2 < s.indices.size(); i += 3) {
            const std::size_t a = vbase + s.indices[i], b = vbase + s.indices[i + 1], c = vbase + s.indices[i + 2];
            obj << std::format("f {0}/{0}/{0} {1}/{1}/{1} {2}/{2}/{2}\n", a, b, c);
        }
        vbase += s.vertices.size();
    }
    std::ofstream col(dir / (base + "_collision.obj"));
    std::size_t cb = 1;
    for (const auto& o : lv.physicsObjects) {
        col << "o " << o.name << "\n";
        const auto tris = level::collisionTriangles(o);
        for (const auto& p : tris) col << std::format("v {} {} {}\n", p.x, p.y, p.z);
        for (std::size_t i = 0; i < tris.size(); i += 3) col << std::format("f {} {} {}\n", cb + i, cb + i + 1, cb + i + 2);
        cb += tris.size();
    }
    std::println("wrote {}/{}.obj ({} draws), {}_collision.obj", dir.string(), base, g.draws.size(), base);
    return true;
}

// ---- tiny software rasteriser --------------------------------------------------------------------------

struct Raster {
    int w, h;
    std::vector<std::uint8_t> rgba;
    std::vector<float> depth;
    glm::mat4 vp;
    Raster(int W, int H, glm::mat4 m) : w(W), h(H), rgba(std::size_t(W) * H * 4), depth(std::size_t(W) * H, 1e30f), vp(m)
    {
        for (std::size_t i = 0; i < rgba.size(); i += 4) { rgba[i] = 110; rgba[i + 1] = 150; rgba[i + 2] = 200; rgba[i + 3] = 255; }
    }
    struct V { glm::vec4 c; glm::vec2 uv; glm::vec4 col; };
    static V lerp(const V& a, const V& b, float t) { return {a.c + (b.c - a.c) * t, a.uv + (b.uv - a.uv) * t, a.col + (b.col - a.col) * t}; }

    void tri(V in[3], const hr::core::Image* tex, bool alphaTest)
    {
        // Clip against w > near (Sutherland-Hodgman), then fan.
        std::vector<V> poly(in, in + 3), out;
        constexpr float kNear = 0.05f;
        for (std::size_t i = 0; i < poly.size(); ++i) {
            const V& a = poly[i];
            const V& b = poly[(i + 1) % poly.size()];
            const bool ia = a.c.w > kNear, ib = b.c.w > kNear;
            if (ia) out.push_back(a);
            if (ia != ib) out.push_back(lerp(a, b, (kNear - a.c.w) / (b.c.w - a.c.w)));
        }
        for (std::size_t i = 1; i + 1 < out.size(); ++i) raster(out[0], out[i], out[i + 1], tex, alphaTest);
    }
    void raster(const V& a, const V& b, const V& c, const hr::core::Image* tex, bool alphaTest)
    {
        auto scr = [&](const V& v) { return glm::vec3((v.c.x / v.c.w * 0.5f + 0.5f) * w, (0.5f - v.c.y / v.c.w * 0.5f) * h, v.c.w); };
        const glm::vec3 A = scr(a), B = scr(b), C = scr(c);
        const float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
        if (std::abs(area) < 1e-9f) return;
        const int x0 = std::max(0, int(std::floor(std::min({A.x, B.x, C.x})))), x1 = std::min(w - 1, int(std::ceil(std::max({A.x, B.x, C.x}))));
        const int y0 = std::max(0, int(std::floor(std::min({A.y, B.y, C.y})))), y1 = std::min(h - 1, int(std::ceil(std::max({A.y, B.y, C.y}))));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = x + 0.5f, py = y + 0.5f;
                float l0 = ((B.x - px) * (C.y - py) - (B.y - py) * (C.x - px)) / area;
                float l1 = ((C.x - px) * (A.y - py) - (C.y - py) * (A.x - px)) / area;
                float l2 = 1 - l0 - l1;
                if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                // perspective-correct weights
                const float q0 = l0 / A.z, q1 = l1 / B.z, q2 = l2 / C.z, qs = q0 + q1 + q2;
                const float z = 1 / qs;
                float& d = depth[std::size_t(y) * w + x];
                if (z >= d) continue;
                const glm::vec2 uv = (a.uv * q0 + b.uv * q1 + c.uv * q2) * z;
                glm::vec4 col = (a.col * q0 + b.col * q1 + c.col * q2) * z;
                if (tex && tex->width) {
                    const float fu = uv.x - std::floor(uv.x), fv = uv.y - std::floor(uv.y);
                    const std::uint32_t tx = std::min(tex->width - 1, std::uint32_t(fu * tex->width));
                    const std::uint32_t ty = std::min(tex->height - 1, std::uint32_t(fv * tex->height));
                    const auto* t = &tex->rgba[(std::size_t(ty) * tex->width + tx) * 4];
                    col *= glm::vec4(t[0], t[1], t[2], t[3]) / 255.f;
                }
                if (alphaTest && col.a < 0.5f) continue;
                d = z;
                auto* o = &rgba[(std::size_t(y) * w + x) * 4];
                for (int k = 0; k < 3; ++k) o[k] = std::uint8_t(std::clamp(col[k], 0.f, 1.f) * 255);
            }
    }
    void line(glm::vec3 p, glm::vec3 q, std::array<std::uint8_t, 3> c)
    {
        glm::vec4 a = vp * glm::vec4(p, 1), b = vp * glm::vec4(q, 1);
        if (a.w <= 0.05f || b.w <= 0.05f) return;
        const glm::vec2 A{(a.x / a.w * 0.5f + 0.5f) * w, (0.5f - a.y / a.w * 0.5f) * h};
        const glm::vec2 B{(b.x / b.w * 0.5f + 0.5f) * w, (0.5f - b.y / b.w * 0.5f) * h};
        const int n = int(std::max(std::abs(B.x - A.x), std::abs(B.y - A.y))) + 1;
        if (n > 20000) return;
        for (int i = 0; i <= n; ++i) {
            const glm::vec2 P = A + (B - A) * (float(i) / n);
            const int x = int(P.x), y = int(P.y);
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            auto* o = &rgba[(std::size_t(y) * w + x) * 4];
            o[0] = c[0]; o[1] = c[1]; o[2] = c[2];
        }
    }
};

bool render(Ctx& ctx, const level::Level& lv, const Geometry& g, const std::string& base, const std::string& view,
            bool collision, int W, int H, const fs::path& out)
{
    const auto t = level::trackInfo(lv, base);
    glm::vec3 spawn = t.spawn[0] ? t.spawn[0]->position : glm::vec3{0};
    glm::vec3 finish = t.finishLine ? t.finishLine->position : spawn + glm::vec3{0, 0, 150};
    glm::mat4 proj, viewM;
    const float aspect = float(W) / H;
    if (view == "top") {
        glm::vec3 lo{1e30f}, hi{-1e30f};
        for (const auto& o : lv.physicsObjects)
            for (const auto& p : level::collisionTriangles(o)) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
        if (lo.x > hi.x) { lo = glm::min(spawn, finish) - 20.f; hi = glm::max(spawn, finish) + 20.f; }
        const glm::vec3 c = (lo + hi) * 0.5f;
        const float half = std::max((hi.z - lo.z) * 0.5f, (hi.x - lo.x) * 0.5f * aspect) * 1.05f;
        // looking down -Y, track z axis horizontal in the image
        viewM = glm::lookAt(glm::vec3(c.x, c.y + 500, -c.z), glm::vec3(c.x, c.y, -c.z), glm::vec3(1, 0, 0));
        proj = glm::ortho(-half, half, -half / aspect, half / aspect, 1.f, 2000.f);
        proj[3][3] = 1; // keep w = 1 for the near-plane test
    } else {
        glm::vec3 eye, at;
        if (view == "finish") { eye = finish + glm::vec3(8, 4, 12); at = finish - glm::vec3(0, 0, 10); }
        else if (view == "start") { eye = spawn + glm::vec3(0, 3, -10); at = spawn + glm::vec3(0, 0, 40); }
        else if (std::sscanf(view.c_str(), "%f,%f,%f,%f,%f,%f", &eye.x, &eye.y, &eye.z, &at.x, &at.y, &at.z) != 6) {
            std::println(stderr, "bad --view {}", view);
            return false;
        }
        viewM = glm::lookAt(eye * glm::vec3(1, 1, -1), at * glm::vec3(1, 1, -1), glm::vec3(0, 1, 0));
        proj = glm::perspective(glm::radians(60.f), aspect, 0.05f, 2000.f);
    }
    // Cine is left-handed (docs/re/cmx.md): mirror Z so the right-handed glm camera shows the game's image.
    const glm::mat4 S = glm::scale(glm::mat4{1}, glm::vec3(1, 1, -1));
    Raster r(W, H, proj * viewM * S);
    for (const auto& d : g.draws) {
        const auto& s = *d.sub;
        const hr::core::Image* tex = s.texture >= 0 ? texture(ctx, lv.scene.textures[s.texture].name) : nullptr;
        const glm::mat4 m = r.vp * d.world;
        const bool at = s.shader.alphaTest() || s.shader.blended();
        for (std::size_t i = 0; i + 2 < s.indices.size(); i += 3) {
            Raster::V v[3];
            for (int k = 0; k < 3; ++k) {
                const auto& sv = s.vertices[s.indices[i + k]];
                v[k].c = m * glm::vec4(sv.position, 1);
                v[k].uv = sv.uv0;
                const std::uint32_t c = sv.color;
                v[k].col = glm::vec4(c & 0xff, c >> 8 & 0xff, c >> 16 & 0xff, c >> 24) / 255.f;
            }
            r.tri(v, tex, at);
        }
    }
    if (collision) {
        for (const auto& o : lv.physicsObjects) {
            const auto tris = level::collisionTriangles(o);
            for (std::size_t i = 0; i < tris.size(); i += 3)
                for (int k = 0; k < 3; ++k) r.line(tris[i + k], tris[i + (k + 1) % 3], {255, 40, 40});
        }
        auto cross = [&](glm::vec3 p, std::array<std::uint8_t, 3> c) {
            r.line(p - glm::vec3(1, 0, 0), p + glm::vec3(1, 0, 0), c);
            r.line(p - glm::vec3(0, 0, 1), p + glm::vec3(0, 0, 1), c);
            r.line(p, p + glm::vec3(0, 2, 0), c);
        };
        for (auto& s : t.spawn) if (s) cross(s->position, {40, 255, 40});
        if (t.finishLine) cross(t.finishLine->position, {255, 255, 0});
        if (t.finishTrigger) {
            const auto a = t.finishTrigger->mins, b = t.finishTrigger->maxs;
            for (int i = 0; i < 4; ++i) {
                const glm::vec3 p{i & 1 ? b.x : a.x, a.y, i & 2 ? b.z : a.z};
                r.line(p, {p.x, std::min(b.y, a.y + 3), p.z}, {255, 0, 255});
            }
            r.line({a.x, a.y, a.z}, {b.x, a.y, a.z}, {255, 0, 255});
            r.line({a.x, a.y, b.z}, {b.x, a.y, b.z}, {255, 0, 255});
            r.line({a.x, a.y, a.z}, {a.x, a.y, b.z}, {255, 0, 255});
            r.line({b.x, a.y, a.z}, {b.x, a.y, b.z}, {255, 0, 255});
        }
    }
    hr::core::Image img{std::uint32_t(W), std::uint32_t(H), std::move(r.rgba)};
    std::string err;
    if (!hr::core::writePng(out, img, err)) {
        std::println(stderr, "{}", err);
        return false;
    }
    std::println("wrote {}", out.string());
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    std::vector<std::string> files;
    std::optional<fs::path> objDir, renderOut, allDir;
    std::string view = "start", gameDirArg;
    bool entities = false, collision = false;
    int W = 1280, H = 720;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--obj") objDir = next();
        else if (a == "--render") renderOut = next();
        else if (a == "--view") view = next();
        else if (a == "--collision") collision = true;
        else if (a == "--entities") entities = true;
        else if (a == "--game-dir") gameDirArg = next();
        else if (a == "--all") allDir = next();
        else if (a == "--size") { if (std::sscanf(next().c_str(), "%dx%d", &W, &H) != 2) W = 1280, H = 720; }
        else if (a.starts_with("--")) {
            std::println(stderr, "usage: lvldump [--entities] [--obj DIR] [--render PNG [--view top|start|finish|ex,ey,ez,tx,ty,tz]"
                                 " [--collision] [--size WxH]] [--game-dir DIR] FILE... | --all DIR");
            return 2;
        } else files.push_back(a);
    }
    Ctx ctx;
    {
        fs::path gd = !gameDirArg.empty() ? fs::path(gameDirArg) : std::getenv("HR_GAME_DIR") ? fs::path(std::getenv("HR_GAME_DIR")) : fs::path("_orig/game");
        std::string err;
        if (fs::exists(gd / "resource.rod")) ctx.haveVfs = hr::core::mountGameVfs(ctx.vfs, gd, {}, err);
    }
    if (allDir) {
        for (const auto& e : fs::directory_iterator(*allDir)) {
            std::string ext = e.path().extension().string();
            for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (ext == ".lvl" || ext == ".pkg" || ext == ".db") files.push_back(e.path().string());
        }
        std::ranges::sort(files);
    }
    int rc = 0;
    for (const auto& f : files) {
        auto data = readAny(ctx, f);
        if (!data) {
            std::println(stderr, "{}: cannot read", f);
            rc = 1;
            continue;
        }
        std::string err;
        if (f.ends_with(".db") || f.ends_with(".DB")) {
            auto t = db::parseThumbsDb(*data, err);
            if (!t) {
                std::println(stderr, "{}: {}", f, err);
                rc = 1;
                continue;
            }
            std::println("{}: Thumbs.db {}x{} {} thumbnails", f, t->width, t->height, t->thumbnails.size());
            if (!allDir)
                for (const auto& th : t->thumbnails) std::println("  {:4} {} jpeg={} bytes", th.index, th.fileName, th.jpeg.size());
            continue;
        }
        auto lv = level::parse(*data, err);
        if (!lv) {
            std::println(stderr, "{}: {}", f, err);
            rc = 1;
            continue;
        }
        const std::string base = upperBase(f);
        if (allDir) {
            std::println("{}: OK {} entities, {} physics, {} clips", f, lv->entities.size(), lv->physicsObjects.size(), lv->clips.size());
            continue;
        }
        printSummary(*lv, base, entities);
        if (objDir || renderOut) {
            const auto t = level::trackInfo(*lv, base);
            const Geometry g = collect(*lv, t.skybox);
            if (objDir) exportObj(ctx, *lv, g, *objDir, base);
            if (renderOut && !render(ctx, *lv, g, base, view, collision, W, H, *renderOut)) rc = 1;
        }
    }
    return rc;
}
