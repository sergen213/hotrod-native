#include <gtest/gtest.h>

#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"

using namespace hr::core;
using hr::test::makeZip;

TEST(CoreVfs, NormalisePath)
{
    EXPECT_EQ(normalisePath("Menu\\MAIN\\MAIN_BACKGROUND.JPG"), "menu/main/main_background.jpg");
    EXPECT_EQ(normalisePath("/cfg//Cars.ini"), "cfg/cars.ini");
    EXPECT_EQ(normalisePath("./cfg/./a/../Cars.INI"), "cfg/cars.ini");
    EXPECT_EQ(normalisePath("cfg/"), "cfg");
    EXPECT_EQ(normalisePath("../../x"), "x");
    EXPECT_EQ(normalisePath(""), "");
}

TEST(CoreVfs, ZipStoredAndDeflate)
{
    const auto dir = hr::test::tempDir("zip");
    const std::string big(100000, 'z');
    hr::test::writeFile(dir / "t.rod", makeZip({{"cfg/", ""},
                                                {"cfg/Cars.ini", "CLASS_A\t15000\r\n", false},
                                                {"menu\\MAIN\\Big.bin", big, true},
                                                {"empty.txt", "", true}}));
    std::string err;
    auto a = openRodArchive(dir / "t.rod", err);
    ASSERT_TRUE(a) << err;
    const auto files = a->list();
    ASSERT_EQ(files.size(), 3u); // directory record not listed
    EXPECT_TRUE(a->contains("CFG\\CARS.INI"));
    auto d = a->read("cfg/cars.ini");
    ASSERT_TRUE(d);
    EXPECT_EQ(std::string(d->begin(), d->end()), "CLASS_A\t15000\r\n");
    auto b = a->read("menu/main/big.bin");
    ASSERT_TRUE(b);
    EXPECT_EQ(b->size(), big.size());
    EXPECT_EQ(std::string(b->begin(), b->end()), big);
    auto e = a->read("empty.txt");
    ASSERT_TRUE(e);
    EXPECT_TRUE(e->empty());
    EXPECT_FALSE(a->read("nope"));

    const auto all = describeRodArchive(*a);
    ASSERT_EQ(all.size(), 4u);
    EXPECT_TRUE(all[0].directory);
    EXPECT_EQ(all[2].method, 8);
    for (const auto& c : verifyRodArchive(*a)) EXPECT_TRUE(c.ok) << c.info.originalPath << c.error;
}

TEST(CoreVfs, ZipCrcMismatchIsRejected)
{
    const auto dir = hr::test::tempDir("zipcrc");
    hr::test::writeFile(dir / "bad.rod", makeZip({{"good.txt", "fine", true},
                                                  {"bad.txt", "payload", true, true},
                                                  {"bad_stored.txt", "payload", false, true}}));
    std::string err;
    auto a = openRodArchive(dir / "bad.rod", err);
    ASSERT_TRUE(a) << err;
    EXPECT_TRUE(a->read("good.txt"));
    EXPECT_FALSE(a->read("bad.txt"));
    EXPECT_FALSE(a->read("bad_stored.txt"));
    int failures = 0;
    for (const auto& c : verifyRodArchive(*a))
        if (!c.ok) {
            ++failures;
            EXPECT_NE(c.error.find("CRC mismatch"), std::string::npos) << c.error;
        }
    EXPECT_EQ(failures, 2);
}

TEST(CoreVfs, ZipGarbageAndTruncation)
{
    const auto dir = hr::test::tempDir("zipbad");
    hr::test::writeFile(dir / "junk.rod", std::string(1000, 'x'));
    std::string err;
    EXPECT_FALSE(openRodArchive(dir / "junk.rod", err));
    EXPECT_FALSE(err.empty());
    auto z = makeZip({{"a.txt", std::string(5000, 'a'), false}});
    z.erase(z.begin() + 100, z.begin() + 4000); // central directory now points past the data
    hr::test::writeFile(dir / "cut.rod", z);
    err.clear();
    auto a = openRodArchive(dir / "cut.rod", err);
    if (a) {
        EXPECT_FALSE(a->read("a.txt"));
    }
    EXPECT_FALSE(openRodArchive(dir / "missing.rod", err));
}

