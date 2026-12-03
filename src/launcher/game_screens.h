// In-game graphics settings on the original menu art, driven by the launcher's settings model (one model, one
// persistence path: settings.json + SETTINGS.CFG): Options > Video (Display 0x03, docs/re/screens/display.md, with
// live apply instead of the restart popup) and its port page Video 0x40 ("More": every launcher graphics setting).
// Every change applies at once through ui::Services::applyVideo (window/renderer, also over a paused race).
#pragma once

namespace hr::launcher {

// Registers Display (0x03) and Video (0x40) with ui::registerScreen (hr_ui's front end leaves both to this module).
void registerGameScreens();

} // namespace hr::launcher
