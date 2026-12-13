// hotrod: native reimplementation of Hot Rod: American Street Drag (2003).
#include <algorithm>
#include <charconv>
#include <format>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <vector>
#include <optional>
#include <string>

#ifdef _WIN32
#include <clocale>
#include <process.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <SDL3/SDL.h>

#include "app/game_app.h"
#include "core/image.h"
#include "ui/selftest_ops.h"
#include "core/log.h"
#include "core/paths.h"
#include "audio/selftest_ops.h"
#include "scene/selftest_ops.h"
#include "race/race_mode.h"
#include "career_ui/hub.h"
#include "career_ui/garage.h"
#include "net_ui/screens.h"
#include "net_ui/state.h"
#include "input/selftest_ops.h"
#include "save/selftest_ops.h"
#include "core/settings.h"
#include "core/vfs.h"
#include "devtools/selftest.h"
#include "app/first_launch.h"
#include "app/launcher_entry.h"
#include "launcher/game_screens.h"
#include "app/session.h"
#include "install/game_import.h"
#include "platform/platform.h"
#include "render/renderer.h"

namespace fs = std::filesystem;
namespace hlog = hr::core::log;
using hr::render::Backend;

namespace {

// Screens of other modules: each module's registration function is called here (additive, ui/registry.h).
void registerModuleScreens()
{
    hr::race::registerScreens();
    hr::career_ui::registerHubScreens();
    hr::career_ui::registerGarageScreens();
    hr::net_ui::registerScreens();
    hr::launcher::registerGameScreens(); // Options > Video (Display 0x03, Video 0x40)
}

struct Cli {
    std::string renderer;               // empty => settings
    std::optional<fs::path> gameDir;
    std::optional<fs::path> selfTest;
    std::optional<fs::path> selfTestReport;
    std::optional<fs::path> settingsFile;
    std::optional<int> width, height;
    std::optional<std::string> mode;
    std::optional<bool> vsync;
    std::optional<int> fpsLimit;
    bool validation = false;
    int screenshotFrames = 0;
    fs::path screenshotPath;
    std::string logLevel = "info";
    bool version = false;
    bool help = false;
    bool checkData = false;
    bool launcher = false;
    std::optional<fs::path> inputScript;
    std::string newProfile; // --new-profile NAME
    std::optional<fs::path> importGame; // --import-game SRC
};

void usage()
{
    std::puts(
        "Usage: hotrod [options]\n"
        "  --renderer opengl|vulkan|auto   rendering backend (auto: Vulkan, falls back to OpenGL)\n"
        "  --game-dir <dir>                original game folder (contains resource.rod)\n"
        "  --width <n> --height <n>        window / fullscreen size\n"
        "  --fullscreen | --borderless | --windowed\n"
        "  --vsync on|off   --fps-limit <n>   --validation\n"
        "  --input-script <file>           feed timed keyboard/mouse events (lines: <s> key <Scancode> down|up|tap,\n"
        "                                  <s> mouse <x> <y>, <s> click, <s> quit; window coordinates)\n"
        "  --screenshot-after <frames> <file.png>   render, save a screenshot and exit\n"
        "  --self-test <scenario.json> [--self-test-report <report.json>]\n"
        "  --check-data                    validate the game folder (full CRC) and exit\n"
        "  --import-game <iso|zip|dir>     set up the game folder from the original CD (.iso, a .zip holding it, the\n"
        "                                  mounted CD) into --game-dir (default ~/.local/share/hotrod/game), or\n"
        "                                  remember an installed game folder; exit\n"
        "  --launcher                      open the launcher (game folder, renderer, graphics, audio, controls)\n"
        "  --new-profile <name>            create a career profile in the save folder and exit (name cheats apply;\n"
        "                                  \"Unlocked...\": every map location, $1,000,000)\n"
        "  --settings <file>               settings.json to use (default: $XDG_CONFIG_HOME/hotrod/settings.json)\n"
        "  --log-level trace|debug|info|warn|error   --version   --help");
}

bool toInt(const char* s, int& out)
{
    const char* e = s + std::strlen(s);
    auto [p, ec] = std::from_chars(s, e, out);
    return ec == std::errc{} && p == e;
}

bool parseCli(int argc, char** argv, Cli& c)
{
    auto need = [&](int& i, int n) {
        if (i + n >= argc) {
            std::fprintf(stderr, "%s needs %d argument(s)\n", argv[i], n);
            return false;
        }
        return true;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        int v = 0;
        if (a == "--renderer" && need(i, 1)) c.renderer = argv[++i];
        else if (a == "--game-dir" && need(i, 1)) c.gameDir = fs::path(argv[++i]);
        else if (a == "--self-test" && need(i, 1)) c.selfTest = fs::path(argv[++i]);
        else if (a == "--self-test-report" && need(i, 1)) c.selfTestReport = fs::path(argv[++i]);
        else if (a == "--settings" && need(i, 1)) c.settingsFile = fs::path(argv[++i]);
        else if (a == "--width" && need(i, 1) && toInt(argv[++i], v) && v > 0) c.width = v;
        else if (a == "--height" && need(i, 1) && toInt(argv[++i], v) && v > 0) c.height = v;
        else if (a == "--fullscreen") c.mode = "fullscreen";
        else if (a == "--borderless") c.mode = "borderless";
        else if (a == "--windowed") c.mode = "windowed";
        else if (a == "--vsync" && need(i, 1)) {
            const std::string s = argv[++i];
            if (s != "on" && s != "off") return false;
            c.vsync = s == "on";
        } else if (a == "--fps-limit" && need(i, 1) && toInt(argv[++i], v) && v >= 0) c.fpsLimit = v;
        else if (a == "--validation") c.validation = true;
        else if (a == "--screenshot-after" && need(i, 2) && toInt(argv[i + 1], v) && v > 0) {
            c.screenshotFrames = v;
            c.screenshotPath = argv[i + 2];
            i += 2;
        } else if (a == "--log-level" && need(i, 1)) c.logLevel = argv[++i];
        else if (a == "--version") c.version = true;
        else if (a == "--check-data") c.checkData = true;
        else if (a == "--launcher") c.launcher = true;
        else if (a == "--input-script" && need(i, 1)) c.inputScript = argv[++i];
        else if (a == "--new-profile" && need(i, 1)) c.newProfile = argv[++i];
        else if (a == "--import-game" && need(i, 1)) c.importGame = fs::path(argv[++i]);
        else if (a == "--help" || a == "-h") c.help = true;
        else {
            std::fprintf(stderr, "invalid argument: %s\n", a.c_str());
            return false;
        }
    }
    if (!c.renderer.empty() && c.renderer != "opengl" && c.renderer != "vulkan" && c.renderer != "auto") {
        std::fprintf(stderr, "--renderer must be opengl, vulkan or auto\n");
        return false;
    }
    return true;
}

hr::app::GameAppConfig appConfig(const hr::core::Settings& settings, const fs::path& settingsPath, const fs::path& gameDir)
{
    hr::app::GameAppConfig c;
    c.gameDir = gameDir;
    c.settingsPath = settingsPath;
    c.saveDir = hr::core::saveDir();
    c.inputPath = hr::input::inputConfigPath(settings);
    return c;
}

bool saveScreenshot(hr::render::IRenderer& r, const fs::path& path)
{
    hr::core::Image img;
    int w = 0, h = 0;
    std::string err;
    if (!r.readback(img.rgba, w, h)) {
        hlog::error("screenshot: readback failed");
        return false;
    }
    img.width = static_cast<std::uint32_t>(w);
    img.height = static_cast<std::uint32_t>(h);
    if (!hr::core::writePng(path, img, err)) {
        hlog::error("screenshot: {}", err);
        return false;
    }
    hlog::info("screenshot {}x{} -> {}", w, h, path.string());
    return true;
}

// --input-script: timed SDL events pushed into the normal event queue (demos, scripted play of the real game when
// no input device can be injected, e.g. inside a private compositor).
struct ScriptEvent {
    double t = 0;
    SDL_Event e{};
    bool quit = false;
};

std::optional<std::vector<ScriptEvent>> loadInputScript(const fs::path& p, std::string& err)
{
    std::ifstream f(p);
    if (!f) {
        err = "cannot read " + p.string();
        return std::nullopt;
    }
    std::vector<ScriptEvent> out;
    float mx = 0, my = 0;
    int n = 0;
    for (std::string line; std::getline(f, line);) {
        ++n;
        std::istringstream in(line);
        double t = 0;
        std::string cmd;
        if (line.empty() || line[0] == '#' || !(in >> t >> cmd)) continue;
        ScriptEvent ev{t, {}, false};
        if (cmd == "key") {
            std::string name, how;
            in >> name >> how;
            const SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
            if (sc == SDL_SCANCODE_UNKNOWN || (how != "down" && how != "up" && how != "tap")) {
                err = std::format("{}:{}: bad key line", p.string(), n);
                return std::nullopt;
            }
            auto key = [&](double at, bool down) {
                ScriptEvent k{at, {}, false};
                k.e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                k.e.key.scancode = sc;
                k.e.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
                k.e.key.down = down;
                out.push_back(k);
            };
            if (how != "up") key(t, true);
            if (how != "down") key(how == "tap" ? t + 0.05 : t, false);
            continue;
        }
        if (cmd == "mouse" && (in >> mx >> my)) {
            ev.e.type = SDL_EVENT_MOUSE_MOTION;
            ev.e.motion.x = mx;
            ev.e.motion.y = my;
        } else if (cmd == "click") {
            for (bool down : {true, false}) {
                ScriptEvent c{t + (down ? 0.0 : 0.05), {}, false};
                c.e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                c.e.button.button = SDL_BUTTON_LEFT;
                c.e.button.down = down;
                c.e.button.clicks = 1;
                c.e.button.x = mx;
                c.e.button.y = my;
                out.push_back(c);
            }
            continue;
        } else if (cmd == "quit") {
            ev.quit = true;
        } else {
            err = std::format("{}:{}: unknown command '{}'", p.string(), n, cmd);
            return std::nullopt;
        }
        out.push_back(ev);
    }
    std::ranges::stable_sort(out, {}, &ScriptEvent::t);
    return out;
}

int runGame(const Cli& cli, hr::core::Settings& settings, const fs::path& settingsPath, const fs::path& gameDir,
            const hr::core::Vfs& vfs, int startScreen)
{
    std::string err;
    hr::app::GameApp game(vfs, settings, appConfig(settings, settingsPath, gameDir));
    registerModuleScreens();
    if (!game.init(err)) {
        hlog::error("cannot start the menus: {}", err);
        return 1;
    }
    auto session = std::make_unique<hr::app::Session>();
    if (!session->openFromSettings(settings, err)) {
        hlog::error("cannot initialise renderer: {}", err);
        return 1;
    }
    game.attach(session->renderer());
    if (startScreen >= 0) { // launcher "Configure controls": straight to that screen
        game.menu().setTitleEnabled(false);
        game.menu().switchTo(startScreen);
    }

    hr::platform::EventPump pump;
    pump.subscribe([&](const SDL_Event& e) {
        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) session->renderer()->resize(e.window.data1, e.window.data2);
        game.handleEvent(e);
    });
    auto& sv = game.services();
    sv.quit = [&] { pump.requestQuit(); };
    const auto restart = [&](std::string& error) {
        if (hr::app::restartSession(*session, settings, error)) return true;
        hlog::error("cannot reopen a window: {}", error);
        pump.requestQuit();
        return false;
    };
    // Options > Video changes settings mid-frame (screen click/update): applied live after that frame.
    bool videoPending = false;
    sv.applyVideo = [&](std::string&) { return videoPending = true; };
    const auto applyVideo = [&] {
        videoPending = false;
        std::string error;
        if (!session->apply(settings, error)) {
            hlog::error("video settings: {}", error);
            if (!session->renderer()) pump.requestQuit();
        }
        game.settingsChanged();
    };

