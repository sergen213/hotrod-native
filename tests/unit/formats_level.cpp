// LVL / PKG / Thumbs.db parsers (docs/re/levels.md). Real-data tests skip when the game is absent.
#include <cstring>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"
#include "formats/db.h"
#include "formats/level.h"

using namespace hr::formats;

namespace {

template <class T> void put(std::vector<std::uint8_t>& b, std::size_t off, T v)
{
    if (b.size() < off + sizeof(T)) b.resize(off + sizeof(T));
    std::memcpy(b.data() + off, &v, sizeof(T));
}

// One ledge with one triangle (0,1,2) and one terminal ledgetree node, laid out like IVP does.
std::vector<std::uint8_t> tinySurface()
{
    std::vector<std::uint8_t> b(48 + 32 + 64 + 28, 0);
    const std::uint32_t ledge = 48, tri = ledge + 16, points = 80, node = 144;
    put<std::int32_t>(b, ledge, points - ledge);       // c_point_offset
    put<std::uint32_t>(b, ledge + 8, 0x204);           // compact, size 32
    put<std::uint16_t>(b, ledge + 12, 1);              // n_triangles
    put<std::uint32_t>(b, tri, 5u << 24);              // material 5
    put<std::uint32_t>(b, tri + 4, 0x00010000u | 0);   // start point 0
    put<std::uint32_t>(b, tri + 8, 0x00020000u | 1);
    put<std::uint32_t>(b, tri + 12, 0x00030000u | 2);
    for (int i = 0; i < 3; ++i) put<float>(b, points + 16 * i + 4 * i, 1.f); // unit axes
    put<std::int32_t>(b, node, 0);                     // terminal
    put<std::int32_t>(b, node + 4, static_cast<std::int32_t>(ledge) - static_cast<std::int32_t>(node));
    put<std::uint32_t>(b, 28, static_cast<std::uint32_t>(b.size()) << 8);
    put<std::uint32_t>(b, 32, node);
    return b;
}

struct Game {
    hr::core::Vfs vfs;
    bool ok = false;
    Game()
    {
        auto dir = hr::test::gameDir();
        std::string err;
        ok = dir && hr::core::mountGameVfs(vfs, *dir, {}, err);
    }
    std::optional<level::Level> load(const std::string& path)
    {
        auto d = vfs.read(path);
        if (!d) return std::nullopt;
        std::string err;
        auto lv = level::parse(*d, err);
        EXPECT_TRUE(lv) << path << ": " << err;
        return lv;
    }
};

} // namespace

TEST(FormatsLevel, CompactSurfaceSynthetic)
{
    auto b = tinySurface();
    std::string err;
    auto s = level::parseCompactSurface(b, err);
    ASSERT_TRUE(s) << err;
    ASSERT_EQ(s->triangles.size(), 1u);
    EXPECT_EQ(s->ledgeCount, 1u);
    EXPECT_EQ(s->triangles[0].material, 5u);
    ASSERT_EQ(s->points.size(), 3u);
    EXPECT_EQ(s->points[s->triangles[0].v[1]], glm::vec3(0, 1, 0));
}

TEST(FormatsLevel, CompactSurfaceRejectsCorruption)
{
    std::string err;
    auto b = tinySurface();
    b.pop_back(); // byte_size no longer matches
    EXPECT_FALSE(level::parseCompactSurface(b, err));
    b = tinySurface();
    put<std::uint32_t>(b, 32, 0xFFFFFF); // ledgetree root out of range
    EXPECT_FALSE(level::parseCompactSurface(b, err));
    b = tinySurface();
    put<std::uint32_t>(b, 48 + 16 + 4, 0x7fff); // point index past the data
    EXPECT_FALSE(level::parseCompactSurface(b, err));
}

TEST(FormatsLevel, AllRetailLevelsAndPackagesParse)
{
    Game g;
    if (!g.ok) GTEST_SKIP() << "game data absent";
    int n = 0;
    for (const auto& dir : {"levels", "pkg"})
        for (const auto& f : g.vfs.list(dir, false)) {
            auto lv = g.load(f.path);
            ASSERT_TRUE(lv);
            EXPECT_TRUE(lv->rootClass == std::uint32_t(level::ClassId::LevelEntity) ||
                        lv->rootClass == std::uint32_t(level::ClassId::PackageEntity));
            for (const auto& o : lv->physicsObjects) EXPECT_TRUE(o.surface) << f.path << " " << o.name;
            ++n;
        }
    EXPECT_EQ(n, 12);
}

