#include "game/data.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>

#include "core/ini.h"
#include "core/vfs.h"

namespace hr::game {

namespace {

char up(char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); }

std::string upper(std::string s)
{
    for (auto& c : s) c = up(c);
    return s;
}

const std::string& tok(const IniLine& l, std::size_t i)
{
    static const std::string empty;
    return i < l.size() ? l[i] : empty;
}

std::string dirOf(std::string_view p)
{
    auto s = p.find_last_of("/\\");
    return s == std::string_view::npos ? std::string{} : std::string(p.substr(0, s + 1));
}

// Lines carrying a non-blank token. With tab-only delimiters a " " line still yields a token, but no reader uses
// such a line (all need >= 3 tokens or a key); data_keys.json counts the same way.
std::size_t tokenLines(const std::vector<IniLine>& lines)
{
    return static_cast<std::size_t>(std::ranges::count_if(lines, [](const IniLine& l) {
        return std::ranges::any_of(l, [](const std::string& t) { return t.find_first_not_of(" \t\r") != std::string::npos; });
    }));
}

struct Loader {
    const core::Vfs& vfs;
    GameData& d;
    std::string& error;

    // Tokenized file; nullopt (and error set) when missing.
    std::optional<core::Tokenizer> open(std::string_view path, std::string_view delims = core::Tokenizer::kTab,
                                        bool lower = false)
    {
        auto text = vfs.readText(path);
        if (!text) {
            error = std::format("missing data file {}", path);
            return std::nullopt;
        }
        return core::Tokenizer(*text, delims, lower);
    }
    void consumed(std::string_view path, std::size_t n) { d.linesConsumed[core::normalisePath(path)] = n; }

    RawTable raw(std::string_view path, bool required)
    {
        RawTable t;
        t.path = std::string(path);
        auto text = vfs.readText(path);
        if (!text) {
            if (required) error = std::format("missing data file {}", path);
            return t;
        }
        core::Tokenizer tk(*text);
        t.lines = tk.lines();
        consumed(path, tokenLines(t.lines));
        return t;
    }
};

} // namespace

bool lessNoCase(std::string_view a, std::string_view b)
{
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                                        [](char x, char y) { return up(x) < up(y); });
}

bool equalsNoCase(std::string_view a, std::string_view b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return up(x) == up(y); });
}

const IniLine* RawTable::find(std::string_view key) const
{
    for (const auto& l : lines)
        if (!l.empty() && equalsNoCase(l[0], key)) return &l;
    return nullptr;
}