    hr::platform::FixedStepLoop loop(settings.display.simHz);
    loop.setFpsLimit(settings.display.fpsLimit);
    int rc = 0;
    bool done = false;
    double last = hr::platform::nowSeconds();
    std::optional<std::vector<ScriptEvent>> script;
    if (cli.inputScript && !(script = loadInputScript(*cli.inputScript, err))) {
        hlog::error("input script: {}", err);
        return 1;
    }
    const double scriptStart = last;
    std::size_t next = 0;
    loop.run({
        .pump =
            [&] {
                for (; script && next < script->size() && (*script)[next].t <= hr::platform::nowSeconds() - scriptStart; ++next) {
                    ScriptEvent ev = (*script)[next];
                    if (ev.quit) {
                        pump.requestQuit();
                        continue;
                    }
                    ev.e.common.timestamp = SDL_GetTicksNS();
                    if (session->window) ev.e.key.windowID = session->window->id(); // same offset in every event struct
                    SDL_PushEvent(&ev.e);
                }
                return pump.poll() && !done && session->renderer();
            },
        .update =
            [&](double) {
                game.tick();
            },
        .render =
            [&](double) {
                const double now = hr::platform::nowSeconds();
                loop.setFpsLimit(settings.display.fpsLimit); // Options > Video may change it
                if (game.focusPaused()) { // display.pauseOnFocusLoss: the time away is not simulated when the focus returns
                    last = now;
                    hr::platform::sleepNs(20'000'000);
                    return;
                }
                if (videoPending) applyVideo(); // set by Options > Video during the last frame
                if (!session->renderer()) return; // nothing could open: the pump quits
                int w = 0, h = 0;
                session->pixelSize(w, h);
                game.frame(now - last, w, h);
                last = now;
                if (session->renderer()->deviceLost()) { // GPU reset / device lost: rebuild everything
                    hlog::error("renderer device lost; restarting the renderer");
                    std::string error;
                    restart(error);
                    return;
                }
                if (cli.screenshotFrames > 0 && static_cast<int>(loop.frames()) + 1 >= cli.screenshotFrames) {
                    if (!saveScreenshot(*session->renderer(), cli.screenshotPath)) rc = 1;
                    done = true;
                }
            },
    });
    game.shutdown();
    game.detach();
    hlog::info("exit after {} frames ({:.2f} fps)", loop.frames(), loop.measuredFps());
    return rc;
}