TEST(CoreVfs, PriorityArchiveBeforeLooseFiles)
{
    const auto dir = hr::test::tempDir("prio");
    hr::test::writeFile(dir / "mod/Cfg/Cars.ini", "mod");
    hr::test::writeFile(dir / "game/cfg/cars.ini", "loose");
    hr::test::writeFile(dir / "game/cfg/only_rod.ini", "loose-shadowed");
    hr::test::writeFile(dir / "game/cfg/extra.ini", "loose-extra");
    hr::test::writeFile(dir / "game/resource.rod",
                        makeZip({{"cfg/cars.ini", "rod"}, {"cfg/only_rod.ini", "r"}, {"cfg/sub/deep.ini", "d"}}));
    Vfs vfs;
    std::string err;
    ASSERT_TRUE(mountGameVfs(vfs, dir / "game", {dir / "mod", dir / "does-not-exist"}, err)) << err;
    ASSERT_EQ(vfs.sources().size(), 3u);
    EXPECT_TRUE(isRodArchive(*vfs.sources()[1]));
    EXPECT_EQ(vfs.readText("CFG\\CARS.INI"), "mod");
    EXPECT_EQ(vfs.readText("cfg/only_rod.ini"), "r"); // zip wins over loose files (data.md 1.1)
    EXPECT_EQ(vfs.readText("cfg/extra.ini"), "loose-extra");
    EXPECT_FALSE(vfs.exists("cfg/missing.ini"));

    const auto flat = vfs.list("cfg", false);
    std::vector<std::string> names;
    for (const auto& f : flat) names.push_back(f.path);
    EXPECT_EQ(names, (std::vector<std::string>{"cfg/cars.ini", "cfg/extra.ini", "cfg/only_rod.ini"}));
    EXPECT_EQ(flat[0].source.rfind("dir:", 0), 0u); // mod wins in listing too
    EXPECT_EQ(flat[2].source.rfind("rod:", 0), 0u);
    EXPECT_EQ(vfs.list("CFG/").size(), 4u);
}

TEST(CoreVfs, AddPathSearchDirs)
{
    const auto dir = hr::test::tempDir("addpath");
    hr::test::writeFile(dir / "game/Images/CANDYCOAT_CARA_BODY00.TGA", "disk-tga");
    hr::test::writeFile(dir / "game/cfg/cars/Car01.ini", "car");
    hr::test::writeFile(dir / "game/levels/onlydisk.lvl", "disk-lvl");
    hr::test::writeFile(dir / "game/resource.rod", makeZip({{"cfg/Specularity.ini", "spec"},
                                                            {"sounds/x.wav", "snd"},
                                                            {"levels/x.wav", "wrong-order"},
                                                            {"images/onlydisk.lvl", "rod-wins"}}));
    Vfs vfs;
    std::string err;
    ASSERT_TRUE(mountGameVfs(vfs, dir / "game", {}, err)) << err;
    EXPECT_EQ(vfs.searchPaths(), originalSearchPaths());
    EXPECT_EQ(vfs.readText("Specularity.ini"), "spec");     // bare name -> cfg/
    EXPECT_EQ(vfs.readText("cfg/Specularity.ini"), "spec"); // explicit path
    EXPECT_EQ(vfs.readText("x.wav"), "snd");                // sounds before levels
    EXPECT_EQ(vfs.readText("candycoat_cara_body00.tga"), "disk-tga"); // bare -> Images/ on disk
    EXPECT_EQ(vfs.readText("images\\CandyCoat_CarA_Body00.tga"), "disk-tga");
    EXPECT_EQ(vfs.readText("onlydisk.lvl"), "rod-wins"); // every zip candidate before any disk candidate
    auto loc = vfs.locate("x.wav");
    ASSERT_TRUE(loc);
    EXPECT_EQ(loc->path, "sounds/x.wav");
    EXPECT_FALSE(vfs.exists("cars/missing.ini"));
}

TEST(CoreVfs, RealResourceRod)
{
    auto game = hr::test::gameDir();
    if (!game) GTEST_SKIP() << "original game data not found";
    std::string err;
    auto rod = openRodArchive(*findChildNoCase(*game, "resource.rod"), err);
    ASSERT_TRUE(rod) << err;
    EXPECT_EQ(describeRodArchive(*rod).size(), kRetailRodEntries);
    auto bg = rod->read("menu\\main\\main_background.jpg");
    ASSERT_TRUE(bg);
    EXPECT_EQ(bg->size(), 295139u);
    const auto report = validateGameDir(*game);
    EXPECT_TRUE(report.ok) << report.text();
    for (const auto& w : report.warnings) EXPECT_EQ(w.find("missing"), std::string::npos) << w; // real install layout
    Vfs vfs;
    ASSERT_TRUE(mountGameVfs(vfs, *game, {}, err)) << err;
    auto loc = vfs.locate("CANDYCOAT_CARA_BODY00.TGA"); // referenced bare, lives in Images/ on disk
    ASSERT_TRUE(loc);
    EXPECT_FALSE(isRodArchive(*loc->source));
    EXPECT_TRUE(vfs.exists("Specularity.ini"));
}
