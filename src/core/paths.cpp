#include "core/paths.h"

#include <cstdlib>
#include <format>
#include <fstream>

#include <zlib.h>

#include "core/log.h"

namespace hr::core {

namespace fs = std::filesystem;

namespace {

fs::path home()
{
    const char* h = std::getenv("HOME");
    return h && *h ? fs::path(h) : fs::path("/tmp");
}

fs::path xdg(const char* var, const char* fallback)
{
    const char* v = std::getenv(var);
    if (v && *v && fs::path(v).is_absolute()) return fs::path(v) / "hotrod";
    return home() / fallback / "hotrod";
}

bool ieq(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

// Breadth-limited search for a game dir below root.
std::optional<fs::path> searchBelow(const fs::path& root, int maxDepth)
{
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return std::nullopt;
    if (looksLikeGameDir(root)) return root;
    std::vector<fs::path> level{root};
    for (int d = 0; d < maxDepth && !level.empty(); ++d) {
        std::vector<fs::path> next;
        for (const auto& dir : level) {
            for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end; it.increment(ec)) {
                if (!it->is_directory(ec)) continue;
                if (looksLikeGameDir(it->path())) return it->path();
                next.push_back(it->path());
            }
            ec.clear();
        }
        level = std::move(next);
    }
    return std::nullopt;
}

std::vector<fs::path> globDirs(const fs::path& parent)
{
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(parent, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec)) out.push_back(it->path());
    return out;
}

} // namespace

fs::path configDir() { return xdg("XDG_CONFIG_HOME", ".config"); }
fs::path dataDir() { return xdg("XDG_DATA_HOME", ".local/share"); }
fs::path stateDir() { return xdg("XDG_STATE_HOME", ".local/state"); }
fs::path saveDir() { return dataDir() / "saves"; }
fs::path modsDir() { return dataDir() / "mods"; }
fs::path logDir() { return stateDir() / "logs"; }

std::optional<fs::path> findChildNoCase(const fs::path& dir, std::string_view name)
{
    std::error_code ec;
    const fs::path direct = dir / name;
    if (fs::exists(direct, ec)) return direct;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (ieq(it->path().filename().string(), name)) return it->path();
    return std::nullopt;
}

bool looksLikeGameDir(const fs::path& dir)
{
    std::error_code ec;
    auto rod = findChildNoCase(dir, "resource.rod");
    return rod && fs::is_regular_file(*rod, ec);
}

GameDirSearch findGameDir(const std::optional<fs::path>& cliDir, const std::optional<fs::path>& settingsDir)
{
    GameDirSearch s;
    auto explicitDir = [&](const fs::path& p, const char* origin) {
        s.tried.push_back(std::format("{} = {}", origin, p.string()));
        if (looksLikeGameDir(p)) {
            s.found = p;
            s.origin = origin;
        }
        return true;
    };
    if (cliDir) {
        explicitDir(*cliDir, "--game-dir");
        return s;
    }
    if (const char* env = std::getenv("HR_GAME_DIR"); env && *env) {
        explicitDir(env, "$HR_GAME_DIR");
        return s;
    }
    if (settingsDir && !settingsDir->empty()) {
        explicitDir(*settingsDir, "settings.json gameDir");
        if (s.found) return s;
    }

    const fs::path h = home();
    std::vector<std::pair<fs::path, std::string>> prefixes; // drive_c roots
    prefixes.emplace_back(h / ".wine/drive_c", "wine prefix ~/.wine");
    for (const auto& steam : {h / ".local/share/Steam/steamapps/compatdata", h / ".steam/steam/steamapps/compatdata"})
        for (const auto& app : globDirs(steam)) prefixes.emplace_back(app / "pfx/drive_c", "proton prefix " + app.string());
    for (const auto& g : globDirs(h / "Games")) prefixes.emplace_back(g / "drive_c", "lutris prefix " + g.string());
    for (const auto& base : {h / "Games/Heroic/Prefixes", h / "Games/Heroic/Prefixes/default"})
        for (const auto& g : globDirs(base)) prefixes.emplace_back(g / "drive_c", "heroic prefix " + g.string());
    for (const auto& base : {h / ".local/share/bottles/bottles", h / ".var/app/com.usebottles.bottles/data/bottles/bottles"})
        for (const auto& g : globDirs(base)) prefixes.emplace_back(g / "drive_c", "bottles prefix " + g.string());

    std::error_code ec;
    for (const auto& [driveC, origin] : prefixes) {
        if (!fs::is_directory(driveC, ec)) continue;
        for (const char* pf : {"Program Files", "Program Files (x86)", "Games", "GOG Games"}) {
            const fs::path root = driveC / pf;
            if (!fs::is_directory(root, ec)) continue;
            s.tried.push_back(root.string());
            if (auto f = searchBelow(root, 3)) {
                s.found = *f;
                s.origin = origin;
                return s;
            }
        }
    }
    // Unpacked/native installs: ~/Games/<x> and the current directory.
    for (const auto& [root, origin] : {std::pair{h / "Games", std::string("~/Games")},
                                       std::pair{fs::current_path(ec), std::string("current directory")}}) {
        s.tried.push_back(root.string());
        if (auto f = searchBelow(root, 2)) {
            s.found = *f;
            s.origin = origin;
            return s;
        }
    }
    return s;
}

