// Screen factory registry: the extension point other modules use to add their cpMenu screens (garage, shopper,
// career, race results, multiplayer...) without editing hr_ui. Call registerScreen() before MenuSystem::build()
// (the app calls each module's registration function at start-up). Ids are the original screen ids (ui.md §1).
#pragma once

#include <vector>

#include "ui/menu.h"

namespace hr::ui {

void registerScreen(int id, ScreenFactory factory); // replaces an existing factory for the id
const ScreenFactory* findScreenFactory(int id);
std::vector<int> registeredScreens(); // ascending

// hr_ui's own screens: main, options, controls, display, sound, credits, profile, hiscores, splash.
void registerFrontEndScreens();

} // namespace hr::ui
