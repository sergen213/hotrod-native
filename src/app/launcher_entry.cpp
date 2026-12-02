#include "app/launcher_entry.h"

#include "app/session.h"
#include "core/log.h"
#include "core/paths.h"
#include "input/actions.h"

namespace hr::app {

namespace hlog = core::log;

launcher::Result runLauncher(const std::filesystem::path& settingsPath, std::optional<std::filesystem::path> detected)
{
    std::string err;
    core::Settings settings;
    if (!core::loadSettings(settingsPath, settings, err)) hlog::warn("launcher: settings.json ignored: {}", err);
    if (!platform::initSdl(err)) {
        hlog::error("launcher: {}", err);
        return launcher::Result::Launch; // no display: start the game as before
    }
    // The launcher's own window: windowed, same backend preference as the game.
    core::Settings win = settings;
    win.display.mode = "windowed";
    win.display.width = 960;
    win.display.height = 720;
    win.renderer.msaa = 1;
    win.renderer.vsync = true;
    Session session;
    if (!session.openFromSettings(win, err)) {
        hlog::error("launcher: no renderer ({}); starting the game", err);
        return launcher::Result::Launch;
    }
    launcher::Model model(settings, {settingsPath, core::saveDir(), input::inputConfigPath(settings)}, detected);
    const auto r = launcher::run(model, *session.window, *session.renderer());
    session.close();
    hlog::info("launcher: {}", r == launcher::Result::Quit ? "quit" : r == launcher::Result::Launch ? "launch" : "configure controls");
    return r;
}

} // namespace hr::app
