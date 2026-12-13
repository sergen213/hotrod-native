// Factories of hr_ui's front-end screens (registered by registerFrontEndScreens, ui/registry.h).
#pragma once

#include <memory>

#include "ui/menu.h"

namespace hr::ui {

std::unique_ptr<Screen> makeMainScreen(MenuSystem& m);     // 0x00 screens/main.md
std::unique_ptr<Screen> makeOptionsScreen(MenuSystem& m);  // 0x01 screens/options.md
std::unique_ptr<Screen> makeControlsScreen(MenuSystem& m); // 0x02 screens/controls.md
std::unique_ptr<Screen> makeCalibrationScreen(MenuSystem& m); // 0x42 Controls > Calibrate
std::unique_ptr<Screen> makeSoundScreen(MenuSystem& m);    // 0x04 screens/sound.md
std::unique_ptr<Screen> makeCreditsScreen(MenuSystem& m);  // 0x07 screens/credits.md
std::unique_ptr<Screen> makeProfileScreen(MenuSystem& m);  // 0x0a screens/profile.md
std::unique_ptr<Screen> makeHiScoresScreen(MenuSystem& m); // 0x1f screens/hiscores.md
std::unique_ptr<Screen> makeSplashScreen(MenuSystem& m);   // 0x20 screens/splash.md

} // namespace hr::ui