bool GameData::load(const core::Vfs& vfs, std::string& error, std::optional<std::string> gameOptionsText)
{
    *this = GameData{};
    Loader L{vfs, *this, error};
    // cfg/gameoptions.ini: " \t" delimiters, lower-cased (data.md 2.1).
    {
        std::optional<std::string> text = std::move(gameOptionsText);
        if (!text) text = vfs.readText("cfg/gameoptions.ini");
        if (text) {
            core::Tokenizer t(*text, core::Tokenizer::kSpaceTab, true);
            gameOptions.lines = t.lines();
            gameOptions.fullScreen = t.intToken(0, 1);
            if (t.tokenCount(1) > 1) gameOptions.dataFile = t.token(1, 1);
            int c = t.intToken(6, 1);
            gameOptions.controller = (c >= 0 && c < 5) ? c : -1;
            gameOptions.forceMenuExit = t.intToken(7, 1);
            L.consumed("cfg/gameoptions.ini", tokenLines(t.lines()));
        }
    }

    // Slots (Parts_LoadSlots (0x45a3a0)): Engine, Body, Chassis; a line needs >= 4 tokens.
    const std::pair<const char*, Category> slotFiles[] = {
        {"cfg/Slots_Engine.ini", Category::Engine}, {"cfg/Slots_Body.ini", Category::Body}, {"cfg/Slots_Chassis.ini", Category::Chassis}};
    for (auto [file, cat] : slotFiles) {
        auto t = L.open(file);
        if (!t) return false;
        for (const auto& l : t->lines()) {
            if (l.size() < 4) continue;
            Slot s;
            s.id = l[0];
            s.name = l[1];
            s.needed = core::parseIntToken(l[2]);
            s.ini = l[3];
            s.ui4 = static_cast<std::uint16_t>(core::parseIntToken(tok(l, 4)));
            s.ui5 = static_cast<std::uint16_t>(core::parseIntToken(tok(l, 5)));
            s.ui6 = static_cast<std::uint32_t>(std::strtoul(tok(l, 6).c_str(), nullptr, 16));
            s.category = cat;
            slots.push_back(std::move(s));
        }
        L.consumed(file, tokenLines(t->lines()));
    }
    if (auto t = L.open("cfg/Slot_Desc.ini")) {
        for (const auto& l : t->lines())
            for (auto& s : slots)
                if (!l.empty() && s.id == l[0]) s.desc.push_back(tok(l, 1));
        L.consumed("cfg/Slot_Desc.ini", tokenLines(t->lines()));
    } else {
        return false;
    }

    // Parts catalogue (cpParts::load (0x45c0f0)): slot order x list order; list line needs >= 3 tokens.
    for (int si = 0; si < static_cast<int>(slots.size()); ++si) {
        auto& slot = slots[si];
        auto list = L.open(slot.ini); // relative to cfg via addPath
        if (!list) return false;
        const std::string listPath = "cfg/" + core::normalisePath(slot.ini);
        L.consumed(listPath, tokenLines(list->lines()));
        for (const auto& l : list->lines()) {
            if (l.size() < 3) continue;
            PartDef p;
            p.id = l[0];
            p.listName = l[1];
            p.file = dirOf(slot.ini) + l[2];
            p.slotId = slot.id;
            p.slot = si;
            auto t = L.open(p.file);
            if (!t) return false;
            if (t->lineCount() <= 15) {
                error = std::format("Not enough lines in {}", p.file);
                return false;
            }
            auto s = [&](std::size_t line) { return t->token(line, 1); };
            auto f = [&](std::size_t line) { return static_cast<double>(t->floatToken(line, 1)); };
            p.name = s(0);
            p.type = s(1);
            p.subtype = s(2);
            p.dura = static_cast<std::uint32_t>(t->intToken(3, 1));
            p.cost = t->intToken(4, 1);
            p.acv = t->intToken(5, 1);
            p.perf = f(6);
            p.respect = f(7);
            p.install = f(8);
            p.graphic = s(9);
            p.desc = {s(10), s(11), s(12)};
            p.cmx = s(13);
            p.node = s(14);
            p.misc = s(15);
            p.spd = f(16);
            p.hp = f(17);
            p.gl = f(18);
            p.gh = f(19);
            p.wtrac = f(20);
            p.strac = f(21);
            p.clutch = f(22);
            for (std::size_t i = 23; i < t->lineCount(); ++i) p.extra.push_back(t->lines()[i]);
            L.consumed("cfg/" + core::normalisePath(p.file), tokenLines(t->lines()));
            slot.parts.push_back(static_cast<int>(parts.size()));
            partIndex_.emplace(p.id, static_cast<int>(parts.size()));
            parts.push_back(std::move(p));
        }
    }

    // Cars (Data_LoadCarInis (0x405990)): disk cfg\cars\*.ini in FindFirstFile (NTFS, case-insensitive name) order.
    {
        std::vector<core::FileInfo> files;
        for (auto& f : vfs.list("cfg/cars", false)) {
            std::string name = f.originalPath.substr(f.originalPath.find_last_of("/\\") + 1);
            if (name.size() > 4 && equalsNoCase(std::string_view(name).substr(name.size() - 4), ".ini")) files.push_back(f);
        }
        std::ranges::sort(files, [](const auto& a, const auto& b) {
            return lessNoCase(a.originalPath.substr(a.originalPath.find_last_of("/\\") + 1),
                              b.originalPath.substr(b.originalPath.find_last_of("/\\") + 1));
        });
        for (const auto& f : files) {
            auto t = L.open(f.path);
            if (!t) return false;
            GenCar c;
            c.year = t->token(0, 1);
            c.model = t->token(1, 1);
            c.cmx = upper(t->token(2, 1));
            c.ini = f.originalPath.substr(f.originalPath.find_last_of("/\\") + 1);
            c.pic = t->token(3, 1);
            for (std::size_t i = 4; i < t->lineCount(); ++i) c.extra.push_back(t->lines()[i]);
            L.consumed(f.path, tokenLines(t->lines()));
            cars.push_back(std::move(c));
        }
        if (cars.empty()) {
            error = "There are no cars! (cfg/cars/*.ini)";
            return false;
        }
    }

    // Racers (Racers_LoadDatabase (0x465940)).
    {
        auto idx = L.open("cfg/racers/Racers.ini");
        if (!idx) return false;
        L.consumed("cfg/racers/Racers.ini", tokenLines(idx->lines()));
        for (const auto& l : idx->lines()) {
            if (l.empty()) continue;
            Racer r;
            static constexpr std::string_view classes[] = {"CLASS_E", "CLASS_D", "CLASS_C", "CLASS_B", "CLASS_A"};
            for (int c = 0; c < 5; ++c)
                if (l[0] == classes[c]) r.classIdx = c;
            r.ini = tok(l, 1);
            const std::string path = "cfg/racers/" + r.ini;
            auto t = L.open(path);
            if (!t) return false;
            r.className = t->token(0, 1);
            r.name = t->token(1, 1);
            r.time = t->floatToken(2, 1);
            r.bet = t->intToken(3, 1);
            r.lowbet = t->intToken(4, 1);
            r.respect = t->intToken(5, 1);
            r.car = t->intToken(6, 1);
            r.tires = t->intToken(7, 1);
            r.r = t->floatToken(8, 1);
            r.g = t->floatToken(9, 1);
            r.b = t->floatToken(10, 1);
            r.gloss = static_cast<std::uint16_t>(t->intToken(11, 1));
            r.decal = t->token(12, 1);
            if (!r.decal.empty() && r.decal != "NONE") {
                r.decalFlag = 1;
                r.decalIndex = core::parseIntToken(r.decal);
            }
            r.photo = t->token(13, 1);
            for (std::size_t i = 0; i < 7; ++i) r.perf[i] = t->floatToken(14 + i, 1);
            for (std::size_t i = 21; i < t->lineCount(); ++i) r.extra.push_back(t->lines()[i]);
            L.consumed(path, tokenLines(t->lines()));
            racers.push_back(std::move(r));
        }
    }

    // Tires.ini: token 0 of each line.
    if (auto t = L.open("cfg/Tires.ini")) {
        for (const auto& l : t->lines())
            if (!l.empty()) tires.push_back(l[0]);
        L.consumed("cfg/Tires.ini", tokenLines(t->lines()));
    } else {
        return false;
    }

    // Decal map (Paint_ScanDecalDirRecursive (0x408350)): disk Paintshop/<CMX>/*.tga, FindNextFile (name) order.
    for (const auto& f : vfs.list("paintshop", true)) {
        const auto& p = f.originalPath;
        auto last = p.find_last_of("/\\");
        if (last == std::string::npos) continue;
        auto prev = p.find_last_of("/\\", last - 1);
        std::string dir = p.substr(prev == std::string::npos ? 0 : prev + 1, last - (prev == std::string::npos ? 0 : prev + 1));
        std::string name = p.substr(last + 1);
        if (name.size() < 4 || !equalsNoCase(std::string_view(name).substr(name.size() - 4), ".tga")) continue;
        decals[upper(dir)].push_back(name);
    }
    for (auto& [k, v] : decals) std::ranges::sort(v, lessNoCase);

    carstats = L.raw("cfg/carstats.ini", true);
    specularity = L.raw("cfg/Specularity.ini", true);
    ambients = L.raw("cfg/ambients.ini", true);
    if (!error.empty()) return false;

    // Never read by the exe (data.md §3); optional.
    {
        RawTable classes = L.raw("cfg/Cars.ini", false);
        for (const auto& l : classes.lines)
            if (!l.empty())
                carClasses.push_back({l[0], core::parseIntToken(tok(l, 1)), core::parseFloatToken(tok(l, 2)),
                                  core::parseIntToken(tok(l, 3))});
        tracks = L.raw("cfg/Tracks.ini", false);
        general = L.raw("cfg/general.ini", false);
        cameras = L.raw("cfg/Cameras.ini", false);
        paint = L.raw("cfg/Paint.ini", false);
        carlist = L.raw("cfg/carlist.ini", false);
        oldRacers = L.raw("cfg/Racers.ini", false);
    }
    return true;
}

