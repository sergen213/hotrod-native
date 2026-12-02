#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "core/paths.h"
#include "core/vfs.h"
#include "formats/cmx.h"

using namespace hr::formats::cmx;

namespace {

// Minimal CMX writer mirroring the retail layout (docs/re/cmx.md).
struct W {
    std::vector<std::uint8_t> b;
    void u32(std::uint32_t v) { b.insert(b.end(), reinterpret_cast<std::uint8_t*>(&v), reinterpret_cast<std::uint8_t*>(&v) + 4); }
    void f32(float v) { std::uint32_t u; std::memcpy(&u, &v, 4); u32(u); }
    void f64(double v) { b.insert(b.end(), reinterpret_cast<std::uint8_t*>(&v), reinterpret_cast<std::uint8_t*>(&v) + 8); }
    void name(const std::string& s) { std::string n = s; n.resize(kChunkNameSize, '\xcc'); n[s.size()] = 0; b.insert(b.end(), n.begin(), n.end()); }
    void fieldHead(std::uint32_t type, std::uint32_t id, const std::string& nm)
    {
        for (std::uint32_t v : {4u, 4u, type, 1u, 0x20202020u, 2u, id, 3u, 12u, 5u, 1u, 6u, 0u, 7u}) u32(v);
        u32(static_cast<std::uint32_t>(nm.size() + 1));
        b.insert(b.end(), nm.begin(), nm.end());
        b.push_back(0);
    }
    void tail() { for (std::uint32_t v : {100u, 0u, 110u, 1u, 0u}) u32(v); }
    void vec3(std::uint32_t id, const std::string& nm, float x, float y, float z) { fieldHead(11, id, nm); u32(200); f32(x); f32(y); f32(z); tail(); }
    void i32(std::uint32_t type, std::uint32_t id, const std::string& nm, std::uint32_t v) { fieldHead(type, id, nm); u32(200); u32(v); tail(); }
    void ptr(std::uint32_t id, const std::string& nm, std::uint32_t cls, std::uint32_t chunk)
    {
        fieldHead(0x130, id, nm);
        u32(500); u32(1);
        if (chunk) { u32(501); u32(cls); u32(502); u32(chunk); u32(503); }
        u32(0);
    }
    void arr(std::uint32_t type, std::uint32_t id, const std::string& nm, const std::vector<float>& vals, std::uint32_t n)
    {
        fieldHead(type, id, nm); u32(0x12e); u32(n);
        for (float v : vals) f32(v);
        tail();
    }
    void iarr(std::uint32_t type, std::uint32_t id, const std::string& nm, const std::vector<std::uint32_t>& vals, std::uint32_t n)
    {
        fieldHead(type, id, nm); u32(0x12e); u32(n);
        for (auto v : vals) u32(v);
        tail();
    }
    void pbBegin() { u32(kParamBlockMagic); u32(2); u32(0x100); u32(0x012a0209); }
    void pbEnd() { u32(0); }
    void anim(double len = 0) { u32(kAnimMagic); f64(len); u32(0); }
};

std::vector<std::uint8_t> makeSynthetic()
{
    W w;
    struct Dir { std::uint32_t id, cls, off, end; };
    std::vector<Dir> dir;
    // root
    std::uint32_t off = 0;
    w.name("ANONYMOUS");
    w.pbBegin();
    w.vec3(0x1001, "Location", 0, 0, 0);
    w.ptr(0x1005, "Parent", 0, 0);
    w.pbEnd();
    w.anim(100);
    dir.push_back({0x10, 0x20003, off, static_cast<std::uint32_t>(w.b.size())});
    // model instance
    off = static_cast<std::uint32_t>(w.b.size());
    w.name("QUAD");
    w.pbBegin();
    w.vec3(0x1001, "Location", 1, 2, 3);
    w.vec3(0x1002, "RotColumn0", 1, 0, 0);
    w.vec3(0x1003, "RotColumn1", 0, 1, 0);
    w.vec3(0x1004, "RotColumn2", 0, 0, 1);
    w.ptr(0x1005, "Parent", 0x20003, 0x10);
    w.ptr(0x1504, "Model", 0x20100, 0x12);
    w.pbEnd();
    w.anim(100);
    dir.push_back({0x11, 0x20002, off, static_cast<std::uint32_t>(w.b.size())});
    // mesh: unit quad, two triangles, shared UVs
    off = static_cast<std::uint32_t>(w.b.size());
    w.name("QUAD");
    w.pbBegin();
    w.i32(4, 0x122d, "VertexCount", 4);
    w.i32(4, 0x1201, "PolygonCount", 2);
    w.arr(0x6f, 0x1236, "VertexLoc", {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0}, 4);
    w.iarr(0x72, 0x121e, "PolyVertex", {0, 1, 2, 0, 2, 3}, 2);
    w.iarr(0x72, 0x121a, "PolyUVIndexPass1", {0, 1, 2, 0, 2, 3}, 2);
    w.arr(0x6e, 0x1245, "VertexTexCoordsPass1Stage1", {0, 0, 1, 0, 1, 1, 0, 1}, 4);
    w.i32(7, 0x121f, "ShaderPass1", 0x0100a51b);
    w.ptr(0x1224, "TexturePass1Stage1", 0x20300, 0x13);
    w.pbEnd();
    w.anim();
    dir.push_back({0x12, 0x20100, off, static_cast<std::uint32_t>(w.b.size())});
    off = static_cast<std::uint32_t>(w.b.size());
    w.name("TEST.TGA");
    dir.push_back({0x13, 0x20300, off, static_cast<std::uint32_t>(w.b.size())});
    for (const auto& d : dir) { w.u32(d.id); w.u32(d.cls); w.u32(d.off); w.u32(d.end); }
    w.u32(static_cast<std::uint32_t>(dir.size() * 16));
    w.u32(kStreamFooterMagic);
    return w.b;
}

} // namespace

