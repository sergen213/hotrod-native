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
int usedPartPrice(const PartDef& p);                       // Part_GetUsedPrice (0x45e080)
int partSellValue(const PartDef& p, std::uint32_t cur);    // Part_GetSellValue (0x45dfd0)
int installedPartValue(const PartDef& p, std::uint32_t cur); // Part_GetInstalledValue (0x45e0c0)
int carValue(const GameData& d, const Car& c);             // Car_GetValue (0x406c00) (garage sell)
int lotPrice(const GameData& d, const Car& c);             // Car_GetLotPrice (0x406c40)
int eventTable(int bracket, int col);                      // Career_GetBracketFeePrize (0x463d00): col 0 fee, 1..3 prize
const char* eventTitle(int idx);                           // Career_GetEventTitle (0x463b90)
const char* bracketLabel(int bracket);                     // Calendar_DrawStatics (0x433360)
const char* handlingLabel(double r);                       // cpCarStats::getHandlingLabel (0x406920)
int respectLevelFor(int total);                            // Profile_UpdateRespectLevel (0x4605c0) thresholds
int dragPlacement(int cur, const std::array<int, 4>& won); // Career_GetDragPlacement (0x4193f0)
bool qualifies(int bracket, double et);                    // drag qualify window (race.md §9): min <= et <= max

struct Calendar {
    std::uint32_t week = 0, day = 0, hour = 0;
};
Calendar calendarOf(std::uint32_t hours); // Calendar_SplitHours (0x462000)

enum class RaceType : int { None = 0, TestTrack = 1, Street = 2, Multiplayer = 3, Showroom = 4, QuickRace = 5, DragQualify = 6, DragStage = 7 };
// Result state of the race (cpHarleyGame +0x32c, race.md §6).
enum class Outcome : int { None = 0, Win = 1, Lose = 2, Collision = 3, Foul = 4, Breakdown = 5 };

// What the race module reports back to the career.
struct RaceResult {
    Outcome outcome = Outcome::None;
    double playerET = 0; // seconds from green (0 = DNF)
    double oppET = 0;
    double topSpeed = 0; // displayed "mph"
};

// Randomised car built by Race_BuildRandomCar (0x418a40) (quick race / drag opponents).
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
    float mod = 0;         // all seven perf modifiers = opponentModifier(time) (Race_SetCarRecordTimeAndMods (0x418fb0))
};

struct QuickRaceSetup {
    int location = 0; // 0..5 (race.md §2)
    float time = 0;   // 12.5..16.5
    RandomCar player, opponent;
};

// Street racers screen (RacersScreen_Ctor (0x453b70) + RacersScreen_BuildRacerList (0x454030)).
struct RacersScreen {
    int location = 0;
    int unknown394 = 0;            // rand()%10, use UNKNOWN
    std::array<int, 6> slots{};    // racer slot 0..9 within the location
    int partBetSlot = -1;          // which of the 6 offers a part
    Part partBet;                  // Parts_PickJunkPart (0x45cfb0)(2*stake)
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
    void newProfile(std::string_view name); // Profile_Create (0x45e530) + ProfileMenu_CommitName (0x44c400) (money 5000, cheat names)
    void afterLoad();                       // Profile_Load (0x45e970) tail: penaltyTier clamp
    void constructCar(Car& c);              // cpCarStats::cpCarStats (0x405f70) incl. cpCarStats::resetStats (0x406070) (4 rands)
    void resetCarStats(Car& c);             // cpCarStats::resetStats (0x406070)
    void buildRandomParts(Car& c, int level); // Car_BuildRandomParts (0x407cc0)
    void addPart(Car& c, const Part& part); // Car_AddPart (0x407190) (replaces the part in the same slot)

    // ---- calendar ----
    void advanceTime(std::uint32_t hours);  // Career_AdvanceClock (0x4628c0)
    void weeklyRefresh();                   // Career_WeeklyRefresh (0x462930)
    void generateEvent();                   // Career_GenerateEvent (0x4623a0)
    void pruneEvents();                     // Career_PruneEvents (0x462680)
    bool skipToRaceDay();                   // Career_SkipToRaceDay (0x435030)
    bool isRaceDay() const;                 // Career_IsRaceDay (0x463df0)
    int eventIndexForWeek(std::uint32_t week) const; // Career_FindEventForWeek (0x4620f0)
    bool tourWeek() const { return calendarOf(p_.hours).week % 48 == 20; }

    // ---- money / respect ----
    void addMoney(int delta);               // Profile_AddMoney (0x463e70)
    bool addRespect(int add);               // Profile_AddRespect (0x463e90) (true when the map tier rose)
    int updateRespectLevel();               // Profile_UpdateRespectLevel (0x4605c0)
    int selectableLocations() const { return static_cast<int>(p_.respectMilestone) + 1; }

