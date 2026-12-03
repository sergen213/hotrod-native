// Game import from the original CD: an .iso image, a .zip holding it (as distributed online), a mounted CD or a folder
// with data1.hdr. Reads the ISO9660 image and the ZIP natively, extracts the InstallShield cabinets with the vendored
// libunshield and lays the file groups out like the retail installer's target folder (validated against a Wine
// install): HotRod.exe, resource.rod, *.dll, cfg/, Images/, paintshop/, menu/magazine/, ogg/, videos/, modding/, web/,
// "Hot Rod manual.pdf".
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hr::install {

// Default import target: $XDG_DATA_HOME/hotrod/game.
std::filesystem::path defaultImportDir();

// stage: user-facing text; fraction 0..1 within the stage. May be called from the importing thread only.
using Progress = std::function<void(std::string_view stage, float fraction)>;

struct ImportResult {
    bool ok = false;
    std::string error; // user-facing when !ok
    std::size_t files = 0;
};

// Writes into dest (created when missing), overwriting same-named files and never deleting others. Temporary files
// live in dest/.hotrod-import-tmp and are removed on every path.
ImportResult importGame(const std::filesystem::path& source, const std::filesystem::path& dest,
                        const Progress& progress = {});

// ---- readers (exposed for tests) ----------------------------------------------------------------------------------

struct IsoFile {
    std::string path; // "DIR/NAME.EXT" (ISO9660 names without ";1" and trailing '.')
    std::uint64_t offset = 0, size = 0;
};
// All regular files of the primary volume descriptor's tree.
std::optional<std::vector<IsoFile>> listIso(const std::filesystem::path& iso, std::string& error);

// Extracts the first member whose name ends with `suffix` (case-insensitive; stored or deflated, CRC-checked) to out.
// Returns the member name, or nullopt with error.
std::optional<std::string> extractZipMember(const std::filesystem::path& zip, std::string_view suffix,
                                            const std::filesystem::path& out, std::string& error,
                                            const Progress& progress = {});

} // namespace hr::install