TEST(FormatsCmx, SyntheticRoundTrip)
{
    const auto data = makeSynthetic();
    std::string err;
    auto file = parse(data, err);
    ASSERT_TRUE(file) << err;
    ASSERT_EQ(file->chunks.size(), 4u);
    EXPECT_EQ(file->chunks[3].name, "TEST.TGA");
    auto scene = buildScene(*file, err);
    ASSERT_TRUE(scene) << err;
    ASSERT_EQ(scene->nodes.size(), 2u);
    const Node* q = scene->findNode("QUAD");
    ASSERT_NE(q, nullptr);
    EXPECT_EQ(q->parent, 0);
    ASSERT_GE(q->mesh, 0);
    EXPECT_EQ(glm::vec3(scene->worldTransform(1)[3]), glm::vec3(1, 2, 3));
    const Mesh& m = scene->meshes[q->mesh];
    EXPECT_EQ(m.texture, 0);
    EXPECT_EQ(scene->textures[0].vfsPath(), "images/TEST.TGA");
    EXPECT_FALSE(m.shader.blended());
    auto subs = buildRenderMesh(*scene, m);
    ASSERT_EQ(subs.size(), 1u);
    EXPECT_EQ(subs[0].vertices.size(), 4u); // shared corners deduplicated
    EXPECT_EQ(subs[0].indices.size(), 6u);
    for (const auto& v : subs[0].vertices) EXPECT_NEAR(std::abs(v.normal.z), 1.f, 1e-6f);
}

