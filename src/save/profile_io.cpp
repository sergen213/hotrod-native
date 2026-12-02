#include "save/profile_io.h"

#include <bit>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <system_error>

#include "core/paths.h"

namespace hr::save {

namespace {

static_assert(std::endian::native == std::endian::little, "save files are little-endian dumps");

struct Reader {
    const std::vector<std::uint8_t>& b;
    std::size_t pos = 0;
    bool ok = true;

    void raw(void* dst, std::size_t n)
    {
        if (pos + n > b.size()) {
            ok = false;
            std::memset(dst, 0, n);
            pos = b.size();
            return;
        }
        std::memcpy(dst, b.data() + pos, n);
        pos += n;
    }
    template <class T> T get()
    {
        T v{};
        raw(&v, sizeof v);
        return v;
    }
    template <class T> void get(T& v) { raw(&v, sizeof v); }
};

struct Writer {
    std::vector<std::uint8_t> b;
    void raw(const void* src, std::size_t n)
    {
        auto p = static_cast<const std::uint8_t*>(src);
        b.insert(b.end(), p, p + n);
    }
    template <class T> void put(const T& v) { raw(&v, sizeof v); }
};

void readPart(Reader& r, const game::GameData& d, game::Part& p)
{
    r.get(p.id);
    r.get(p.cur);
    r.get(p.unknown68);
    p.def = d.findPart(p.idStr()); // Parts_FindById (0x45cc60)
}

void writePart(Writer& w, const game::Part& p)
{
    w.put(p.id);
    w.put(p.cur);
    w.put(p.unknown68);
}

void readCar(Reader& r, const game::GameData& d, game::Car& c)
{
    c = game::Car{};
    r.get(c.gencar);
    r.get(c.ini);
    r.get(c.name);
    r.get(c.hoursWorked);
    r.get(c.unknown4c);
    r.get(c.bestET);
    r.get(c.bestMPH);
    r.get(c.rgb);
    r.get(c.gloss);
    r.get(c.pad6e);
    r.get(c.keepTweaks);
    r.get(c.pad74);
    r.get(c.tweak);
    r.get(c.decal);
    r.get(c.decalName);
    r.get(c.baseValue);
    const auto n = r.get<std::uint32_t>();
    for (std::uint32_t i = 0; i < n && r.ok; ++i) {
        game::Part p;
        readPart(r, d, p);
        c.addPart(d, p); // Car_AddPart (0x407190): same-slot parts collapse into the last one
    }
}

void writeCar(Writer& w, const game::Car& c)
{
    w.put(c.gencar);
    w.put(c.ini);
    w.put(c.name);
    w.put(c.hoursWorked);
    w.put(c.unknown4c);
    w.put(c.bestET);
    w.put(c.bestMPH);
    w.put(c.rgb);
    w.put(c.gloss);
    w.put(c.pad6e);
    w.put(c.keepTweaks);
    w.put(c.pad74);
    w.put(c.tweak);
    w.put(c.decal);
    w.put(c.decalName);
    w.put(c.baseValue);
    w.put(static_cast<std::uint32_t>(c.parts.size()));
    for (const auto& p : c.parts) writePart(w, p);
}

void readEvent(Reader& r, game::Event& e)
{
    r.get(e.week);
    r.get(e.title);
    r.get(e.pad06);
    r.get(e.unknown08);
    r.get(e.registered);
    r.get(e.unknown10);
    r.get(e.bracket);
    r.get(e.place);
    r.get(e.pad1a);
}

void writeEvent(Writer& w, const game::Event& e)
{
    w.put(e.week);
    w.put(e.title);
    w.put(e.pad06);
    w.put(e.unknown08);
    w.put(e.registered);
    w.put(e.unknown10);
    w.put(e.bracket);
    w.put(e.place);
    w.put(e.pad1a);
}

} // namespace

bool parseProfile(const std::vector<std::uint8_t>& bytes, const game::GameData& d, game::Profile& p, std::string& error)
{
    Reader r{bytes};
    // Header (0x21c)
    r.get(p.playerName);
    r.get(p.respectLevel);
    r.get(p.money);
    r.get(p.earnedRespect);
    r.get(p.bestET);
    r.get(p.racerWins);
    r.get(p.raceWins);
    r.get(p.raceLosses);
    r.get(p.penaltyTier);
    r.get(p.currentCarIndex);
    r.get(p.hours);
    r.get(p.placeCounts);
    r.get(p.lifetimeEarnings);
    r.get(p.coversDir);
    r.get(p.covers);
    r.get(p.respectMilestone);
    r.get(p.voiceTipPlayed);
    if (r.pos != kHeaderSize) {
        error = "header layout mismatch";
        return false;
    }
    p.cars.clear();
    for (auto n = r.get<std::uint32_t>(); n && r.ok; --n) readCar(r, d, p.cars.emplace_back());
    p.shelf.clear();
    for (auto n = r.get<std::uint32_t>(); n && r.ok; --n) readPart(r, d, p.shelf.emplace_back());
    p.events.clear();
    for (auto n = r.get<std::uint32_t>(); n && r.ok; --n) readEvent(r, p.events.emplace_back());
    for (auto& c : p.lot) readCar(r, d, c);
    p.usedParts.assign(game::kUsedParts, {});
    for (auto& part : p.usedParts) readPart(r, d, part);
    r.get(p.lotSold);
    r.get(p.usedSold);
    r.get(p.lotImage);
    if (!r.ok) {
        error = "profile file truncated";
        return false;
    }
    return true;
}

std::vector<std::uint8_t> serializeProfile(const game::Profile& p)
{
    Writer w;
    w.put(p.playerName);
    w.put(p.respectLevel);
    w.put(p.money);
    w.put(p.earnedRespect);
    w.put(p.bestET);
    w.put(p.racerWins);
    w.put(p.raceWins);
    w.put(p.raceLosses);
    w.put(p.penaltyTier);
    w.put(p.currentCarIndex);
    w.put(p.hours);
    w.put(p.placeCounts);
    w.put(p.lifetimeEarnings);
    w.put(p.coversDir);
    w.put(p.covers);
    w.put(p.respectMilestone);
    w.put(p.voiceTipPlayed);
    w.put(static_cast<std::uint32_t>(p.cars.size()));
    for (const auto& c : p.cars) writeCar(w, c);
    w.put(static_cast<std::uint32_t>(p.shelf.size()));
    for (const auto& s : p.shelf) writePart(w, s);
    w.put(static_cast<std::uint32_t>(p.events.size()));
    for (const auto& e : p.events) writeEvent(w, e);
    for (const auto& c : p.lot) writeCar(w, c);
    for (int i = 0; i < game::kUsedParts; ++i) {
        if (static_cast<std::size_t>(i) < p.usedParts.size()) {
            writePart(w, p.usedParts[static_cast<std::size_t>(i)]);
        } else {
            game::Part def; // Part_Construct (0x45dc20) default part "NONE"
            game::setStr(def.id, "NONE");
            writePart(w, def);
        }
    }
    w.put(p.lotSold);
    w.put(p.usedSold);
    w.put(p.lotImage);
    return std::move(w.b);
}

std::string profileFileName(int index)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "PlayerProfile%02u.cfg", static_cast<unsigned>(index));
    return buf;
}

