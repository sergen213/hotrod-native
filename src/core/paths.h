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

// True when dir contains resource.rod (any case).
bool looksLikeGameDir(const std::filesystem::path& dir);

struct GameDirSearch {
    std::optional<std::filesystem::path> found;
    std::string origin;                 // "--game-dir", "$HR_GAME_DIR", "settings", "wine prefix ...", ...
    std::vector<std::string> tried;     // human-readable list for error messages
};

// Order: cliDir, $HR_GAME_DIR, settingsDir, then Wine/Steam(Proton)/Lutris/Heroic/Bottles prefixes and the
// current directory. An explicitly given directory that is not a game dir is reported but does not stop the
// search only for the automatic candidates (explicit CLI/env failures are final).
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

// Checks resource.rod (opens, entry count, required entries, optionally whole-file size/CRC),
// optional HotRod.exe, ogg/ music. deep => CRC32 of the whole resource.rod.
AssetReport validateGameDir(const std::filesystem::path& gameDir, bool deep = false);

// Mounts in priority order: modDirs (existing ones), game dir loose files, resource.rod.
bool mountGameVfs(Vfs& vfs, const std::filesystem::path& gameDir, const std::vector<std::filesystem::path>& modDirs,
                  std::string& error);

} // namespace hr::core
