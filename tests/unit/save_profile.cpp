// hr_save against the original file formats: byte-exact round trips of profiles written by HotRod.exe's own code
// (tests/data/save), field offsets from tests/data/re/save_layout.json, SETTINGS/HiScores/ProfileMaster semantics.
#include <cstring>
#include <fstream>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"
#include "game/career.h"
#include "save/hiscores.h"
#include "save/profile_io.h"
#include "save/profile_manager.h"
#include "save/settings_cfg.h"

using namespace hr;
using nlohmann::json;

namespace {

const std::filesystem::path kSaveDir = std::filesystem::path(HR_TEST_DATA_DIR) / "save";

std::vector<std::uint8_t> fixture(const char* name)
{
    auto b = save::readFile(kSaveDir / name);
    EXPECT_TRUE(b) << name;
    return b ? *b : std::vector<std::uint8_t>{};
}

json layout()
{
    std::ifstream f(std::filesystem::path(HR_TEST_DATA_DIR) / "re" / "save_layout.json");
    return json::parse(f);
}

int offsetOf(const json& rec, const std::string& name)
{
    for (const auto& f : rec["fields"])
        if (f["name"] == name) return f["offset"].get<int>();
    ADD_FAILURE() << "no field " << name;
    return 0;
}

template <class T> T at(const std::vector<std::uint8_t>& b, std::size_t off)
{
    T v{};
    std::memcpy(&v, b.data() + off, sizeof v);
    return v;
}

struct GameDataFixture {
    core::Vfs vfs;
    game::GameData data;
    bool ok = false;
    GameDataFixture()
    {
        auto dir = test::gameDir();
        std::string err;
        ok = dir && core::mountGameVfs(vfs, *dir, {}, err) && data.load(vfs, err);
    }
};

GameDataFixture& gameData()
{
    static GameDataFixture g;
    return g;
}

} // namespace

TEST(SaveLayout, RecordSizesMatchFixture)
{
    const json l = layout();
    EXPECT_EQ(l["records"]["ProfileHeader"]["size"], save::kHeaderSize);
    EXPECT_EQ(l["records"]["CarBlock"]["size"], save::kCarBlockSize);
    EXPECT_EQ(l["records"]["PartRecord"]["size"], save::kPartRecordSize);
    EXPECT_EQ(l["records"]["EventRecord"]["size"], save::kEventRecordSize);
}

// Without a catalogue every part keeps def = -1, so nothing collapses: the bytes must come back unchanged.
TEST(SaveProfile, OriginalFilesRoundTripByteForByte)
{
    const game::GameData empty;
    for (const char* name : {"PlayerProfile00.cfg", "PlayerProfile01.cfg"}) {
        const auto bytes = fixture(name);
        game::Profile p;
        std::string err;
        ASSERT_TRUE(save::parseProfile(bytes, empty, p, err)) << name << ": " << err;
        EXPECT_EQ(save::serializeProfile(p), bytes) << name;
    }
}

