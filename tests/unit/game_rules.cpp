// hr_game pure rules against tests/data/re/{economy,game,race_rules}.json (no game data needed).
#include <fstream>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "game/career.h"

using namespace hr::game;
using nlohmann::json;

namespace {

json fixture(const char* name)
{
    std::ifstream f(std::filesystem::path(HR_TEST_DATA_DIR) / "re" / name);
    return json::parse(f);
}

} // namespace

TEST(GameRng, MsvcCheckpoints)
{
    const json r = fixture("race_rules.json")["rng"];
    Rng rng; // seed 1
    for (const auto& v : r["check_points"]["seed_1_first_three"]) EXPECT_EQ(rng.rand(), v.get<int>());
    EXPECT_EQ(rng.calls(), 3u);
}

TEST(GameEconomy, PartFormulas)
{
    for (const auto& p : fixture("economy.json")["part_examples"]) {
        PartDef d;
        d.cost = p["cost"];
        d.acv = p["acv"];
        d.dura = p["max"];
        const auto cur = p["cur"].get<std::uint32_t>();
        SCOPED_TRACE(p["part"].get<std::string>());
        EXPECT_EQ(newPartPrice(d), p["new_price"].get<int>());
        EXPECT_EQ(usedPartPrice(d), p["used_price"].get<int>());
        EXPECT_EQ(partSellValue(d, cur), p["sell_value"].get<int>());
        EXPECT_EQ(installedPartValue(d, cur), p["installed_value"].get<int>());
    }
}

TEST(GameEconomy, EventTableLabelsAndHandling)
{
    const json e = fixture("economy.json");
    const auto& t = e["event_table"];
    for (int b = 0; b < 5; ++b) {
        for (int c = 0; c < 4; ++c) EXPECT_EQ(eventTable(b, c), t["rows"][b][c].get<int>());
        EXPECT_STREQ(bracketLabel(b), t["bracket_labels"][b].get<std::string>().c_str());
    }
    for (const auto& h : e["handling_label"]) EXPECT_STREQ(handlingLabel(h[0].get<double>() + 1e-6), h[1].get<std::string>().c_str());
    EXPECT_STREQ(handlingLabel(0.0), "Poor");
    const auto lt = e["respect"]["level_thresholds_lt"];
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(respectLevelFor(lt[i].get<int>() - 1), i);
        EXPECT_EQ(respectLevelFor(lt[i].get<int>()), i + 1);
    }
}

TEST(GameCalendar, DayOfHourTitlesAndExamples)
{
    const json g = fixture("game.json");
    for (std::uint32_t h = 0; h < 36; ++h) EXPECT_EQ(calendarOf(h + 36 * 5).day, g["day_of_hour"][h].get<std::uint32_t>()) << h;
    for (const auto& w : g["worked_examples"]) {
        const Calendar c = calendarOf(w["hours"]);
        EXPECT_EQ(c.week, w["week"].get<std::uint32_t>());
        EXPECT_EQ(c.day, w["day"].get<std::uint32_t>());
        EXPECT_EQ(c.hour, w["hour"].get<std::uint32_t>());
    }
    for (int i = 0; i < 14; ++i) EXPECT_STREQ(eventTitle(i), g["event_titles"][i].get<std::string>().c_str());
}

TEST(GameRace, PlacementAndQualify)
{
    const json r = fixture("race_rules.json");
    for (const auto& c : r["drag_placement"]["cases"]) {
        if (!c.value("qualified", true)) { // stage 0 (qualifying not run) is 1st before the qualified check
            EXPECT_EQ(dragPlacement(c["cur"].get<int>(), {}), c["place"].get<int>()) << c.dump();
            continue;
        }
        std::array<int, 4> won{1, 0, 0, 0}; // [0] = qualified
        won[1] = c.value("s1", false);
        won[2] = c.value("s2", false);
        won[3] = c.value("s3", false);
        EXPECT_EQ(dragPlacement(c["cur"].get<int>(), won), c["place"].get<int>()) << c.dump();
    }
    for (const auto& b : r["qualify_brackets"]["brackets"]) {
        const int i = b["index"];
        const double lo = b["min"], hi = b["max"];
        EXPECT_TRUE(qualifies(i, hi));
        EXPECT_FALSE(qualifies(i, hi + 0.01));
        if (lo > 0) {
            EXPECT_TRUE(qualifies(i, lo));
            EXPECT_FALSE(qualifies(i, lo - 0.01));
        }
    }
}

TEST(GameRace, DragTargetsAndOpponentTimes)
{
    const json r = fixture("race_rules.json");
    GameData empty;
    Rng rng;
    Career c(empty, rng);
    for (int b = 0; b < 5; ++b) {
        c.startDrag(b);
        const auto t = c.dragTargets(); // [1..3] = stages; qualify reuses stage 1 (dragOpponent)
        for (int s = 0; s < 3; ++s) EXPECT_FLOAT_EQ(static_cast<float>(t[static_cast<std::size_t>(s + 1)]), r["drag_targets"]["rows"][b][s].get<float>());
    }
}

// Event generation (Career_GenerateEvent (0x4623a0)): gap rand()%3+1, title rand()%13+1, tour inserted 7 weeks after weeks 13/19 mod 48.
TEST(GameCalendar, EventGeneration)
{
    GameData empty;
    Rng rng(7), ref(7);
    Career c(empty, rng);
    c.generateEvent();
    ASSERT_EQ(c.profile().events.size(), 1u);
    const int gap = ref.rand() % 3 + 1;
    const int title = ref.rand() % 13 + 1;
    EXPECT_EQ(c.profile().events[0].week, static_cast<std::uint32_t>(gap));
    EXPECT_EQ(c.profile().events[0].title, title);

    Career d(empty, rng);
    d.profile().hours = 36 * 10; // the generator only looks 10 weeks ahead
    d.profile().events.push_back(Event{});
    d.profile().events.back().week = 13;
    d.profile().events.back().title = 3;
    d.generateEvent();
    ASSERT_EQ(d.profile().events.size(), 2u);
    EXPECT_EQ(d.profile().events[1].week, 20u);
    EXPECT_EQ(d.profile().events[1].title, 0);
}
