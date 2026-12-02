// hotrod: native reimplementation of Hot Rod: American Street Drag (2003).
#include <charconv>
#include <format>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>

#include <unistd.h>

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
#include "input/selftest_ops.h"
#include "save/selftest_ops.h"
#include "core/settings.h"
#include "core/vfs.h"
#include "devtools/selftest.h"
#include "app/first_launch.h"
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
        "  --screenshot-after <frames> <file.png>   render, save a screenshot and exit\n"
        "  --self-test <scenario.json> [--self-test-report <report.json>]\n"
        "  --check-data                    validate the game folder (full CRC) and exit\n"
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

// Window + renderer of one backend.
class Session final : public hr::devtools::BackendSession {
public:
    std::unique_ptr<hr::platform::Window> window;
    std::unique_ptr<hr::render::IRenderer> renderer_;

    ~Session() override
    {
        renderer_.reset();
        window.reset();
    }
    hr::render::IRenderer* renderer() override { return renderer_.get(); }
    void pixelSize(int& w, int& h) const { window->pixelSize(w, h); }
};

std::unique_ptr<Session> openSession([[maybe_unused]] Backend b, [[maybe_unused]] const hr::platform::WindowDesc& wdIn,
                                     [[maybe_unused]] const hr::render::InitOptions& opts, std::string& err)
{
#if HR_HAVE_RENDERERS
    auto s = std::make_unique<Session>();
    hr::platform::WindowDesc wd = wdIn;
    wd.backendFlags = hr::render::requiredWindowFlags(b);
    hr::render::prepareWindowHints(b, opts);
    s->window = hr::platform::Window::create(wd, err);
    if (!s->window) return nullptr;
    s->renderer_ = hr::render::createRenderer(b, s->window->handle(), opts, err);
    if (!s->renderer_) return nullptr;
    const auto& caps = s->renderer_->capabilities();
    hlog::info("renderer {}: {} ({})", hr::render::backendName(b), caps.deviceName, caps.driverVersion);
    return s;
#else
    err = "this build has no renderer backends (hr_render_gl/hr_render_vk were not available at configure time)";
    return nullptr;
#endif
}

// "auto": Vulkan when a device + swapchain come up, else OpenGL (reason logged).
std::unique_ptr<Session> openPreferred(const std::string& sel, const hr::platform::WindowDesc& wd,
                                       const hr::render::InitOptions& opts, std::string& err)
{
    if (sel == "opengl") return openSession(Backend::OpenGL, wd, opts, err);
    if (sel == "vulkan") return openSession(Backend::Vulkan, wd, opts, err);
    if (auto s = openSession(Backend::Vulkan, wd, opts, err)) return s;
    hlog::warn("auto renderer: Vulkan unavailable ({}), falling back to OpenGL", err);
    err.clear();
    return openSession(Backend::OpenGL, wd, opts, err);
}

