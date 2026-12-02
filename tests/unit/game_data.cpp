// hr_game data loader against tests/data/re/data_keys.json and racers.json (original game data; skipped when absent).
#include <set>
#include <fstream>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"
#include "game/data.h"
#include "physics/stats.h"

using namespace hr;
using nlohmann::json;

namespace {

json fixture(const char* name)
{
    std::ifstream f(std::filesystem::path(HR_TEST_DATA_DIR) / "re" / name);
    return json::parse(f);
}

struct Loaded {
    core::Vfs vfs;
    game::GameData data;
    std::string err;
    bool ok = false;
    Loaded()
    {
        auto dir = test::gameDir();
        if (!dir || !core::mountGameVfs(vfs, *dir, {}, err)) return;
        ok = data.load(vfs, err, core::readGameOptions(*dir, &vfs));
    }
};

Loaded& loaded()
{
    static Loaded l;
    return l;
}

#define REQUIRE_DATA()                                                                                                 \
    auto& L = loaded();                                                                                                \
    if (!test::gameDir()) GTEST_SKIP() << "game data not found";                                                       \
    ASSERT_TRUE(L.ok) << L.err

} // namespace

TEST(GameData, CountsMatchFixture)
{
    REQUIRE_DATA();
    const json k = fixture("data_keys.json");
    EXPECT_EQ(L.data.slots.size(), k["counts"]["slots"].get<std::size_t>());
    EXPECT_EQ(L.data.parts.size(), k["counts"]["parts"].get<std::size_t>());
    EXPECT_EQ(L.data.cars.size(), 24u);
    EXPECT_EQ(L.data.racers.size(), 50u);
    EXPECT_EQ(L.data.tires.size(), 8u);
    EXPECT_EQ(L.data.cars.front().ini, "Car01.ini");
    EXPECT_EQ(L.data.cars[20].ini, "CarB.ini");
    EXPECT_EQ(L.data.cars[23].ini, "CarS.ini");
}

// Every file the exe reads is consumed line for line (code indexes lines by position). data_keys.json also marks
// the Scoops/Chrome lists and P_DecalB/C, P_RimsI "read", but their slot or list lines are commented out
// (BODY_05/BODY_06 in Slots_Body.ini, B_Decal_01/02 in B_Decal.ini, the RimsI line in C_Rims.ini).
TEST(GameData, EveryReadFileFullyConsumed)
{
    REQUIRE_DATA();
    const json k = fixture("data_keys.json");
    const std::set<std::string> unreachable = {"cfg/body/b_chrome.ini",  "cfg/body/b_scoops.ini",  "cfg/body/p_chromea.ini",
                                               "cfg/body/p_scoopsa.ini", "cfg/body/p_scoopsb.ini", "cfg/body/p_scoopsc.ini",
                                               "cfg/body/p_decalb.ini",  "cfg/body/p_decalc.ini",  "cfg/chassis/p_rimsi.ini"};
    int checked = 0, skipped = 0;
    for (const auto& f : k["files"]) {
        if (f["status"] != "read") continue;
        std::string path = f["file"].get<std::string>();
        path = path.substr(0, path.find(" (")); // "game/cfg/gameoptions.ini (installer component configs)"
        path = core::normalisePath(path.substr(path.find('/') + 1)); // drop "rod/" / "game/"
        const auto it = L.data.linesConsumed.find(path);
        if (it == L.data.linesConsumed.end()) {
            EXPECT_TRUE(unreachable.contains(path)) << path;
            ++skipped;
            continue;
        }
        EXPECT_EQ(it->second, f["line_count"].get<std::size_t>()) << path;
        ++checked;
    }
    EXPECT_EQ(skipped, 9);
    EXPECT_EQ(checked, 228);
}

