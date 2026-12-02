// `hotrod --launcher` and the first-launch launcher: a windowed launcher (renderer from settings.json) that edits
// settings.json / SETTINGS.CFG / input.json, then returns what the user chose.
#pragma once

#include <filesystem>
#include <optional>

#include "launcher/launcher.h"

namespace hr::app {

// Works on a fresh copy of settings.json (command-line overrides are not persisted); the caller reloads it after.
launcher::Result runLauncher(const std::filesystem::path& settingsPath, std::optional<std::filesystem::path> detectedGameDir);

} // namespace hr::app
