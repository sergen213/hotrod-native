// Game data loaded from the original cfg files exactly as HotRod.exe reads them (docs/re/data.md).
// Lines are addressed by position (cpTokenizer drops empty/comment lines); key tokens are documentation only.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hr::core {
class Vfs;
}

namespace hr::game {

using IniLine = std::vector<std::string>;

enum class Category : std::uint16_t { Engine = 0, Body = 1, Chassis = 2 };

// gGenCarInfo record (Data_LoadCarInis (0x405990)), one per cfg/cars/*.ini in NTFS name order.
struct GenCar {
    std::string year;  // CAR_YEAR (display only)
    std::string model; // CAR_MODEL (display only)
    std::string cmx;   // CAR_CMX, upper-cased: identity (SHEBEAST/REPTO/BRAIN/ALIEN specials) and decal-map key
    std::string ini;   // file name, e.g. "Car01.ini" (stored in cars, saved)
    std::string pic;   // CAR_PIC shopper picture
    std::vector<IniLine> extra; // lines after the 4 read ones (none in retail)
};

// Slot table record (Parts_LoadSlots (0x45a3a0)), files Slots_Engine/Body/Chassis appended in that order.
struct Slot {
    std::string id;   // ENGINE_00, BODY_00, CHASSIS_00 ...
    std::string name; // garage label
    int needed = 0;   // 1 = car not raceable without a part with cur > 0
    std::string ini;  // part list file relative to cfg ("Engine\E_Blocks.ini")
    std::uint16_t ui4 = 0, ui5 = 0; // tokens 4/5: garage UI values (UNKNOWN, ui.md)
    std::uint32_t ui6 = 0;          // token 6: hex hotspot colour (UNKNOWN)
    Category category = Category::Engine;
    std::vector<std::string> desc;  // Slot_Desc.ini lines in order
    std::vector<int> parts;         // catalogue indices in list order
};

// Parts catalogue record (cpParts::load (0x45c0f0), part object 0xf0 bytes).
struct PartDef {
    std::string id;       // token 0 of the list line (case-sensitive key)
    std::string listName; // token 1 (unused by logic)
    std::string file;     // part ini path as resolved
    std::string slotId;   // owning slot (part +0x28)
    int slot = -1;        // index into GameData::slots
    // P_*.ini by line position
    std::string name, type, subtype;
    std::uint32_t dura = 0; // PART_DURA (max durability, +0x40)
    std::int32_t cost = 0;  // PART_COST (+0x44)
    std::int32_t acv = 0;   // PART_ACV (+0x48)
    double perf = 0, respect = 0, install = 0; // float tokens stored as double (+0x50/+0x58/+0x60)
    std::string graphic;
    std::array<std::string, 3> desc;
    std::string cmx, node, misc;
    double spd = 0, hp = 0, gl = 0, gh = 0, wtrac = 0, strac = 0, clutch = 0;
    std::vector<IniLine> extra; // lines beyond PART_CLUTCH (none in retail)
};

// cfg/racers/RacerNN.ini (Racers_LoadDatabase (0x465940); 0x80-byte record).
struct Racer {
    int classIdx = 0; // Racers.ini CLASS_E..A -> 0..4
    std::string ini;
    std::string className; // line 0 token 1 (ignored by the exe)
    std::string name;
    float time = 0;        // rumoured ET; opponent perf = modValue(time)
    std::int32_t bet = 0, lowbet = 0, respect = 0;
    std::int32_t car = 0;   // gGenCarInfo index
    std::int32_t tires = 0; // Tires.ini index
    float r = 0, g = 0, b = 0;
    std::uint16_t gloss = 0;
    int decalFlag = 0;  // 0 = NONE/empty
    int decalIndex = 0; // index into the car's decal list
    std::string decal;  // raw token
    std::string photo;
    std::array<float, 7> perf{}; // SPD HP GL GH WTRAC STRAC CLUTCH: loaded here, ignored by the exe
    std::vector<IniLine> extra;
};

// Line-addressed tables kept verbatim (rendering/physics/unused design tables).
struct RawTable {
    std::string path;
    std::vector<IniLine> lines;
    const IniLine* find(std::string_view key) const; // token 0, case-insensitive
};

// cfg/gameoptions.ini (disk copy, " \t" + lowercase): lines by position.
struct GameOptionsIni {
    int fullScreen = 0;
    std::string dataFile = "resource.rod";
    int controller = -1; // valid 0..4
    int forceMenuExit = 0;
    std::vector<IniLine> lines; // all lines (RES_*, TRACK_NAMES are not read by the exe)
};

// cfg/Cars.ini design-time class table (never read by the exe; kept for completeness).
struct CarClass {
    std::string id;
    std::int32_t price = 0;
    float et = 0;
    std::int32_t respect = 0;
};

class GameData {
public:
    // gameOptionsText: disk cfg/gameoptions.ini (core::readGameOptions); empty => VFS copy.
    bool load(const core::Vfs& vfs, std::string& error, std::optional<std::string> gameOptionsText = {});

    std::vector<GenCar> cars;
    std::vector<Slot> slots;
    std::vector<PartDef> parts;
    std::vector<Racer> racers;
    std::vector<std::string> tires; // Tires.ini token 0, in order
    std::map<std::string, std::vector<std::string>> decals; // CMX (upper) -> .tga names, FindNextFile order
    RawTable carstats, specularity, ambients;
    GameOptionsIni gameOptions;
    // Unread design-time files (data.md §3), preserved verbatim.
    std::vector<CarClass> carClasses; // cfg/Cars.ini
    RawTable tracks, general, cameras, paint, carlist, oldRacers;

    // Lines consumed per file (normalised path) by the loader; tests compare with data_keys.json.
    std::map<std::string, std::size_t> linesConsumed;

    int findPart(std::string_view id) const;  // exact (case-sensitive), -1 if absent
    int findSlot(std::string_view id) const;  // exact, -1 if absent
    int findCar(std::string_view ini) const;  // ASCII case-insensitive ini name, -1 if absent
    int tireIndex(std::string_view cmx) const; // Tires.ini line whose token 0 equals cmx, -1 if absent
    bool isSpecialCar(int gencar) const;      // CMX in {SHEBEAST, REPTO, BRAIN, ALIEN}
    const std::vector<std::string>* decalsFor(std::string_view cmx) const;

private:
    std::map<std::string, int, std::less<>> partIndex_;
};

// ASCII case-insensitive compare used for FindFirstFile ordering (NTFS upcase order for ASCII names).
bool lessNoCase(std::string_view a, std::string_view b);
bool equalsNoCase(std::string_view a, std::string_view b);

} // namespace hr::game
