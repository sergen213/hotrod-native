#include "app/session.h"

#include <SDL3/SDL.h>

#include "app/game_app.h"
#include "core/log.h"

namespace hr::app {

namespace hlog = core::log;
using render::Backend;

bool Session::open([[maybe_unused]] Backend b, [[maybe_unused]] const platform::WindowDesc& wdIn,
                   [[maybe_unused]] const render::InitOptions& opts, std::string& err)
{
    close();
#if HR_HAVE_RENDERERS
    platform::WindowDesc wd = wdIn;
    wd.backendFlags = render::requiredWindowFlags(b);
    render::prepareWindowHints(b, opts);
    window = platform::Window::create(wd, err);
    if (!window) return false;
    renderer_ = render::createRenderer(b, window->handle(), opts, err);
    if (!renderer_) {
        close();
        return false;
    }
    const auto& caps = renderer_->capabilities();
    hlog::info("renderer {}: {} ({})", render::backendName(b), caps.deviceName, caps.driverVersion);
    return true;
#else
    err = "this build has no renderer backends (hr_render_gl/hr_render_vk were not available at configure time)";
    return false;
#endif
}

bool Session::openFromSettings(const core::Settings& settings, std::string& err)
{
    platform::WindowDesc wd;
    wd.width = settings.display.width;
    wd.height = settings.display.height;
    wd.display = settings.display.display;
    wd.hidden = hidden;
    platform::parseWindowMode(settings.display.mode, wd.mode);
    render::InitOptions opts;
    opts.vsync = settings.renderer.vsync && !forceNoVsync;
    opts.validation = settings.renderer.validation;
    opts.msaaSamples = settings.renderer.msaa;
    opts.anisotropy = settings.renderer.anisotropy;
    const std::string& sel = settings.renderer.backend;
    const Backend first = sel == "opengl" ? Backend::OpenGL : Backend::Vulkan;
    const Backend second = first == Backend::OpenGL ? Backend::Vulkan : Backend::OpenGL;
    bool ok = open(first, wd, opts, err);
    if (!ok) {
        hlog::warn("renderer {}: unavailable ({}), falling back to {}", sel, err, render::backendName(second));
        std::string err2;
        ok = open(second, wd, opts, err2);
        if (!ok) err += "; " + std::string(render::backendName(second)) + ": " + err2;
        else err.clear();
    }
    if (ok) SDL_HideCursor(); // the menu draws menu\cursor.tga
    return ok;
}

bool restartSession(Session& s, GameApp& game, core::Settings& settings, std::string& error)
{
    game.detach(); // every GPU object of the game goes while the old renderer still exists
    s.close();
    if (!s.openFromSettings(settings, error)) {
        hlog::error("display settings failed ({}); reverting to OpenGL windowed 1024x768", error);
        settings.renderer.backend = "opengl";
        settings.display.mode = "windowed";
        settings.display.width = 1024;
        settings.display.height = 768;
        std::string e2;
        if (!s.openFromSettings(settings, e2)) {
            error += "; " + e2;
            return false;
        }
    }
    game.attach(s.renderer());
    return true;
}

} // namespace hr::app