int runSelfTest(const Cli& cli, hr::core::Settings& settings, const fs::path& gameDir, hr::core::Vfs* vfs)
{
    hr::devtools::registerBuiltinOps();
    hr::audio::registerSelfTestOps();
    hr::scene::registerSelfTestOps();
    hr::input::registerSelfTestOps();
    hr::ui::registerSelfTestOps();
    hr::save::registerSelfTestOps(); // also hr::game's career_* / expect ops
    hr::race::registerSelfTestOps();
    hr::career_ui::registerHubSelfTestOps();
    hr::career_ui::registerGarageSelfTestOps();
    hr::launcher::registerSelfTestOps();
    hr::net_ui::registerSelfTestOps();
    hr::devtools::Context base;
    base.vfs = vfs;
    base.settings = &settings;
    base.outputDir = fs::current_path();

    // Saves and settings of a self-test go to a private temp dir (never the user's).
    std::error_code ec;
    const fs::path tmp = fs::temp_directory_path() / std::format("hotrod-selftest-{}", ::getpid());
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    std::unique_ptr<hr::app::GameApp> game;
    if (vfs) {
        auto cfg = appConfig(settings, tmp / "settings.json", gameDir);
        cfg.saveDir = tmp / "saves";
        cfg.inputPath = tmp / "input.json";
        cfg.audioDriver = "dummy";
        game = std::make_unique<hr::app::GameApp>(*vfs, settings, cfg);
        registerModuleScreens();
        std::string err;
        if (!game->init(err)) {
            hlog::error("self-test: menus unavailable: {}", err);
            game.reset();
        } else {
            game->menu().setTitleEnabled(false);
        }
    }
    hr::app::registerDisplaySelfTestOps(game.get());

    hr::devtools::RunnerHooks hooks;
    hooks.openBackend = [&](Backend b, const hr::devtools::WindowConfig& wc,
                            std::string& err) -> std::unique_ptr<hr::devtools::BackendSession> {
        hr::platform::WindowDesc wd;
        wd.width = wc.width;
        wd.height = wc.height;
        wd.hidden = wc.hidden;
        hr::render::InitOptions opts;
        opts.vsync = false; // hidden/offscreen windows may never get presentation feedback
        opts.validation = settings.renderer.validation;
        auto s = std::make_unique<hr::app::Session>();
        s->hidden = wc.hidden;
        s->forceNoVsync = true;
        if (!s->open(b, wd, opts, err)) return nullptr;
        return s;
    };
    hr::platform::EventPump pump;
    if (game) pump.subscribe([&](const SDL_Event& e) { game->handleEvent(e); });
    bool videoPending = false;
    hooks.prepare = [&](hr::devtools::Context& ctx) {
        ctx.pumpEvents = [&pump] { pump.poll(); };
        auto* s = dynamic_cast<hr::app::Session*>(ctx.session);
        if (!game || !s) return;
        game->attach(s->renderer());
        ctx.set<hr::ui::MenuSystem>(&game->menu());
        ctx.set<hr::input::InputSystem>(&game->input());
        ctx.drawFrame = [s, g = game.get(), &ctx, &settings, &videoPending](hr::render::IRenderer&) {
            if (std::exchange(videoPending, false)) { // Options > Video, applied live before the next frame (runGame)
                std::string error;
                if (!s->apply(settings, error)) hlog::error("video settings: {}", error);
                ctx.renderer = s->renderer();
                g->settingsChanged();
            }
            int w = 0, h = 0;
            s->pixelSize(w, h);
            g->tick();
            g->frame(ctx.frameDt, w, h); // fixed step (default 1/60): deterministic screenshots
        };
        game->services().applyVideo = [&videoPending](std::string&) { return videoPending = true; };
    };
    // Ops keep GPU objects (scenes, textures) in ctx.scratch: free them while the renderer still exists.
    hooks.release = [&](hr::devtools::Context& ctx) {
        ctx.scratch.clear();
        if (game) game->detach();
    };
    const int rc = hr::devtools::runSelfTest(*cli.selfTest, cli.selfTestReport, base, hooks);
    game.reset();
    fs::remove_all(tmp, ec);
    return rc;
}

