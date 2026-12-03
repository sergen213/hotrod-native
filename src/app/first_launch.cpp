#include "app/first_launch.h"

#include <atomic>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "core/log.h"
#include "core/paths.h"
#include "install/game_import.h"
#include "platform/platform.h"

namespace hr::app {

namespace fs = std::filesystem;
namespace hlog = core::log;

namespace {

constexpr const char* kTitle = "Hot Rod: American Street Drag";
enum Choice { kQuit = 0, kPrimary = 1, kSecondary = 2 };

// kQuit also when no message box is available. secondary: optional extra button.
int ask(SDL_MessageBoxFlags kind, const std::string& text, const char* primary, const char* secondary = nullptr)
{
    std::vector<SDL_MessageBoxButtonData> buttons{{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, kQuit, "Quit"}};
    if (secondary) buttons.push_back({0, kSecondary, secondary});
    buttons.push_back({SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, kPrimary, primary});
    const SDL_MessageBoxData box{kind, nullptr, kTitle, text.c_str(), static_cast<int>(buttons.size()),
                                 buttons.data(), nullptr};
    int id = kQuit;
    if (!SDL_ShowMessageBox(&box, &id)) {
        hlog::warn("first launch: cannot show message box: {}", SDL_GetError());
        return kQuit;
    }
    return id;
}

struct PickResult {
    std::atomic<bool> done{false};
    bool failed = false;
    std::string path; // empty = cancelled
};

// The dialog callback may run on another thread (portal backend) => publish through `done`.
void onPicked(void* user, const char* const* list, int)
{
    auto* r = static_cast<PickResult*>(user);
    if (!list) {
        r->failed = true;
        hlog::warn("first launch: file dialog failed: {}", SDL_GetError());
    } else if (list[0]) {
        r->path = list[0];
    }
    r->done.store(true, std::memory_order_release);
}

std::optional<fs::path> waitForPick(PickResult& r)
{
    while (!r.done.load(std::memory_order_acquire)) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    if (r.failed || r.path.empty()) return std::nullopt;
    return fs::path(r.path);
}

std::optional<fs::path> chooseFolder()
{
    PickResult r;
    SDL_ShowOpenFolderDialog(onPicked, &r, nullptr, SDL_GetUserFolder(SDL_FOLDER_HOME), false);
    return waitForPick(r);
}

std::optional<fs::path> chooseCdImage()
{
    // Both cases: the downloaded image is "….ISO" and some portals match patterns case-sensitively.
    static const SDL_DialogFileFilter filters[] = {{"CD image (.iso, .zip)", "iso;zip;ISO;ZIP"}};
    PickResult r;
    SDL_ShowOpenFileDialog(onPicked, &r, nullptr, filters, 1, SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS), false);
    return waitForPick(r);
}

} // namespace

std::optional<fs::path> pickGameDirInteractively(core::Settings& settings, const fs::path& settingsPath)
{
    std::string err;
    if (!platform::initSdl(err)) {
        hlog::warn("first launch: no display for the folder picker ({})", err);
        return std::nullopt;
    }
    const fs::path importDir = install::defaultImportDir();
    // Short lines: some message-box backends (zenity --no-wrap) never wrap.
    const std::string intro =
        "The original Hot Rod: American Street Drag game files were not found.\n\n"
        "This program needs your own copy of the game. Choose the folder\n"
        "where it is installed (the one containing resource.rod), e.g. in Wine:\n"
        "drive_c/Program Files (x86)/ValuSoft/Canopy Games/Hot Rod American Street Drag\n\n"
        "No installation? Import your CD image (.iso, or the .zip holding it)\n"
        "and the game files are set up in " + importDir.string() + ".";
    std::string text = intro;
    for (int choice; (choice = ask(SDL_MESSAGEBOX_INFORMATION, text, "Choose folder…", "Import CD image…")) != kQuit;) {
        std::optional<fs::path> dir;
        if (choice == kSecondary) {
            const auto image = chooseCdImage();
            if (!image) {
                text = intro;
                continue;
            }
            if (ask(SDL_MESSAGEBOX_INFORMATION,
                    "Importing the game files from\n" + image->string() + "\ninto " + importDir.string() +
                        "\n\nThis takes a few seconds; the window closes when it is done.",
                    "Import") != kPrimary)
                return std::nullopt;
            hlog::info("first launch: importing {} into {}", image->string(), importDir.string());
            const auto res = install::importGame(*image, importDir);
            if (!res.ok) {
                text = "The import failed:\n\n" + res.error + "\n\nChoose another image or the installed game folder.";
                continue;
            }
            dir = importDir;
        } else {
            dir = chooseFolder();
            if (!dir) {
                text = intro;
                continue; // cancelled: back to the explanation
            }
        }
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
