// Headless, deterministic career model reproducing HotRod.exe rules (docs/re/{game,economy,race}.md).
// Every rand() call goes through the injected Rng in the original order.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "game/data.h"
#include "game/profile.h"
#include "game/rng.h"

namespace hr::game {

// ---- economy formulas (economy.md) ----
int newPartPrice(const PartDef& p);                        // cost
int usedPartPrice(const PartDef& p);                       // FUN_0045e080
int partSellValue(const PartDef& p, std::uint32_t cur);    // FUN_0045dfd0
int installedPartValue(const PartDef& p, std::uint32_t cur); // FUN_0045e0c0
int carValue(const GameData& d, const Car& c);             // FUN_00406c00 (garage sell)
int lotPrice(const GameData& d, const Car& c);             // FUN_00406c40
int eventTable(int bracket, int col);                      // FUN_00463d00: col 0 fee, 1..3 prize
const char* eventTitle(int idx);                           // FUN_00463b90
const char* bracketLabel(int bracket);                     // FUN_00433350
const char* handlingLabel(double r);                       // FUN_00406920
int respectLevelFor(int total);                            // FUN_004605c0 thresholds
int dragPlacement(int cur, const std::array<int, 4>& won); // FUN_004193f0
bool qualifies(int bracket, double et);                    // drag qualify window (race.md §9): min <= et <= max

struct Calendar {
    std::uint32_t week = 0, day = 0, hour = 0;
};
Calendar calendarOf(std::uint32_t hours); // FUN_00462000

enum class RaceType : int { None = 0, TestTrack = 1, Street = 2, Multiplayer = 3, Showroom = 4, QuickRace = 5, DragQualify = 6, DragStage = 7 };
// Result state race+0x32c (race.md §6).
enum class Outcome : int { None = 0, Win = 1, Lose = 2, Collision = 3, Foul = 4, Breakdown = 5 };

// What the race module reports back to the career.
struct RaceResult {
    Outcome outcome = Outcome::None;
    double playerET = 0; // seconds from green (0 = DNF)
    double oppET = 0;
    double topSpeed = 0; // displayed "mph"
};

// Randomised car built by FUN_00418a40 (quick race / drag opponents).
struct RandomCar {
    float time = 0;        // target ET
    int gencar = 0;
    std::string ini;
    int tires = 0;         // Tires.ini index
    std::array<float, 3> rgb{};
    std::uint16_t gloss = 0;
    int decal = 0;
    std::string decalName = "NONE";
    int nitro = 0;         // nitro level
    float mod = 0;         // all seven perf modifiers = opponentModifier(time) (FUN_00418fb0)
};

struct QuickRaceSetup {
    int location = 0; // 0..5 (race.md §2)
    float time = 0;   // 12.5..16.5
    RandomCar player, opponent;
};

// Street racers screen (FUN_00453b70 + FUN_00454030).
struct RacersScreen {
    int location = 0;
    int unknown394 = 0;            // rand()%10, use UNKNOWN
    std::array<int, 6> slots{};    // racer slot 0..9 within the location
    int partBetSlot = -1;          // which of the 6 offers a part
    Part partBet;                  // FUN_0045cfb0(2*stake)
    int racerIndex(int sel) const { return location * 10 + slots[static_cast<std::size_t>(sel)]; }
};

enum class Status { Ok, NoMoney, NoCar, BadIndex, AlreadySold, NotAllowed, NeedCustomPaint, NoEvent };
const char* statusName(Status s);

class Career {
public:
    Career(const GameData& data, Rng& rng) : d_(data), rng_(rng) {}

    const GameData& data() const { return d_; }
    Rng& rng() { return rng_; }
    Profile& profile() { return p_; }
    const Profile& profile() const { return p_; }

    // ---- profile ----
    void newProfile(std::string_view name); // FUN_0045e530 + FUN_0044c400 (money 5000, cheat names)
    void afterLoad();                       // FUN_0045e970 tail: penaltyTier clamp
    void constructCar(Car& c);              // FUN_00405f70 incl. FUN_00406070 (4 rands)
    void resetCarStats(Car& c);             // FUN_00406070
    void buildRandomParts(Car& c, int level); // FUN_00407cc0
    void addPart(Car& c, const Part& part); // FUN_00407190 (replaces the part in the same slot)

    // ---- calendar ----
    void advanceTime(std::uint32_t hours);  // FUN_004628c0
    void weeklyRefresh();                   // FUN_00462930
    void generateEvent();                   // FUN_004623a0
    void pruneEvents();                     // FUN_00462680
    bool skipToRaceDay();                   // FUN_00435030
    bool isRaceDay() const;                 // FUN_00463df0
    int eventIndexForWeek(std::uint32_t week) const; // FUN_004620f0
    bool tourWeek() const { return calendarOf(p_.hours).week % 48 == 20; }