    // ---- shops / garage ----
    Status buyPart(int def);                 // parts store, new (Career_BuyPart (0x460f40))
    Status buyUsedPart(int index);           // Parts Galore (Shopper_OnClickPartsGalore (0x44ed90) + Career_BuyPart (0x460f40))
    Status sellShelfPart(int index);         // Garage_SellShelfPart (0x43ed20)
    Status installShelfPart(int index);      // Garage_InstallOrUninstallPart (0x43e5a0)
    Status uninstallSlot(int slot);          // garage remove (Garage_InstallOrUninstallPart (0x43e5a0) rows >= 14)
    Status buyLotCar(int index, std::string_view name); // Shopper_OnClickCarLot (0x44d9f0) / Career_BuyLotCar (0x4609d0)
    Status sellCurrentCar();                 // Career_SellCurrentCar (0x460c40)
    void loseCurrentCar();                   // Career_LoseCurrentCar (0x460de0) (pink slip)
    void nextCar();                          // Career_NextCar (0x4639f0)
    void prevCar();                          // Career_PrevCar (0x463a60)
    void enterGarage();                      // Career_CollectPartIcons (0x461e60) side effect: index < 0 -> 0
    bool raceable(const Car& c) const;       // cpCarStats::isRaceable (0x406130)
    // Paint shop PaintShop_Buy (0x448870): gloss 1..3, optional decal; colour from the UI's HSV conversion (Paint_HsvToRgb (0x4484c0)).
    Status paintCar(int gloss, bool decal, std::string_view decalName, std::array<float, 3> rgb);

    // ---- drag events ----
    Status registerEvent(int eventIndex, int bracket); // Shopper_RegisterEvent (0x450250) (brackets 0..3) / Shopper_OnHoverTourRegister (0x451160) (tour = 4)
    void startDrag(int bracket);                     // cpGameStats::startDrag (0x4184e0) (2 discarded rands)
    RandomCar dragOpponent();                        // cpGameStats::buildDragOpponent (0x418670) for the current stage
    void applyDragResult(const RaceResult& r);       // Race_ProcessResults (0x423160) stage bookkeeping
    bool dragDone() const { return drag_.cur >= 4; }
    int dragPlace() const { return dragPlacement(drag_.cur, drag_.won); }
    int finishDrag(int eventIndex);                  // DragMenu_UpdateEventAndPayout (0x4397c0) + Career_AdvanceTime8hToGarage (0x43a980): place, prize, +8 h
    int dragStage() const { return drag_.cur; }
    std::array<double, 4> dragTargets() const { return drag_.target; }
    const std::array<int, 4>& dragWon() const { return drag_.won; } // [0] = qualified, [1..3] = stages won
    const std::array<double, 4>& dragTimes() const { return drag_.et; }
    int dragBracket() const { return drag_.bracket; }

    // ---- street racing ----
    RacersScreen openRacers(int location);           // RacersScreen_Ctor (0x453b70) + RacersScreen_BuildRacerList (0x454030)
    int stakeFor(int racer) const;                   // counter > 9 ? LOWBET : BET
    // RacersScreen_StartRace (0x4550c0) + LastMinute_StartRace (0x440280): stake (unless pink slip), part bet, +2 h.
    Status startStreetRace(const RacersScreen& screen, int sel, bool pinkSlip);
    void applyStreetResult(const RaceResult& r);     // Career_ApplyStreetRaceResult (0x453130)
    int lastStreetDelta() const { return street_.delta; }

    // ---- race-time helpers used by the race module ----
    QuickRaceSetup quickRace();                       // MainMenu_QuickRace (0x440a60)
    RandomCar randomCar(float time);                  // Race_BuildRandomCar (0x418a40) + Race_SetCarRecordTimeAndMods (0x418fb0)
    bool wearTick(Car& c);                            // cpCarStats::heartBeat (0x408850) body, once per elapsed second; true = broke
    bool heartbeat(Car& c, double now);               // cpCarStats::heartBeat (0x408850) incl. 1 s accumulator
    void recordCarTime(Car& c, double et);            // Car_RecordBestET (0x408020)
    void recordCarMph(Car& c, double mph);            // Car_RecordBestMph (0x4080d0)
    bool recordProfileTime(float et);                 // Profile_RecordBestET (0x460130)
    bool awardCover();                                // Race_UpdateScene (0x41cca0): covers < 10 -> ++
    // Applies a result to the active race context (street, drag stage, quick race) incl. best times.
    void applyRaceResult(const RaceResult& r);
    RaceType raceType() const { return raceType_; }

private:
    int junkPartPick(int limit, Part& out);           // Parts_PickJunkPart (0x45cfb0)
    int pickSlot(Category cat);                       // Parts_PickSlot (0x45ab80)
    int pickPart(int slot, int level);                // Parts_PickPart (0x45ce00)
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
