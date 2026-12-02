// Player profile model (gPlayerProfile g_Profile 0x4a0c30, docs/re/save.md). Field order/size mirror the on-disk records so
// hr_save can round-trip original PlayerProfileNN.cfg files byte for byte (fixed char buffers and pads are kept raw).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hr::game {

class GameData;
struct PartDef;

template <std::size_t N> using CharBuf = std::array<char, N>;

// strncpy(dst, src, N): copies up to N chars and zero-fills the rest (no terminator when src has >= N chars).
template <std::size_t N> void setStr(CharBuf<N>& dst, std::string_view src)
{
    std::size_t i = 0;
    for (; i < N && i < src.size() && src[i] != '\0'; ++i) dst[i] = src[i];
    for (; i < N; ++i) dst[i] = '\0';
}
template <std::size_t N> std::string getStr(const CharBuf<N>& b)
{
    std::size_t n = 0;
    while (n < N && b[n] != '\0') ++n;
    return std::string(b.data(), n);
}

// Part instance (0xf0-byte object; persisted as PartRecord 0x5c).
struct Part {
    int def = -1;          // GameData::parts index; -1 = default part "NONE" / unknown ID
    CharBuf<80> id{};      // raw partId bytes (tail after NUL kept for byte-exact round trips)
    std::uint32_t cur = 0; // current durability (+0x3c)
    std::array<std::uint8_t, 8> unknown68{}; // part +0x68..+0x6f, copied only (UNKNOWN)

    std::string idStr() const { return getStr(id); }
    const PartDef* info(const GameData& d) const;
    static Part make(const GameData& d, int def); // catalogue copy, cur = max
};

// Car object (cpCarStats 0x160 bytes; persisted as CarBlock 0x130 + parts).
struct Car {
    std::uint32_t gencar = 0;   // +0x08 (save.md "unknown08"): gGenCarInfo index written by the lot refresh Career_WeeklyRefresh (0x462930)
    CharBuf<40> ini{};          // +0x0c car ini name ("Car01.ini")
    CharBuf<20> name{};         // +0x34 player-given name
    std::uint32_t hoursWorked = 0; // +0x48 (save.md "unknown48"): += trunc(PART_INSTALL) per garage install (Garage_InstallOrUninstallPart (0x43e5a0))
    std::uint32_t unknown4c = 0;
    double bestET = 0;          // +0x50, min kept by Car_RecordBestET (0x408020); wear runs only when <= 90
    double bestMPH = 0;         // +0x58
    std::array<float, 3> rgb{}; // +0x60
    std::uint16_t gloss = 0;    // +0x6c paint type 0..3
    std::array<std::uint8_t, 2> pad6e{};
    std::uint32_t keepTweaks = 0; // +0x70
    std::array<std::uint8_t, 4> pad74{};
    std::array<double, 3> tweak{}; // +0x78 tire pressure, +0x80 fuel mixture, +0x88 shocks
    std::uint32_t decal = 0;       // +0x90
    CharBuf<160> decalName{};      // +0x94
    std::int32_t baseValue = 0;    // +0x134
    std::vector<Part> parts;       // installed parts (+0x140 vector)

    // Not persisted: heartbeat state (+0x150 last time, +0x158 accumulator).
    double wearLastTime = 0, wearAcc = 0;

    Car(); // cpCarStats::cpCarStats (0x405f70) without the cpCarStats::resetStats (0x406070) rand calls (see Career::constructCar)
    std::string nameStr() const { return getStr(name); }
    std::string iniStr() const { return getStr(ini); }

    int findSlotPart(const GameData& d, int slot) const; // index into parts, -1 if none (Car_FindSlotPart (0x407040))
    void addPart(const GameData& d, const Part& part);   // Car_AddPart (0x407190): replaces the part in the same slot
};

// Event record (0x1c bytes).
struct Event {
    std::uint32_t week = 0;
    std::uint16_t title = 0; // 0 = Hot Rod Tour, 1..13
    std::array<std::uint8_t, 2> pad06{};
    std::uint32_t unknown08 = 100;
    std::uint32_t registered = 0;
    std::uint32_t unknown10 = 0;
    std::uint32_t bracket = 0;
    std::uint16_t place = 0;
    std::array<std::uint8_t, 2> pad1a{};
};

inline constexpr int kLotCars = 6;
inline constexpr int kUsedParts = 15;
inline constexpr int kRacers = 50;

struct Profile {
    // ProfileHeader (0x21c)
    CharBuf<40> playerName{};
    std::int32_t respectLevel = 0;   // +0x30 cached by Profile_UpdateRespectLevel (0x4605c0)
    std::int32_t money = 0;          // +0x34
    std::int32_t earnedRespect = 0;  // +0x38
    float bestET = 0;                // +0x3c
    std::array<std::int32_t, kRacers> racerWins{}; // +0x40
    std::int32_t raceWins = 0, raceLosses = 0;     // +0x108/+0x10c
    std::int32_t penaltyTier = 0;                  // +0x110
    std::int32_t currentCarIndex = -1;             // +0x114
    std::uint32_t hours = 0;                       // +0x118
    std::array<std::int32_t, 3> placeCounts{};     // +0x11c 1st/2nd/3rd
    std::int32_t lifetimeEarnings = 0;             // +0x128
    CharBuf<40> coversDir{};                       // +0x12c
    std::int32_t covers = 0;                       // +0x154
    std::uint32_t respectMilestone = 0;            // +0x158 map tier
    std::array<std::int32_t, 50> voiceTipPlayed{}; // +0x15c

    std::vector<Car> cars;
    std::vector<Part> shelf;
    std::vector<Event> events;
    std::array<Car, kLotCars> lot;
    std::vector<Part> usedParts; // Parts Galore (15 after a refresh)
    std::array<std::uint32_t, kLotCars> lotSold{};
    std::array<std::uint32_t, kUsedParts> usedSold{};
    std::array<std::uint16_t, kLotCars> lotImage{};

    std::string name() const { return getStr(playerName); }
    // Career_GetCurrentCar (0x463ad0): null when no cars or index < 0; an index >= count is reset to 0.
    Car* currentCar();
    const Car* currentCar() const;
    int carRespect(const GameData& d) const;   // cpCarStats::getPartRespect (0x4062d0) on the current car
    int totalRespect(const GameData& d) const; // Profile_GetTotalRespect (0x463b60)
};

} // namespace hr::game