TEST(GameData, SlotTableMatchesFixture)
{
    REQUIRE_DATA();
    const json k = fixture("data_keys.json");
    ASSERT_EQ(L.data.slots.size(), k["slots"].size());
    for (std::size_t i = 0; i < L.data.slots.size(); ++i) {
        const auto& s = L.data.slots[i];
        const auto& e = k["slots"][i];
        EXPECT_EQ(s.id, e["id"].get<std::string>());
        EXPECT_EQ(s.name, e["name"].get<std::string>());
        EXPECT_EQ(s.needed, e["needed"].get<int>()) << s.id;
        EXPECT_EQ(s.ini, e["ini"].get<std::string>());
        EXPECT_EQ(static_cast<int>(s.category), e["cat"].get<int>()) << s.id;
        EXPECT_EQ(s.ui4, std::stoul(e["c4"].get<std::string>(), nullptr, 0));
        EXPECT_EQ(s.ui5, std::stoul(e["c5"].get<std::string>(), nullptr, 0));
        EXPECT_EQ(s.ui6, std::stoul(e["c6"].get<std::string>(), nullptr, 0));
    }
}

TEST(GameData, RacersMatchFixture)
{
    REQUIRE_DATA();
    const json r = fixture("racers.json");
    ASSERT_EQ(L.data.racers.size(), r["racers"].size());
    for (const auto& e : r["racers"]) {
        const auto& x = L.data.racers[e["index"].get<std::size_t>()];
        SCOPED_TRACE(x.ini);
        EXPECT_EQ(x.ini, e["ini"].get<std::string>());
        EXPECT_EQ(x.name, e["name"].get<std::string>());
        EXPECT_EQ(x.classIdx, e["class_idx"].get<int>());
        EXPECT_FLOAT_EQ(x.time, e["time"].get<float>());
        EXPECT_EQ(x.bet, e["bet"].get<int>());
        EXPECT_EQ(x.lowbet, e["lowbet"].get<int>());
        EXPECT_EQ(x.respect, e["respect"].get<int>());
        EXPECT_EQ(x.car, e["car"].get<int>());
        EXPECT_EQ(x.tires, e["tires"].get<int>());
        EXPECT_FLOAT_EQ(x.r, e["r"].get<float>());
        EXPECT_FLOAT_EQ(x.g, e["g"].get<float>());
        EXPECT_FLOAT_EQ(x.b, e["b"].get<float>());
        EXPECT_EQ(x.gloss, e["gloss"].get<int>());
        EXPECT_EQ(x.decal, e["decal"].get<std::string>());
        EXPECT_EQ(x.photo, e["photo"].get<std::string>());
        EXPECT_NEAR(physics::modValue(x.time), e["perf_mod"].get<double>(), 1e-5);
    }
}

TEST(GameData, EconomyPartsAndLotSums)
{
    REQUIRE_DATA();
    const json e = fixture("economy.json");
    for (const auto& p : e["part_examples"]) {
        const int i = L.data.findPart(p["part"].get<std::string>());
        ASSERT_GE(i, 0) << p["part"];
        const auto& d = L.data.parts[static_cast<std::size_t>(i)];
        EXPECT_EQ(d.cost, p["cost"].get<int>());
        EXPECT_EQ(d.acv, p["acv"].get<int>());
        EXPECT_EQ(d.dura, p["max"].get<std::uint32_t>());
    }
    // Lot car price bounds: first part (level 1) of every needed slot, plus the optional bodies.
    auto sumFirst = [&](const json& ids) {
        int s = 0;
        for (const auto& id : ids) {
            const auto& slot = L.data.slots[static_cast<std::size_t>(L.data.findSlot(id.get<std::string>()))];
            s += L.data.parts[static_cast<std::size_t>(slot.parts.front())].acv;
        }
        return s;
    };
    const auto& lot = e["lot_price_level1"];
    EXPECT_EQ(sumFirst(lot["needed_slots"]), lot["sum_acv_needed"].get<int>());
    EXPECT_EQ(sumFirst(lot["optional_body_slots"]), lot["sum_acv_optional_body"].get<int>());
    for (const char* k : {"1", "2", "3", "decal"}) {
        const auto& p = e["paint"][k];
        const auto& d = L.data.parts[static_cast<std::size_t>(L.data.findPart(p["part"].get<std::string>()))];
        EXPECT_EQ(d.cost, p["cost"].get<int>()) << k;
        EXPECT_EQ(static_cast<int>(d.install), p["hours"].get<int>()) << k;
    }
}