TEST(FormatsLevel, Track01Layout)
{
    Game g;
    if (!g.ok) GTEST_SKIP() << "game data absent";
    auto lv = g.load("levels/TRACK_01.LVL");
    ASSERT_TRUE(lv);
    const auto t = level::trackInfo(*lv, "TRACK_01");
    ASSERT_TRUE(t.spawn[0] && t.spawn[1] && t.finishLine && t.startCam && t.endCam);
    EXPECT_NEAR(t.spawn[0]->position.x, 0.8292f, 1e-3f);
    EXPECT_NEAR(t.spawn[1]->position.x, -1.1616f, 1e-3f);
    EXPECT_NEAR(t.spawn[0]->position.z, -79.5276f, 1e-3f);
    EXPECT_NEAR(t.raceLength, 157.48f, 0.01f); // 400 m at 2.54 m/unit
    ASSERT_NE(t.finishTrigger, nullptr);
    // Planes are world space; solid leaf (-2) starts exactly at the finish line, Mins/Maxs pad it by 1 unit.
    const glm::vec3 inside{0.f, 1.f, t.finishLine->position.z + 0.01f};
    EXPECT_EQ(t.finishTrigger->pointInfo(inside), -2);
    EXPECT_EQ(t.finishTrigger->pointInfo(inside - glm::vec3(0, 0, 0.02f)), -1);
    EXPECT_EQ(t.finishTrigger->pointInfo(t.spawn[0]->position), -1);
    EXPECT_NEAR(t.finishTrigger->mins.z, t.finishLine->position.z - 1.f, 1e-3f);
    ASSERT_NE(t.skybox, -1);
    EXPECT_EQ(lv->cdTrack, 2u);
    EXPECT_TRUE(lv->fog.present);
    ASSERT_EQ(lv->physicsObjects.size(), 2u);
    // Road collision lies at the spawn height.
    bool under = false;
    const auto tris = level::collisionTriangles(lv->physicsObjects[0]);
    for (std::size_t i = 0; i < tris.size(); i += 3) {
        const glm::vec3 a = tris[i], b = tris[i + 1], c = tris[i + 2];
        const glm::vec3 p = t.spawn[0]->position;
        const glm::vec3 lo = glm::min(a, glm::min(b, c)), hi = glm::max(a, glm::max(b, c));
        if (p.x >= lo.x && p.x <= hi.x && p.z >= lo.z && p.z <= hi.z && std::abs(lo.y - p.y) < 0.1f) under = true;
    }
    EXPECT_TRUE(under);
}

TEST(FormatsLevel, DragStripStartLights)
{
    Game g;
    if (!g.ok) GTEST_SKIP() << "game data absent";
    auto lv = g.load("levels/TRACK_DRAG_01.LVL");
    ASSERT_TRUE(lv);
    const auto t = level::trackInfo(*lv, "TRACK_DRAG_01");
    ASSERT_EQ(t.startLights.size(), 4u);
    EXPECT_EQ(lv->entities[t.startLights[3]].cmxGraphic, "FX_STARTFLARE_GREEN_01.CMX");
    const auto* crowd = lv->findEntity("SND_CROWD_1");
    ASSERT_TRUE(crowd && crowd->sound);
    EXPECT_EQ(crowd->sound->wav, "CROWD_1.WAV");
}

TEST(FormatsLevel, PackageParticles)
{
    Game g;
    if (!g.ok) GTEST_SKIP() << "game data absent";
    auto lv = g.load("pkg/FX_TAILPIPEFLAMESMOKE_PKG_01.PKG");
    ASSERT_TRUE(lv);
    ASSERT_EQ(lv->entities.size(), 3u);
    ASSERT_TRUE(lv->entities[0].particles);
    EXPECT_EQ(lv->entities[0].particles->cmx, "FX_TAILPIPEFLAMESMOKE_01.CMX");
    EXPECT_EQ(lv->entities[0].particles->maxParticles, 120u);
}

TEST(FormatsLevel, ThumbsDb)
{
    Game g;
    if (!g.ok) GTEST_SKIP() << "game data absent";
    auto d = g.vfs.read("menu/RACERS/Thumbs.db");
    ASSERT_TRUE(d);
    std::string err;
    auto t = db::parseThumbsDb(*d, err);
    ASSERT_TRUE(t) << err;
    ASSERT_EQ(t->thumbnails.size(), 144u);
    EXPECT_EQ(t->thumbnails[0].fileName, "racer_location_business.jpg");
    ASSERT_GE(t->thumbnails[0].jpeg.size(), 2u);
    EXPECT_EQ(t->thumbnails[0].jpeg[0], 0xFF);
    EXPECT_EQ(t->thumbnails[0].jpeg[1], 0xD8);
    std::vector<std::uint8_t> bad(d->begin(), d->begin() + 1024);
    EXPECT_FALSE(db::parseThumbsDb(bad, err));
}