int GameData::findPart(std::string_view id) const
{
    auto it = partIndex_.find(id);
    return it == partIndex_.end() ? -1 : it->second;
}

int GameData::findSlot(std::string_view id) const
{
    for (std::size_t i = 0; i < slots.size(); ++i)
        if (slots[i].id == id) return static_cast<int>(i);
    return -1;
}

int GameData::findCar(std::string_view ini) const
{
    for (std::size_t i = 0; i < cars.size(); ++i)
        if (equalsNoCase(cars[i].ini, ini)) return static_cast<int>(i);
    return -1;
}

int GameData::tireIndex(std::string_view cmx) const
{
    for (std::size_t i = 0; i < tires.size(); ++i)
        if (tires[i] == cmx) return static_cast<int>(i);
    return -1;
}

bool GameData::isSpecialCar(int g) const
{
    if (g < 0 || g >= static_cast<int>(cars.size())) return false;
    const auto& c = cars[g].cmx;
    return c == "SHEBEAST" || c == "REPTO" || c == "BRAIN" || c == "ALIEN";
}

const std::vector<std::string>* GameData::decalsFor(std::string_view cmx) const
{
    auto it = decals.find(upper(std::string(cmx)));
    return it == decals.end() ? nullptr : &it->second;
}

} // namespace hr::game