// --new-profile: the profile menu's create + save (Profile_Create (0x45e530), ProfileMenu_CommitName (0x44c400) name
// cheats, Profile_Save (0x45f630), Profile_SaveMaster (0x45fe20)) without opening a window. It becomes the current profile.
int createProfile(const std::string& name, const fs::path& gameDir, const hr::core::Vfs& vfs)
{
    std::string err;
    hr::game::GameData data;
    if (!data.load(vfs, err, hr::core::readGameOptions(gameDir, &vfs))) {
        hlog::error("game data: {}", err);
        return 1;
    }
    hr::game::Rng rng(static_cast<std::uint32_t>(std::time(nullptr)));
    hr::game::Career career(data, rng);
    const fs::path dir = hr::core::saveDir();
    std::error_code ec;
    fs::create_directories(dir, ec);
    hr::save::ProfileManager profiles(dir);
    profiles.loadMaster(&career);
    if (!profiles.create(name, career)) {
        hlog::error("--new-profile: all 8 profile slots are used");
        return 1;
    }
    if (!profiles.saveCurrent(career) || !profiles.saveMaster()) {
        hlog::error("--new-profile: cannot write {}", dir.string());
        return 1;
    }
    const auto& p = career.profile();
    std::printf("profile %d \"%s\": $%d, %d of 5 map locations, %zu cars -> %s\n", profiles.currentIndex() + 1,
                p.name().c_str(), p.money, career.selectableLocations(), p.cars.size(),
                profiles.profilePath(profiles.currentIndex()).string().c_str());
    return 0;
}

