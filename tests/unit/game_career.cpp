// hr_game career flows on the original data (skipped when absent): new profile, lot, store, install, races, events.
#include <gtest/gtest.h>

#include "core/paths.h"
#include "core/vfs.h"
#include "core_test_util.h"
#include "game/career.h"
#include "save/profile_io.h"

using namespace hr;
using namespace hr::game;

namespace {

struct Loaded {
    core::Vfs vfs;
    GameData data;
    bool ok = false;
    Loaded()
    {
        auto dir = test::gameDir();
        std::string err;
        ok = dir && core::mountGameVfs(vfs, *dir, {}, err) && data.load(vfs, err);
    }
};

const GameData* data()
{
    static Loaded l;
    return l.ok ? &l.data : nullptr;
}

#define REQUIRE_DATA()                                                                                                 \
    const GameData* D = data();                                                                                        \
    if (!D) GTEST_SKIP() << "game data not found"

} // namespace

TEST(GameCareer, NewProfileIsDeterministicAndValid)
{
    REQUIRE_DATA();
    Rng r1(1), r2(1);
    Career a(*D, r1), b(*D, r2);
    a.newProfile("Tester");
    b.newProfile("Tester");
    EXPECT_EQ(save::serializeProfile(a.profile()), save::serializeProfile(b.profile()));
    EXPECT_EQ(r1.calls(), r2.calls());

    const auto& p = a.profile();
    EXPECT_EQ(p.money, 5000);
    EXPECT_EQ(p.currentCarIndex, -1);
    EXPECT_TRUE(p.cars.empty());
    EXPECT_EQ(p.usedParts.size(), static_cast<std::size_t>(kUsedParts));
    EXPECT_FALSE(p.events.empty());
    EXPECT_EQ(getStr(p.coversDir), "covers\\TESTER");
    for (const auto& c : p.lot) {
        EXPECT_FALSE(D->isSpecialCar(static_cast<int>(c.gencar))) << c.iniStr(); // rerolled while no car is owned
        EXPECT_GE(lotPrice(*D, c), 2530);
        EXPECT_LE(lotPrice(*D, c), 2530 + 149 + 2000);
        EXPECT_TRUE(a.raceable(c)) << c.iniStr();
    }
}

TEST(GameCareer, CheatMoisdne)
{
    REQUIRE_DATA();
    Rng rng;
    Career c(*D, rng);
    c.newProfile("MOISDNE");
    EXPECT_EQ(c.profile().money, 200000);
    EXPECT_EQ(c.profile().earnedRespect, 80);
    EXPECT_EQ(c.profile().cars.size(), D->cars.size() - 2); // CarR/CarS skipped
    EXPECT_EQ(c.profile().cars[0].nameStr(), "Cheat Car A");
}

TEST(GameCareer, CheatUnlocked)
{
    REQUIRE_DATA();
    Rng rng;
    Career c(*D, rng);
    c.newProfile("Unlocked Racer");
    EXPECT_EQ(c.profile().money, 1000000);
    EXPECT_EQ(c.selectableLocations(), 5);
    EXPECT_EQ(c.profile().respectLevel, 4);
    EXPECT_FALSE(c.addRespect(10)); // already at the top map tier
}

TEST(GameCareer, CheatBonusCars)
{
    REQUIRE_DATA();
    // ProfileMenu_CommitName (0x44c400): one strncmp branch per name, one car each.
    for (auto [name, car, ini] : {std::tuple{"SheBeast", "She-mobile", "CarS.ini"}, {"Reptomicus", "Reptomicar", "CarR.ini"},
                                  {"Invader", "Invadester", "CarI.ini"}, {"Brain", "Super Brain", "CarB.ini"}}) {
        Rng rng;
        Career c(*D, rng);
        c.newProfile(name);
        ASSERT_EQ(c.profile().cars.size(), 1u) << name;
        EXPECT_EQ(c.profile().cars[0].nameStr(), car);
        EXPECT_EQ(c.profile().cars[0].iniStr(), ini);
        EXPECT_EQ(c.profile().money, 5000);
    }
}

TEST(GameCareer, BuyInstallSellFlow)
{
    REQUIRE_DATA();
    Rng rng;
    Career c(*D, rng);
    c.newProfile("Flow");
    auto& p = c.profile();
    const int price = lotPrice(*D, p.lot[0]);
    ASSERT_EQ(c.buyLotCar(0, "Rusty"), Status::Ok);
    EXPECT_EQ(p.money, 5000 - price);
    EXPECT_EQ(p.lotSold[0], 1u);
    EXPECT_EQ(c.buyLotCar(0, "Again"), Status::AlreadySold);
    c.enterGarage();
    ASSERT_NE(p.currentCar(), nullptr);

    // New exhaust: costs PART_COST, install costs trunc(PART_INSTALL) hours, old part goes to the shelf.
    const int slot = D->findSlot("CHASSIS_02");
    ASSERT_GE(slot, 0);
    const int def = D->slots[static_cast<std::size_t>(slot)].parts.back();
    const auto& pd = D->parts[static_cast<std::size_t>(def)];
    p.money += 100000;
    const int money = p.money;
    ASSERT_EQ(c.buyPart(def), Status::Ok);
    EXPECT_EQ(p.money, money - pd.cost);
    ASSERT_EQ(p.shelf.size(), 1u);
    const bool hadPart = p.currentCar()->findSlotPart(*D, slot) >= 0;
    const std::uint32_t hours = p.hours;
    ASSERT_EQ(c.installShelfPart(0), Status::Ok);
    EXPECT_EQ(p.hours, hours + static_cast<std::uint32_t>(pd.install));
    EXPECT_EQ(p.currentCar()->hoursWorked, static_cast<std::uint32_t>(pd.install));
    EXPECT_EQ(p.shelf.size(), hadPart ? 1u : 0u);
    const int k = p.currentCar()->findSlotPart(*D, slot);
    ASSERT_GE(k, 0);
    EXPECT_EQ(p.currentCar()->parts[static_cast<std::size_t>(k)].def, def);

    // Selling a full-durability part refunds its cost.
    ASSERT_EQ(c.buyPart(def), Status::Ok);
    const int before = p.money;
    ASSERT_EQ(c.sellShelfPart(static_cast<int>(p.shelf.size()) - 1), Status::Ok);
    EXPECT_EQ(p.money, before + pd.cost);
}