// Window/renderer from settings (start-up and the display screen's restart).
std::unique_ptr<Session> openFromSettings(const hr::core::Settings& settings, std::string& err)
{
    hr::platform::WindowDesc wd;
    wd.width = settings.display.width;
    wd.height = settings.display.height;
    wd.display = settings.display.display;
    hr::platform::parseWindowMode(settings.display.mode, wd.mode);
    hr::render::InitOptions opts;
    opts.vsync = settings.renderer.vsync;
    opts.validation = settings.renderer.validation;
    opts.msaaSamples = settings.renderer.msaa;
    opts.anisotropy = settings.renderer.anisotropy;
    auto s = openPreferred(settings.renderer.backend, wd, opts, err);
    if (s) SDL_HideCursor(); // the menu draws menu\cursor.tga
    return s;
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

int runGame(const Cli& cli, hr::core::Settings& settings, const fs::path& settingsPath, const fs::path& gameDir,
            const hr::core::Vfs& vfs)
{
    std::string err;
    hr::app::GameApp game(vfs, settings, appConfig(settings, settingsPath, gameDir));
    registerModuleScreens();
    if (!game.init(err)) {
        hlog::error("cannot start the menus: {}", err);
        return 1;
    }
    auto session = openFromSettings(settings, err);
    if (!session) {
        hlog::error("cannot initialise renderer: {}", err);
        return 1;
    }
    game.attach(session->renderer());

    hr::platform::EventPump pump;
    pump.subscribe([&](const SDL_Event& e) {
        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) session->renderer()->resize(e.window.data1, e.window.data2);
        game.handleEvent(e);
    });
    auto& sv = game.services();
    sv.quit = [&] { pump.requestQuit(); };
    sv.applyVideo = [&](std::string& error) {
        // Renderer restart: free every GPU object, destroy window + renderer, reopen from the new settings.
        game.detach();
        session.reset();
        session = openFromSettings(settings, error);
        if (!session) {
            hlog::error("display settings failed ({}); reverting to OpenGL windowed 1024x768", error);
            settings.renderer.backend = "opengl";
            settings.display.mode = "windowed";
            settings.display.width = 1024;
            settings.display.height = 768;
            std::string e2;
            session = openFromSettings(settings, e2);
            if (!session) {
                hlog::error("cannot reopen a window: {}", e2);
                pump.requestQuit();
                return false;
            }
        }
        game.attach(session->renderer());
        return true;
    };

    hr::platform::FixedStepLoop loop(settings.display.simHz);
    loop.setFpsLimit(settings.display.fpsLimit);
    int rc = 0;
    bool done = false;
    double last = hr::platform::nowSeconds();
    loop.run({
        .pump = [&] { return pump.poll() && !done && session; },
        .update = [&](double) { game.tick(); },
        .render =
            [&](double) {
                const double now = hr::platform::nowSeconds();
                int w = 0, h = 0;
                session->pixelSize(w, h);
                game.frame(now - last, w, h);
                last = now;
                if (session && cli.screenshotFrames > 0 && static_cast<int>(loop.frames()) + 1 >= cli.screenshotFrames) {
                    if (!saveScreenshot(*session->renderer(), cli.screenshotPath)) rc = 1;
                    done = true;
                }
            },
    });
    game.shutdown();
    game.detach();
    hlog::info("exit after {} frames", loop.frames());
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
        return openSession(b, wd, opts, err);
    };
    hr::platform::EventPump pump;
    if (game) pump.subscribe([&](const SDL_Event& e) { game->handleEvent(e); });
    hooks.prepare = [&](hr::devtools::Context& ctx) {
        ctx.pumpEvents = [&pump] { pump.poll(); };
        auto* s = dynamic_cast<Session*>(ctx.session);
        if (!game || !s) return;
        game->attach(s->renderer());
        ctx.set<hr::ui::MenuSystem>(&game->menu());
        ctx.set<hr::input::InputSystem>(&game->input());
        ctx.drawFrame = [s, g = game.get()](hr::render::IRenderer&) {
            int w = 0, h = 0;
            s->pixelSize(w, h);
            g->tick();
            g->frame(1.0 / 60.0, w, h); // fixed step: deterministic screenshots
        };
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

} // namespace

int main(int argc, char** argv)
{
    Cli cli;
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
    if (!hr::core::loadSettings(settingsPath, settings, err)) hlog::warn("settings ignored: {}", err);
    if (!cli.renderer.empty()) settings.renderer.backend = cli.renderer;
    if (cli.width) settings.display.width = *cli.width;
    if (cli.height) settings.display.height = *cli.height;
    if (cli.mode) settings.display.mode = *cli.mode;
    if (cli.vsync) settings.renderer.vsync = *cli.vsync;
    if (cli.fpsLimit) settings.display.fpsLimit = *cli.fpsLimit;
    if (cli.validation) settings.renderer.validation = true;

    std::optional<fs::path> settingsGameDir;
    if (!settings.gameDir.empty()) settingsGameDir = fs::path(settings.gameDir);
    auto search = hr::core::findGameDir(cli.gameDir, settingsGameDir);
    // First launch: nothing configured or detected => native folder picker (skipped for explicit dirs and tests).
    if (!search.found && !cli.gameDir && !std::getenv("HR_GAME_DIR") && !cli.selfTest && !cli.checkData)
        if (auto picked = hr::app::pickGameDirInteractively(settings, settingsPath)) {
            search.found = picked;
            search.origin = "folder picker";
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
        rc = runGame(cli, settings, settingsPath, *search.found, *vfs);
    }
    hr::platform::shutdownSdl();
    hlog::info("shutdown rc={}", rc);
    hlog::shutdown();
    return rc;
}