#ifdef _WIN32
// hotrod.exe is a GUI-subsystem program: print to the console it was started from (cmd, PowerShell) unless the
// output is redirected. The manifest makes the code page UTF-8; the CRT locale must agree for path conversions.
void initWindowsProcess()
{
    std::setlocale(LC_CTYPE, ".UTF8");
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    const bool redirected = out && out != INVALID_HANDLE_VALUE && GetFileType(out) != FILE_TYPE_UNKNOWN;
    if (!redirected && AttachConsole(ATTACH_PARENT_PROCESS)) {
        [[maybe_unused]] auto* o = std::freopen("CONOUT$", "w", stdout);
        [[maybe_unused]] auto* e = std::freopen("CONOUT$", "w", stderr);
    }
}
#endif

} // namespace

int main(int argc, char** argv)
{
    Cli cli;
#ifdef _WIN32
    initWindowsProcess();
#endif
    if (!parseCli(argc, argv, cli)) {
        usage();
        return 2;
    }
    if (cli.help) {
        usage();
        return 0;
    }
    if (cli.version) {
        std::printf("hotrod %s (native reimplementation of Hot Rod: American Street Drag)\n", HR_VERSION);
        return 0;
    }
    hlog::Level level = hlog::Level::Info;
    if (!hlog::parseLevel(cli.logLevel, level)) {
        std::fprintf(stderr, "invalid --log-level %s\n", cli.logLevel.c_str());
        return 2;
    }
    hlog::init({.level = level, .directory = hr::core::logDir()});
    hlog::installCrashHandler();
    hlog::info("hotrod {} starting; log {}", HR_VERSION, hlog::currentFile().string());

    hr::core::Settings settings;
    std::string err;
    const fs::path settingsPath = cli.settingsFile.value_or(hr::core::defaultSettingsPath());
    const auto loadWithOverrides = [&] {
        settings = {};
        if (!hr::core::loadSettings(settingsPath, settings, err)) hlog::warn("settings ignored: {}", err);
        if (!cli.renderer.empty()) settings.renderer.backend = cli.renderer;
        if (cli.width) settings.display.width = *cli.width;
        if (cli.height) settings.display.height = *cli.height;
        if (cli.mode) settings.display.mode = *cli.mode;
        if (cli.vsync) settings.renderer.vsync = *cli.vsync;
        if (cli.fpsLimit) settings.display.fpsLimit = *cli.fpsLimit;
        if (cli.validation) settings.renderer.validation = true;
    };
    loadWithOverrides();

    if (cli.importGame) {
        const auto remember = [&](const fs::path& dir) {
            hr::core::Settings stored; // without the CLI overrides
            if (!hr::core::loadSettings(settingsPath, stored, err)) stored = {};
            stored.gameDir = dir.string();
            if (!hr::core::saveSettings(settingsPath, stored, err)) hlog::warn("game folder not remembered: {}", err);
        };
        // An installed game (the folder holding resource.rod) is used in place; nothing is copied.
        if (std::error_code ec; fs::is_directory(*cli.importGame, ec) && hr::core::looksLikeGameDir(*cli.importGame)) {
            const fs::path dir = fs::absolute(*cli.importGame).lexically_normal();
            remember(dir);
            std::printf("Game folder: %s (saved in %s)\n", dir.string().c_str(), settingsPath.string().c_str());
            hlog::shutdown();
            return 0;
        }
        const fs::path dest = fs::absolute(cli.gameDir.value_or(hr::install::defaultImportDir())).lexically_normal();
        std::printf("Importing %s into %s ...\n", cli.importGame->string().c_str(), dest.string().c_str());
        std::string stage;
        const auto res = hr::install::importGame(*cli.importGame, dest, [&](std::string_view s, float) {
            if (s != stage) std::printf("  %s\n", (stage = s).c_str());
        });
        if (!res.ok) {
            hlog::error("import failed: {}", res.error);
            std::fprintf(stderr, "Import failed: %s\n", res.error.c_str());
            hlog::shutdown();
            return 1;
        }
        remember(dest);
        std::printf("Imported %zu files. Game folder: %s (saved in %s)\n", res.files, dest.string().c_str(), settingsPath.string().c_str());
        hlog::shutdown();
        return 0;
    }

    std::optional<fs::path> settingsGameDir;
    if (!settings.gameDir.empty()) settingsGameDir = fs::path(settings.gameDir);
    auto search = hr::core::findGameDir(cli.gameDir, settingsGameDir);
    // First launch: nothing configured or detected => native folder picker (skipped for explicit dirs and tests).
    if (!search.found && !cli.gameDir && !std::getenv("HR_GAME_DIR") && !cli.selfTest && !cli.checkData)
        if (auto picked = hr::app::pickGameDirInteractively(settings, settingsPath)) {
            search.found = picked;
            search.origin = "folder picker";
        }
    // Explicit CLI runs (including scripts and captures) still start directly.
    const bool showLauncher = cli.launcher || search.origin == "folder picker" || (argc == 1 && !settings.skipLauncher);
    int startScreen = -1;
    if (showLauncher && !cli.selfTest && !cli.checkData) {
        const auto choice = hr::app::runLauncher(settingsPath, search.found);
        if (choice == hr::launcher::Result::Quit) {
            hr::platform::shutdownSdl();
            hlog::shutdown();
            return 0;
        }
        if (choice == hr::launcher::Result::ConfigureControls) startScreen = 2; // controls screen (0x02)
        loadWithOverrides();
        settingsGameDir.reset();
        if (!settings.gameDir.empty()) settingsGameDir = fs::path(settings.gameDir);
        search = hr::core::findGameDir(cli.gameDir, settingsGameDir);
    }
    std::unique_ptr<hr::core::Vfs> vfs;
    if (!search.found) {
        hlog::error("Hot Rod game data not found. Install the original game (e.g. with Wine) and pass "
                   "--game-dir <folder containing resource.rod>, or set HR_GAME_DIR. Searched:");
        for (const auto& t : search.tried) hlog::error("  {}", t);
    } else {
        hlog::info("game dir {} (from {})", search.found->string(), search.origin);
        const auto report = hr::core::validateGameDir(*search.found, cli.checkData);
        for (const auto& w : report.warnings) hlog::warn("{}", w);
        for (const auto& i : report.info) hlog::info("{}", i);
        for (const auto& e : report.errors) hlog::error("{}", e);
        if (report.ok) {
            vfs = std::make_unique<hr::core::Vfs>();
            std::vector<fs::path> mods;
            for (const auto& m : settings.modDirs) mods.emplace_back(m);
            mods.push_back(hr::core::modsDir());
            if (!hr::core::mountGameVfs(*vfs, *search.found, mods, err)) {
                hlog::error("cannot mount game data: {}", err);
                vfs.reset();
            }
        }
    }
    if (cli.checkData) return vfs ? 0 : 1;
    if (!cli.newProfile.empty()) return vfs ? createProfile(cli.newProfile, *search.found, *vfs) : 1;

    int rc = 0;
    if (cli.selfTest) {
        if (!hr::platform::initSdl(err)) hlog::warn("{}", err);
        rc = runSelfTest(cli, settings, search.found.value_or(fs::path{}), vfs.get());
    } else if (!vfs) {
        rc = 1;
    } else if (!hr::platform::initSdl(err)) {
        hlog::error("{}", err);
        rc = 1;
    } else {
        rc = runGame(cli, settings, settingsPath, *search.found, *vfs, startScreen);
    }
    hr::platform::shutdownSdl();
    hlog::info("shutdown rc={}", rc);
    hlog::shutdown();
    return rc;
}