TEST(SaveProfile, FieldsDecodeAtLayoutOffsets)
{
    const json l = layout();
    const auto& hdr = l["records"]["ProfileHeader"];
    const auto& car = l["records"]["CarBlock"];
    const auto bytes = fixture("PlayerProfile00.cfg");
    game::Profile p;
    std::string err;
    ASSERT_TRUE(save::parseProfile(bytes, game::GameData{}, p, err)) << err;

    EXPECT_EQ(p.name(), std::string(reinterpret_cast<const char*>(bytes.data() + offsetOf(hdr, "playerName"))));
    EXPECT_EQ(p.respectLevel, at<std::int32_t>(bytes, offsetOf(hdr, "respectLevel")));
    EXPECT_EQ(p.money, at<std::int32_t>(bytes, offsetOf(hdr, "money")));
    EXPECT_EQ(p.earnedRespect, at<std::int32_t>(bytes, offsetOf(hdr, "earnedRespect")));
    EXPECT_EQ(p.bestET, at<float>(bytes, offsetOf(hdr, "bestET")));
    EXPECT_EQ(p.racerWins[0], at<std::int32_t>(bytes, offsetOf(hdr, "racerWins")));
    EXPECT_EQ(p.raceWins, at<std::int32_t>(bytes, offsetOf(hdr, "raceWins")));
    EXPECT_EQ(p.raceLosses, at<std::int32_t>(bytes, offsetOf(hdr, "raceLosses")));
    EXPECT_EQ(p.penaltyTier, at<std::int32_t>(bytes, offsetOf(hdr, "penaltyTier")));
    EXPECT_EQ(p.currentCarIndex, at<std::int32_t>(bytes, offsetOf(hdr, "currentCar")));
    EXPECT_EQ(p.hours, at<std::uint32_t>(bytes, offsetOf(hdr, "calendarHours")));
    EXPECT_EQ(p.placeCounts[0], at<std::int32_t>(bytes, offsetOf(hdr, "eventPlaceCounts")));
    EXPECT_EQ(p.lifetimeEarnings, at<std::int32_t>(bytes, offsetOf(hdr, "lifetimeEarnings")));
    EXPECT_EQ(game::getStr(p.coversDir), std::string(reinterpret_cast<const char*>(bytes.data() + offsetOf(hdr, "coversDir"))));
    EXPECT_EQ(p.covers, at<std::int32_t>(bytes, offsetOf(hdr, "magazineCovers")));
    EXPECT_EQ(p.respectMilestone, at<std::uint32_t>(bytes, offsetOf(hdr, "respectMilestone")));

    ASSERT_FALSE(p.cars.empty());
    const std::size_t c0 = save::kHeaderSize + 4;
    const auto& c = p.cars[0];
    EXPECT_EQ(c.gencar, at<std::uint32_t>(bytes, c0 + offsetOf(car, "unknown08")));
    EXPECT_EQ(c.iniStr(), std::string(reinterpret_cast<const char*>(bytes.data() + c0 + offsetOf(car, "carIni"))));
    EXPECT_EQ(c.bestET, at<double>(bytes, c0 + offsetOf(car, "bestET")));
    EXPECT_EQ(c.bestMPH, at<double>(bytes, c0 + offsetOf(car, "bestMPH")));
    EXPECT_EQ(c.rgb[0], at<float>(bytes, c0 + offsetOf(car, "paintRGB")));
    EXPECT_EQ(c.gloss, at<std::uint16_t>(bytes, c0 + offsetOf(car, "paintType")));
    EXPECT_EQ(c.tweak[2], at<double>(bytes, c0 + offsetOf(car, "tweak2")));
    EXPECT_EQ(c.decal, at<std::uint32_t>(bytes, c0 + offsetOf(car, "decalEnabled")));
    EXPECT_EQ(c.baseValue, at<std::int32_t>(bytes, c0 + offsetOf(car, "baseValue")));
    // The planted values from the injection run (docs/re/save.md "Verification").
    EXPECT_EQ(p.name(), "TESTER");
    EXPECT_EQ(c.iniStr(), "CarA.ini");
    EXPECT_EQ(c.bestET, 12.25);
    EXPECT_EQ(c.gloss, 2);
    EXPECT_EQ(p.usedParts.size(), static_cast<std::size_t>(game::kUsedParts));
}

TEST(SaveProfile, TruncatedFileIsRejected)
{
    auto bytes = fixture("PlayerProfile00.cfg");
    bytes.resize(bytes.size() - 1);
    game::Profile p;
    std::string err;
    EXPECT_FALSE(save::parseProfile(bytes, game::GameData{}, p, err));
}

TEST(SaveProfile, WriterPadsPartsGaloreToFifteen)
{
    game::Profile p;
    const auto b = save::serializeProfile(p);
    // header + 3 empty counts + 6 empty lot cars + 15 parts + flags
    EXPECT_EQ(b.size(), save::kHeaderSize + 12 + 6 * (save::kCarBlockSize + 4) + 15 * save::kPartRecordSize + 24 + 60 + 12);
    EXPECT_EQ(std::string(reinterpret_cast<const char*>(b.data() + save::kHeaderSize + 12 + 6 * (save::kCarBlockSize + 4))), "NONE");
}

TEST(SaveProfile, NewCareerRoundTripsThroughFile)
{
    auto& g = gameData();
    if (!g.ok) GTEST_SKIP() << "game data not found";
    game::Rng rng;
    game::Career c(g.data, rng);
    c.newProfile("Round Trip");
    ASSERT_EQ(c.buyLotCar(0, "Rusty"), game::Status::Ok);
    c.enterGarage();
    const auto bytes = save::serializeProfile(c.profile());
    game::Profile back;
    std::string err;
    ASSERT_TRUE(save::parseProfile(bytes, g.data, back, err)) << err;
    EXPECT_EQ(save::serializeProfile(back), bytes);
    EXPECT_EQ(back.cars.size(), 1u);
    EXPECT_EQ(back.money, c.profile().money);
}