TEST(GameCareer, StreetRaceOutcomes)
{
    REQUIRE_DATA();
    Rng rng;
    Career c(*D, rng);
    c.newProfile("Street");
    ASSERT_EQ(c.buyLotCar(0, "Rusty"), Status::Ok);
    c.enterGarage();
    auto& p = c.profile();

    auto race = [&](Outcome o, int sel) {
        auto screen = c.openRacers(0);
        if (sel == screen.partBetSlot) sel = (sel + 1) % 6;
        const int stake = c.stakeFor(screen.racerIndex(sel));
        const int before = p.money;
        EXPECT_EQ(c.startStreetRace(screen, sel, false), Status::Ok);
        RaceResult r;
        r.outcome = o;
        c.applyRaceResult(r);
        return std::pair{p.money - before, stake};
    };
    const std::uint32_t h = p.hours;
    auto [win, stake] = race(Outcome::Win, 0);
    EXPECT_EQ(win, stake);
    EXPECT_EQ(p.raceWins, 1);
    EXPECT_EQ(p.earnedRespect, 2); // first win against a racer
    EXPECT_GE(p.hours, h + 2);
    auto [lose, stake2] = race(Outcome::Lose, 1);
    EXPECT_EQ(lose, -stake2);
    EXPECT_EQ(p.raceLosses, 1);
    auto [crash, stake3] = race(Outcome::Collision, 2);
    (void)stake3;
    EXPECT_EQ(crash, -90); // penaltyTier is 1 from profile creation
    // Jump start / out of lane (R=4): Race_ProcessResults (0x423160) case 2 rewrites R 4 (and 0, quit) to 2 before the stats screen,
    // so a foul is an ordinary loss: stake lost, losses++, no respect.
    const int wins = p.raceWins, losses = p.raceLosses, respect = p.earnedRespect;
    auto [foul, stake4] = race(Outcome::Foul, 3);
    EXPECT_EQ(foul, -stake4);
    EXPECT_EQ(p.raceLosses, losses + 1);
    EXPECT_EQ(p.raceWins, wins);
    EXPECT_EQ(p.earnedRespect, respect);
    EXPECT_EQ(c.lastStreetDelta(), -stake4);
}

TEST(GameCareer, DragEventPaysPrize)
{
    REQUIRE_DATA();
    Rng rng;
    Career c(*D, rng);
    c.newProfile("Drag");
    ASSERT_EQ(c.buyLotCar(0, "Rusty"), Status::Ok);
    c.enterGarage();
    auto& p = c.profile();
    int ev = -1;
    for (std::size_t i = 0; i < p.events.size(); ++i)
        if (p.events[i].title != 0) {
            ev = static_cast<int>(i);
            break;
        }
    ASSERT_GE(ev, 0);
    int money = p.money;
    ASSERT_EQ(c.registerEvent(ev, 0), Status::Ok);
    EXPECT_EQ(p.money, money - eventTable(0, 0));
    ASSERT_TRUE(c.skipToRaceDay());
    ASSERT_TRUE(c.isRaceDay());
    ev = c.eventIndexForWeek(calendarOf(p.hours).week);
    ASSERT_GE(ev, 0);
    c.startDrag(0);
    RaceResult r;
    r.outcome = Outcome::Win;
    r.playerET = 21.0; // inside the 20-22 s bracket
    while (!c.dragDone()) {
        c.dragOpponent();
        c.applyRaceResult(r);
    }
    money = p.money;
    const std::uint32_t h = p.hours;
    EXPECT_EQ(c.finishDrag(ev), 1);
    EXPECT_EQ(p.money, money + eventTable(0, 1));
    EXPECT_EQ(p.placeCounts[0], 1);
    EXPECT_EQ(p.hours, h + 8);
}

TEST(GameCareer, WearOnlyWhenTimed)
{
    REQUIRE_DATA();
    Rng rng;
    Career c(*D, rng);
    c.newProfile("Wear");
    ASSERT_EQ(c.buyLotCar(0, "Rusty"), Status::Ok);
    c.enterGarage();
    Car& car = *c.profile().currentCar();
    const auto calls = rng.calls();
    for (int i = 0; i < 50; ++i) c.heartbeat(car, i); // car +0x50 (bestET) 100 > 90: never rolls
    EXPECT_EQ(rng.calls(), calls);
    car.bestET = 15;
    c.heartbeat(car, 51.0);
    EXPECT_GT(rng.calls(), calls);
}
