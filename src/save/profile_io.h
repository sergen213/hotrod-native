// PlayerProfileNN.cfg / ProfileMaster.cfg byte layout (docs/re/save.md, tests/data/re/save_layout.json).
// Raw little-endian dumps; every fixed buffer and pad is kept so an original file round-trips byte for byte.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "game/data.h"
#include "game/profile.h"

namespace hr::save {

inline constexpr std::size_t kHeaderSize = 0x21c;
inline constexpr std::size_t kCarBlockSize = 0x130;
inline constexpr std::size_t kPartRecordSize = 0x5c;
inline constexpr std::size_t kEventRecordSize = 0x1c;

// Profile_Load (0x45e970) body: parse into a profile (part IDs looked up in the catalogue; unknown IDs keep def = -1 where the
// original would crash). Car parts are re-added with slot replacement (Car_AddPart (0x407190)). Returns false when truncated.
bool parseProfile(const std::vector<std::uint8_t>& bytes, const game::GameData& data, game::Profile& out, std::string& error);
// Profile_Save (0x45f630) body. Parts Galore is padded/truncated to 15 records (default part "NONE").
std::vector<std::uint8_t> serializeProfile(const game::Profile& p);

std::string profileFileName(int index); // "PlayerProfile%02u.cfg"
inline constexpr const char* kMasterFile = "ProfileMaster.cfg";
inline constexpr const char* kHiScoresFile = "HiScores.cfg";
inline constexpr const char* kSettingsFile = "SETTINGS.CFG";

std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path& p);
bool writeFile(const std::filesystem::path& p, const std::vector<std::uint8_t>& bytes);

std::filesystem::path defaultSaveDir(); // hr::core::saveDir()

// Copies PlayerProfile*.cfg, ProfileMaster.cfg, HiScores.cfg, SETTINGS.CFG (any case) from an original install
// directory (e.g. inside a Wine prefix) into dest. Existing files in dest are kept unless overwrite. Returns the
// names copied.
std::vector<std::string> importOriginalSaves(const std::filesystem::path& gameDir, const std::filesystem::path& dest,
                                             bool overwrite = false);

} // namespace hr::save