TEST(SaveSettings, DefaultsMatchOriginalFile)
{
    const auto file = fixture("SETTINGS.CFG");
    ASSERT_EQ(file.size(), 0x180u);
    const auto b = save::GameOptions::defaults().bytes();
    EXPECT_TRUE(std::equal(b.begin(), b.end(), file.begin()));
}

TEST(SaveSettings, FirstRunWritesDefaultsAndAppliesPreset)
{
    const auto dir = test::tempDir("settings");
    auto o = save::GameOptions::defaults();
    ASSERT_TRUE(o.load(dir / save::kSettingsFile));
    EXPECT_EQ(o.get(5), 0u);
    EXPECT_EQ(o.get(4), 0u);
    EXPECT_EQ(o.get(7), 1u);
    EXPECT_EQ(o.get(9), 0u);
    EXPECT_EQ(o.get(10), 1u);
    EXPECT_EQ(std::filesystem::file_size(dir / save::kSettingsFile), 0x180u); // written with option 5 = 0xff
    o.set(2, 3);
    o.cycle(2);
    EXPECT_EQ(o.get(2), 0u);
    o.cycle(2, true);
    EXPECT_EQ(o.get(2), 3u);
    std::filesystem::remove_all(dir);
}

TEST(SaveHiScores, OriginalRoundTripAndInsertOrder)
{
    const auto file = fixture("HiScores.cfg");
    save::HiScores h;
    ASSERT_TRUE(h.fromBytes(file));
    EXPECT_EQ(h.bytes(), file);

    save::HiScores s;
    s.insert("B", 12.0);
    s.insert("A", 11.0);
    s.insert("C", 12.0); // ties go after
    ASSERT_EQ(s.entries.size(), 3u);
    EXPECT_EQ(s.entries[0].name(), "A");
    EXPECT_EQ(s.entries[1].name(), "B");
    EXPECT_EQ(s.entries[2].name(), "C");
    for (int i = 0; i < 12; ++i) s.insert("Z", 20.0 + i);
    EXPECT_EQ(s.entries.size(), 10u);
}

TEST(SaveMaster, ReadsAndClamps)
{
    save::ProfileManager m(kSaveDir);
    ASSERT_TRUE(m.loadMaster());
    EXPECT_EQ(m.count(), 1);
    EXPECT_EQ(m.currentIndex(), 0);
}

TEST(SaveManager, CreateSaveDeleteShiftsSlots)
{
    auto& g = gameData();
    if (!g.ok) GTEST_SKIP() << "game data not found";
    const auto dir = test::tempDir("profiles");
    save::ProfileManager m(dir);
    game::Rng rng;
    game::Career c(g.data, rng);
    for (const char* n : {"Alpha", "Beta", "Gamma"}) {
        ASSERT_TRUE(m.create(n, c));
        ASSERT_TRUE(m.saveCurrent(c));
    }
    ASSERT_TRUE(m.saveMaster());
    EXPECT_EQ(m.count(), 3);
    EXPECT_TRUE(std::filesystem::is_directory(dir / "covers" / "ALPHA"));
    EXPECT_FALSE(m.differsFromFile(2, c.profile()));
    c.addMoney(1);
    EXPECT_TRUE(m.differsFromFile(2, c.profile()));

    ASSERT_TRUE(m.remove(0, c));
    EXPECT_EQ(m.count(), 2);
    ASSERT_TRUE(m.load(0, c));
    EXPECT_EQ(c.profile().name(), "Beta");
    ASSERT_TRUE(m.load(1, c));
    EXPECT_EQ(c.profile().name(), "Gamma");
    const auto list = m.list(c.profile());
    ASSERT_EQ(list.size(), 2u);
    EXPECT_EQ(list[0].name, "Beta");
    EXPECT_EQ(list[0].money, 5000);

    game::Career d(g.data, rng);
    ASSERT_TRUE(m.create("Alpha", d)); // covers dir "covers\ALPHA" exists -> "_0"
    EXPECT_EQ(game::getStr(d.profile().coversDir), "covers\\ALPHA_0");
    std::filesystem::remove_all(dir);
}

TEST(SaveImport, CopiesOriginalNames)
{
    const auto dir = test::tempDir("import");
    const auto got = save::importOriginalSaves(kSaveDir, dir);
    EXPECT_EQ(got.size(), 5u);
    EXPECT_TRUE(std::filesystem::exists(dir / "PlayerProfile01.cfg"));
    EXPECT_TRUE(save::importOriginalSaves(kSaveDir, dir).empty());
    std::filesystem::remove_all(dir);
}