    // ---- money / respect ----
    void addMoney(int delta);               // FUN_00463e70
    bool addRespect(int add);               // FUN_00463e90 (true when the map tier rose)
    int updateRespectLevel();               // FUN_004605c0
    int selectableLocations() const { return static_cast<int>(p_.respectMilestone) + 1; }

    // ---- shops / garage ----
    Status buyPart(int def);                 // parts store, new (FUN_00460f40)
    Status buyUsedPart(int index);           // Parts Galore (FUN_0044ed90 + FUN_00460f40)
    Status sellShelfPart(int index);         // FUN_0043ed20
    Status installShelfPart(int index);      // FUN_0043e5a0
    Status uninstallSlot(int slot);          // garage remove (FUN_0043e5a0 rows >= 14)
    Status buyLotCar(int index, std::string_view name); // FUN_0044d9f0 / FUN_004609d0
    Status sellCurrentCar();                 // FUN_00460c40
    void loseCurrentCar();                   // FUN_00460de0 (pink slip)
    void nextCar();                          // FUN_004639f0
    void prevCar();                          // FUN_00463a60
    void enterGarage();                      // FUN_00461e60 side effect: index < 0 -> 0
    bool raceable(const Car& c) const;       // FUN_00406130
    // Paint shop FUN_00448870: gloss 1..3, optional decal; colour from the UI's HSV conversion (FUN_004484c0).
    Status paintCar(int gloss, bool decal, std::string_view decalName, std::array<float, 3> rgb);

    // ---- drag events ----
    Status registerEvent(int eventIndex, int bracket); // FUN_00450250 (brackets 0..3) / FUN_00451160 (tour = 4)
    void startDrag(int bracket);                     // FUN_004184e0 (2 discarded rands)
    RandomCar dragOpponent();                        // FUN_00418670 for the current stage
    void applyDragResult(const RaceResult& r);       // FUN_00423160 stage bookkeeping
    bool dragDone() const { return drag_.cur >= 4; }
    int dragPlace() const { return dragPlacement(drag_.cur, drag_.won); }
    int finishDrag(int eventIndex);                  // FUN_004397c0 + FUN_0043a980: place, prize, +8 h
    int dragStage() const { return drag_.cur; }
    std::array<double, 4> dragTargets() const { return drag_.target; }
    const std::array<int, 4>& dragWon() const { return drag_.won; } // [0] = qualified, [1..3] = stages won
    const std::array<double, 4>& dragTimes() const { return drag_.et; }
    int dragBracket() const { return drag_.bracket; }

    // ---- street racing ----
    RacersScreen openRacers(int location);           // FUN_00453b70 + FUN_00454030
    int stakeFor(int racer) const;                   // counter > 9 ? LOWBET : BET
    // FUN_004550c0 + FUN_00440280: stake (unless pink slip), part bet, +2 h.
    Status startStreetRace(const RacersScreen& screen, int sel, bool pinkSlip);
    void applyStreetResult(const RaceResult& r);     // FUN_00453130
    int lastStreetDelta() const { return street_.delta; }

    // ---- race-time helpers used by the race module ----
    QuickRaceSetup quickRace();                       // FUN_00440a60
    RandomCar randomCar(float time);                  // FUN_00418a40 + FUN_00418fb0
    bool wearTick(Car& c);                            // FUN_00408850 body, once per elapsed second; true = broke
    bool heartbeat(Car& c, double now);               // FUN_00408850 incl. 1 s accumulator
    void recordCarTime(Car& c, double et);            // FUN_00408020
    void recordCarMph(Car& c, double mph);            // FUN_004080d0
    bool recordProfileTime(float et);                 // FUN_00460130
    bool awardCover();                                // FUN_0041cca0: covers < 10 -> ++
    // Applies a result to the active race context (street, drag stage, quick race) incl. best times.
    void applyRaceResult(const RaceResult& r);
    RaceType raceType() const { return raceType_; }

private:
    int junkPartPick(int limit, Part& out);           // FUN_0045cfb0
    int pickSlot(Category cat);                       // FUN_0045ab80
    int pickPart(int slot, int level);                // FUN_0045ce00
    void shelfPush(const Part& p) { p_.shelf.push_back(p); }

    const GameData& d_;
    Rng& rng_;
    Profile p_;
    RaceType raceType_ = RaceType::None;

    struct Drag {
        int bracket = 0, cur = 0;
        std::array<int, 4> won{};
        std::array<double, 4> et{}, target{};
    } drag_;
    struct Street {
        int racer = -1, stake = 0, delta = 0;
        bool pinkSlip = false, partBetActive = false;
        Part wagered;
    } street_;
};

} // namespace hr::game