TEST(FormatsCmx, RejectsCorruptInputWithoutCrashing)
{
    const auto good = makeSynthetic();
    std::string err;
    for (std::size_t n = 0; n < good.size(); n += 3) {
        std::vector<std::uint8_t> cut(good.begin(), good.begin() + n);
        EXPECT_FALSE(parse(cut, err)) << n;
    }
    // Every single-byte corruption must either parse to a scene or fail cleanly.
    for (std::size_t i = 0; i < good.size(); i += 7) {
        auto bad = good;
        bad[i] ^= 0xff;
        if (auto f = parse(bad, err)) {
            if (auto s = buildScene(*f, err)) {
                for (const auto& m : s->meshes)
                    for (const auto& sm : buildRenderMesh(*s, m))
                        for (auto idx : sm.indices) {
                            ASSERT_LT(idx, sm.vertices.size());
                        }
            }
        }
    }
    // Out-of-range PolyVertex is rejected by buildScene.
    auto bad = good;
    const std::uint8_t pat[] = {0x1e, 0x12, 0, 0}; // field id 0x121e
    auto it = std::search(bad.begin(), bad.end(), std::begin(pat), std::end(pat));
    ASSERT_NE(it, bad.end());
    const std::uint8_t arrTag[] = {0x2e, 0x01, 0, 0}; // tag 0x12e, then count, then indices
    auto arr = std::search(it, bad.end(), std::begin(arrTag), std::end(arrTag));
    ASSERT_NE(arr, bad.end());
    arr[8] = 99; // first index of first triangle
    auto f = parse(bad, err);
    ASSERT_TRUE(f) << err;
    EXPECT_FALSE(buildScene(*f, err));
}

TEST(FormatsCmx, AllRetailModels)
{
    const char* env = std::getenv("HR_GAME_DIR");
    const std::filesystem::path gameDir = env ? env : HR_DEFAULT_GAME_DIR;
    if (!hr::core::looksLikeGameDir(gameDir)) GTEST_SKIP() << "no game data at " << gameDir;
    hr::core::Vfs vfs;
    std::string err;
    ASSERT_TRUE(hr::core::mountGameVfs(vfs, gameDir, {}, err)) << err;
    std::size_t count = 0;
    for (const auto& fi : vfs.list("cmx", true)) {
        if (!fi.path.ends_with(".cmx")) continue;
        ++count;
        SCOPED_TRACE(fi.path);
        auto data = vfs.read(fi.path);
        ASSERT_TRUE(data);
        auto file = parse(*data, err);
        ASSERT_TRUE(file) << err;
        EXPECT_EQ(file->unknownTagCount, 0u);
        auto scene = buildScene(*file, err);
        ASSERT_TRUE(scene) << err;
        EXPECT_TRUE(scene->warnings.empty());
        auto finite = [](auto v) {
            for (int i = 0; i < v.length(); ++i)
                if (!std::isfinite(v[i])) return false;
            return true;
        };
        for (std::size_t i = 0; i < scene->nodes.size(); ++i) {
            const auto w = scene->worldTransform(static_cast<int>(i));
            for (int c = 0; c < 4; ++c) ASSERT_TRUE(finite(w[c])) << scene->nodes[i].name;
            if (i) {
                EXPECT_GE(scene->nodes[i].parent, 0) << scene->nodes[i].name;
            }
        }
        for (const auto& m : scene->meshes) {
            for (const auto& p : m.positions) ASSERT_TRUE(finite(p)) << m.name;
            for (const auto& uv : m.uvs) ASSERT_TRUE(finite(uv)) << m.name;
            for (const auto& sm : buildRenderMesh(*scene, m)) {
                ASSERT_EQ(sm.indices.size() % 3, 0u);
                for (auto idx : sm.indices) ASSERT_LT(idx, sm.vertices.size()) << m.name;
                for (const auto& v : sm.vertices) ASSERT_TRUE(finite(v.normal)) << m.name;
            }
        }
        // Absent from retail data: LETTER.CMX's 065.TGA lives in menu/Font/HotRod01/ (glyph swapped at runtime?),
        // HUD_RACE.CMX's HUD_LABEL_* do not exist anywhere in the install.
        static const std::vector<std::string> kAbsent = {"065.TGA", "HUD_LABEL_LAP.TGA", "HUD_LABEL_POSITION.TGA",
                                                          "HUD_LABEL_TIME.TGA"};
        for (const auto& t : scene->textures)
            if (std::ranges::find(kAbsent, t.name) == kAbsent.end()) {
                EXPECT_TRUE(vfs.exists(t.vfsPath()) || vfs.exists("candycoats/" + t.name)) << t.name;
            }
    }
    EXPECT_EQ(count, 85u);
}
