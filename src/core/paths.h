// User directories (XDG), original game directory detection, asset validation and VFS mounting.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/vfs.h"

namespace hr::core {

// $XDG_CONFIG_HOME/hotrod (settings.json), $XDG_DATA_HOME/hotrod (saves/, mods/), $XDG_STATE_HOME/hotrod (logs/).
std::filesystem::path configDir();
std::filesystem::path dataDir();
std::filesystem::path stateDir();
std::filesystem::path saveDir();   // dataDir()/saves
std::filesystem::path modsDir();   // dataDir()/mods
std::filesystem::path logDir();    // stateDir()/logs

// Case-insensitive child lookup (the Windows install may be "Resource.rod", "HOTROD.EXE", ...).
std::optional<std::filesystem::path> findChildNoCase(const std::filesystem::path& dir, std::string_view name);
// Same for a relative path ("cfg/gameoptions.ini", '\\' or '/'), segment by segment.
std::optional<std::filesystem::path> findPathNoCase(const std::filesystem::path& dir, std::string_view relPath);

// Archive named by DATAFILE in the on-disk cfg/gameoptions.ini (default "resource.rod"), resolved case-insensitively.
std::optional<std::filesystem::path> findDataFile(const std::filesystem::path& gameDir);

// cfg/gameoptions.ini text: the original tokenizes the DISK copy before the archive opens (data.md §2.1);
// falls back to the VFS (archive copy, identical in retail) when the disk file is missing.
std::optional<std::string> readGameOptions(const std::filesystem::path& gameDir, const Vfs* vfs);

// True when dir contains the data archive (resource.rod or gameoptions DATAFILE, any case).
bool looksLikeGameDir(const std::filesystem::path& dir);

struct GameDirSearch {
    std::optional<std::filesystem::path> found;
    std::string origin;                 // "--game-dir", "$HR_GAME_DIR", "settings", "wine prefix ...", ...
    std::vector<std::string> tried;     // human-readable list for error messages
};

// Order: cliDir, $HR_GAME_DIR, settingsDir, dataDir()/game (imported CD), then the retail Wine install path
// "drive_c/Program Files (x86)/ValuSoft/Canopy Games/Hot Rod American Street Drag" in Wine/Proton/Lutris/Heroic/
// Bottles prefixes, then a bounded search of their Program Files dirs, ~/Games and the current directory.
// Explicit CLI/env dirs are final (no fallback search when they are wrong).
GameDirSearch findGameDir(const std::optional<std::filesystem::path>& cliDir,
                          const std::optional<std::filesystem::path>& settingsDir);

// Known retail resource.rod (CD release, 2003): used to flag modified/unknown data versions.
inline constexpr std::uint64_t kRetailRodSize = 55122009;
inline constexpr std::uint32_t kRetailRodCrc = 0xa45ee060u;
inline constexpr std::size_t kRetailRodEntries = 1880;

struct AssetReport {
    bool ok = false;                    // false => the game cannot run with this directory
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
    std::vector<std::string> info;
    std::string text() const;           // multi-line, suitable for logs/dialogs
};

// Checks the data archive (opens, entry count, required entries, optionally whole-file size/CRC) and the installed
// layout the exe reads from disk: cfg/gameoptions.ini, cfg/cars/*.ini, Images/, paintshop/, menu/magazine/, ogg/
// (HotRod.exe optional). deep => CRC32 of the whole resource.rod.
AssetReport validateGameDir(const std::filesystem::path& gameDir, bool deep = false);

// Mounts in priority order (data.md §1.1): modDirs (existing ones), the data archive, then loose files in the game
// dir; installs originalSearchPaths() as addPath dirs.
bool mountGameVfs(Vfs& vfs, const std::filesystem::path& gameDir, const std::vector<std::filesystem::path>& modDirs,
                  std::string& error);

} // namespace hr::core
