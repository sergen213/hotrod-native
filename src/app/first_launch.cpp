#include "app/first_launch.h"

#include <atomic>
#include <string>

#include <SDL3/SDL.h>

#include "core/log.h"
#include "core/paths.h"
#include "platform/platform.h"

namespace hr::app {

namespace fs = std::filesystem;
namespace hlog = core::log;

namespace {

constexpr const char* kTitle = "Hot Rod: American Street Drag";

// 1 = primary button, 0 = cancel/quit or no message box available.
int ask(SDL_MessageBoxFlags kind, const std::string& text, const char* primary)
{
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit"},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, primary},
    };
    const SDL_MessageBoxData box{kind, nullptr, kTitle, text.c_str(), SDL_arraysize(buttons), buttons, nullptr};
    int id = 0;
    if (!SDL_ShowMessageBox(&box, &id)) {
        hlog::warn("first launch: cannot show message box: {}", SDL_GetError());
        return 0;
    }
    return id;
}

struct FolderResult {
    std::atomic<bool> done{false};
    bool failed = false;
    std::string path; // empty = cancelled
};

// The dialog callback may run on another thread (portal backend) => publish through `done`.
void onFolder(void* user, const char* const* list, int)
{
    auto* r = static_cast<FolderResult*>(user);
    if (!list) {
        r->failed = true;
        hlog::warn("first launch: folder dialog failed: {}", SDL_GetError());
    } else if (list[0]) {
        r->path = list[0];
    }
    r->done.store(true, std::memory_order_release);
}

std::optional<fs::path> chooseFolder()
{
    FolderResult r;
    const char* home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    SDL_ShowOpenFolderDialog(onFolder, &r, nullptr, home, false);
    while (!r.done.load(std::memory_order_acquire)) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    if (r.failed || r.path.empty()) return std::nullopt;
    return fs::path(r.path);
}

} // namespace

std::optional<fs::path> pickGameDirInteractively(core::Settings& settings, const fs::path& settingsPath)
{
    std::string err;
    if (!platform::initSdl(err)) {
        hlog::warn("first launch: no display for the folder picker ({})", err);
        return std::nullopt;
    }
    // Short lines: some message-box backends (zenity --no-wrap) never wrap.
    std::string text =
        "The original Hot Rod: American Street Drag game files were not found.\n\n"
        "This program needs your own copy of the game. Choose the folder\n"
        "where it is installed (the one containing resource.rod), e.g. in Wine:\n"
        "drive_c/Program Files (x86)/ValuSoft/Canopy Games/Hot Rod American Street Drag\n\n"
        "No installation? Import the CD/ISO with scripts/import-from-iso.sh (see README).";
    while (ask(SDL_MESSAGEBOX_INFORMATION, text, "Choose folder…") == 1) {
        auto dir = chooseFolder();
        if (!dir) continue; // cancelled: back to the explanation
        const auto report = core::validateGameDir(*dir);
        if (!report.ok) {
            text = "The selected folder is not a usable Hot Rod installation:\n\n" + dir->string() + "\n\n" +
                   report.text() + "\nChoose the folder that contains resource.rod.";
            continue;
        }
        settings.gameDir = dir->string();
        if (!core::saveSettings(settingsPath, settings, err))
            hlog::warn("first launch: game folder not remembered: {}", err);
        hlog::info("first launch: game dir {} saved to {}", dir->string(), settingsPath.string());
        return dir;
    }
    return std::nullopt;
}

} // namespace hr::app
