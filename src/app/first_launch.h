// First-launch flow: no game folder found => explain, let the user pick the install folder with the native folder
// dialog (SDL_ShowOpenFolderDialog), validate it and remember it in settings.json.
#pragma once

#include <filesystem>
#include <optional>

#include "core/settings.h"

namespace hr::app {

// Returns the validated game folder (already stored in settings.gameDir and saved to settingsPath), or nullopt when
// the user quits or no dialog can be shown (no display, e.g. CI). Initialises SDL video on demand.
std::optional<std::filesystem::path> pickGameDirInteractively(core::Settings& settings,
                                                              const std::filesystem::path& settingsPath);

} // namespace hr::app