std::string AssetReport::text() const
{
    std::string t;
    for (const auto& e : errors) t += "ERROR: " + e + "\n";
    for (const auto& w : warnings) t += "WARNING: " + w + "\n";
    for (const auto& i : info) t += "  " + i + "\n";
    return t;
}

AssetReport validateGameDir(const fs::path& gameDir, bool deep)
{
    AssetReport r;
    std::error_code ec;
    if (!fs::is_directory(gameDir, ec)) {
        r.errors.push_back(gameDir.string() + " is not a directory");
        return r;
    }
    auto rodPath = findChildNoCase(gameDir, "resource.rod");
    if (!rodPath) {
        r.errors.push_back("resource.rod not found in " + gameDir.string() +
                           " — point --game-dir at the installed game folder (the one containing HotRod.exe)");
        return r;
    }
    const auto size = fs::file_size(*rodPath, ec);
    r.info.push_back(std::format("resource.rod: {} bytes", size));
    std::string err;
    auto rod = openRodArchive(*rodPath, err);
    if (!rod) {
        r.errors.push_back("resource.rod is unreadable or not a ZIP archive: " + err);
        return r;
    }
    const auto entries = describeRodArchive(*rod);
    r.info.push_back(std::format("resource.rod: {} entries", entries.size()));
    if (entries.size() != kRetailRodEntries)
        r.warnings.push_back(std::format("resource.rod has {} entries, retail has {} (modified or different version)",
                                         entries.size(), kRetailRodEntries));
    for (const char* req : {"cfg/gameoptions.ini", "cfg/cars.ini", "menu/main/main_background.jpg", "menu/main/main_ref.ref"})
        if (!rod->contains(req)) r.errors.push_back(std::string("resource.rod is missing required entry ") + req);
    if (size != kRetailRodSize)
        r.warnings.push_back(std::format("resource.rod size {} differs from retail {} (patched/modded data?)", size,
                                         kRetailRodSize));
    if (deep) {
        std::ifstream f(*rodPath, std::ios::binary);
        std::vector<char> buf(1 << 20);
        uLong crc = crc32(0L, nullptr, 0);
        while (f) {
            f.read(buf.data(), static_cast<std::streamsize>(buf.size()));
            crc = crc32(crc, reinterpret_cast<const Bytef*>(buf.data()), static_cast<uInt>(f.gcount()));
        }
        r.info.push_back(std::format("resource.rod CRC32 {:08x}", static_cast<std::uint32_t>(crc)));
        if (crc != kRetailRodCrc) r.warnings.push_back("resource.rod CRC32 does not match the retail release");
    }
    if (!findChildNoCase(gameDir, "HotRod.exe")) r.info.push_back("HotRod.exe not present (optional)");
    if (!findChildNoCase(gameDir, "ogg")) r.warnings.push_back("ogg/ music folder missing: menu/race music will be silent");
    r.ok = r.errors.empty();
    return r;
}

bool mountGameVfs(Vfs& vfs, const fs::path& gameDir, const std::vector<fs::path>& modDirs, std::string& error)
{
    std::error_code ec;
    for (const auto& m : modDirs) {
        if (!fs::is_directory(m, ec)) continue;
        std::string e;
        if (auto a = openDirectory(m, e)) {
            log::info("vfs: mod dir {}", m.string());
            vfs.mount(std::move(a));
        } else {
            log::warn("vfs: skipping mod dir {}: {}", m.string(), e);
        }
    }
    auto loose = openDirectory(gameDir, error);
    if (!loose) return false;
    vfs.mount(std::move(loose));
    auto rodPath = findChildNoCase(gameDir, "resource.rod");
    if (!rodPath) {
        error = "resource.rod not found in " + gameDir.string();
        return false;
    }
    auto rod = openRodArchive(*rodPath, error);
    if (!rod) return false;
    vfs.mount(std::move(rod));
    return true;
}

} // namespace hr::core
