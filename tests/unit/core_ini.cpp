#include <gtest/gtest.h>

#include "core/ini.h"
#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"

using namespace hr::core;

TEST(CoreIni, TabTokenisationMatchesCpTokenizer)
{
    const std::string text = "// header comment\r\n"
                             "//Class\tbaseCost\r\n"
                             "\r\n"
                             "CLASS_A\t15000\t\t17.0\t\t0\r\n"
                             "PART_NAME\tBASIC AM RADIO\t\t// the name\r\n"
                             "BODY_00\t\tA sweet looking PAINT JOB can \r\n"
                             "PART_MISC\r\n"
                             "LONE\tcr\rLAST\tno-newline";
    Tokenizer t(text);
    ASSERT_EQ(t.lineCount(), 6u);
    EXPECT_EQ(t.lines()[0], (Tokenizer::Line{"CLASS_A", "15000", "17.0", "0"}));
    EXPECT_EQ(t.lines()[1], (Tokenizer::Line{"PART_NAME", "BASIC AM RADIO"}));
    EXPECT_EQ(t.token(2, 1), "A sweet looking PAINT JOB can "); // trailing space kept
    EXPECT_EQ(t.tokenCount(3), 1u);
    EXPECT_EQ(t.token(4, 1), "cr");
    EXPECT_EQ(t.token(5, 1), "no-newline");
    EXPECT_EQ(t.intToken(0, 1), 15000);
    EXPECT_FLOAT_EQ(t.floatToken(0, 2), 17.0f);
    EXPECT_EQ(t.token(99, 0), "");
    EXPECT_EQ(t.intToken(1, 1), 0);
    EXPECT_EQ(t.value("class_a", 3), "0");
    EXPECT_FALSE(t.value("PART_MISC"));
}

TEST(CoreIni, SpaceTabLowercaseAndHex)
{
    Tokenizer t("Stock_B\nHub_01 x\tY\nC 0x1aF 0X10 12 0xZZ\n", Tokenizer::kSpaceTab, true);
    ASSERT_EQ(t.lineCount(), 3u);
    EXPECT_EQ(t.token(0, 0), "stock_b");
    EXPECT_EQ(t.lines()[1], (Tokenizer::Line{"hub_01", "x", "y"}));
    EXPECT_EQ(t.hexToken(2, 1), 0x1AFu);
    EXPECT_EQ(t.hexToken(2, 2), 0x10u);
    EXPECT_EQ(t.hexToken(2, 3), 0u);   // no 0x prefix
    EXPECT_EQ(t.hexToken(2, 4), 0u);   // non-hex digits contribute 0
}

TEST(CoreIni, DuplicateKeysKeepFileOrder)
{
    Tokenizer t("BODY_00\t\tline one \nBODY_01\tx\nBODY_00\t\tline two\n");
    const auto all = t.findAll("BODY_00");
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ((*all[1])[1], "line two");
}

TEST(CoreIni, RealConfigFiles)
{
    auto game = hr::test::gameDir();
    if (!game) GTEST_SKIP() << "original game data not found";
    Vfs vfs;
    std::string err;
    ASSERT_TRUE(mountGameVfs(vfs, *game, {}, err)) << err;

    Tokenizer cars(*vfs.readText("cfg/Cars.ini"));
    ASSERT_EQ(cars.lineCount(), 4u);
    EXPECT_EQ(cars.lines()[3], (Tokenizer::Line{"CLASS_D", "39000", "10.0", "90"}));

    auto optsText = readGameOptions(*game, &vfs);
    ASSERT_TRUE(optsText);
    Tokenizer opts(*optsText);
    auto tracks = opts.find("TRACK_NAMES");
    ASSERT_TRUE(tracks);
    EXPECT_EQ(tracks->size(), 6u);
    EXPECT_EQ(opts.value("DATAFILE"), "resource.rod");
    EXPECT_EQ(parseIntToken(*opts.value("CONTROLLER")), -1);

    Tokenizer tires(*vfs.readText("cfg/Tires.ini"), Tokenizer::kSpaceTab, true);
    EXPECT_EQ(tires.token(0, 0), "stock_b");

    // Every shipped ini/cfg tokenises and yields keys without leading delimiters.
    std::size_t files = 0;
    for (const auto& f : vfs.list("")) {
        if (!f.path.ends_with(".ini") && !f.path.ends_with(".cfg")) continue;
        ++files;
        Tokenizer t(*vfs.readText(f.path));
        for (const auto& l : t.lines()) {
            ASSERT_FALSE(l.empty());
            EXPECT_FALSE(l[0].starts_with("//")) << f.path;
            for (const auto& tok : l) EXPECT_EQ(tok.find('\t'), std::string::npos) << f.path;
        }
    }
    EXPECT_GT(files, 200u);
}