std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path& p)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) return std::nullopt;
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
}

bool writeFile(const std::filesystem::path& p, const std::vector<std::uint8_t>& bytes)
{
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    const auto tmp = std::filesystem::path(p.string() + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!f) return false;
    }
    std::filesystem::rename(tmp, p, ec); // atomic replace: a crash never leaves a half-written save
    return !ec;
}

std::filesystem::path defaultSaveDir() { return core::saveDir(); }

std::vector<std::string> importOriginalSaves(const std::filesystem::path& gameDir, const std::filesystem::path& dest,
                                             bool overwrite)
{
    std::vector<std::string> copied;
    std::error_code ec;
    auto canonical = [](std::string n) -> std::optional<std::string> {
        std::string u = n;
        for (auto& c : u) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (u == "PROFILEMASTER.CFG") return std::string(kMasterFile);
        if (u == "HISCORES.CFG") return std::string(kHiScoresFile);
        if (u == "SETTINGS.CFG") return std::string(kSettingsFile);
        unsigned idx = 0;
        if (u.size() == 19 && u.starts_with("PLAYERPROFILE") && u.ends_with(".CFG") && std::sscanf(u.c_str() + 13, "%2u", &idx) == 1)
            return profileFileName(static_cast<int>(idx));
        return std::nullopt;
    };
    for (const auto& e : std::filesystem::directory_iterator(gameDir, ec)) {
        if (!e.is_regular_file()) continue;
        auto name = canonical(e.path().filename().string());
        if (!name) continue;
        const auto to = dest / *name;
        if (!overwrite && std::filesystem::exists(to)) continue;
        std::filesystem::create_directories(dest, ec);
        if (std::filesystem::copy_file(e.path(), to, std::filesystem::copy_options::overwrite_existing, ec)) copied.push_back(*name);
    }
    return copied;
}

} // namespace hr::save
