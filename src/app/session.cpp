#include "app/session.h"

#include <SDL3/SDL.h>

#include "core/log.h"

namespace hr::app {

namespace hlog = core::log;
using render::Backend;

namespace {

Backend wanted(const core::Settings& s) { return s.renderer.backend == "opengl" ? Backend::OpenGL : Backend::Vulkan; }

} // namespace

render::InitOptions Session::initOptions(const core::Settings& s) const
{
    render::InitOptions o;
    o.vsync = s.renderer.vsync && !forceNoVsync;
    o.validation = s.renderer.validation;
    o.msaaSamples = s.renderer.msaa;
    o.anisotropy = s.renderer.anisotropy;
    o.uiSharp = s.renderer.uiFilter == "sharp";
    return o;
}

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
    auto r = render::createRenderer(b, window->handle(), opts, err);
    if (!r) {
        close();
        return false;
    }
    const auto& caps = r->capabilities();
    hlog::info("renderer {}: {} ({})", render::backendName(b), caps.deviceName, caps.driverVersion);
    front_.bind(std::move(r)); // re-uploads every texture/mesh the game already holds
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
    const render::InitOptions opts = initOptions(settings);
    const std::string& sel = settings.renderer.backend;
    const Backend first = wanted(settings);
    const Backend second = first == Backend::OpenGL ? Backend::Vulkan : Backend::OpenGL;
    bool ok = open(first, wd, opts, err);
    if (!ok) {
        hlog::warn("renderer {}: unavailable ({}), falling back to {}", sel, err, render::backendName(second));
        std::string err2;
        ok = open(second, wd, opts, err2);
        if (!ok) err += "; " + std::string(render::backendName(second)) + ": " + err2;
        else err.clear();
    }
    if (ok) {
        applied_ = settings;
        SDL_HideCursor(); // the menu draws menu\cursor.tga
        SDL_SetWindowMouseGrab(window->handle(), settings.input.confineMouse); // settings.json input.confineMouse
    }
    return ok;
}

bool Session::apply(core::Settings& s, std::string& err)
{
    if (!window || !front_.backendRenderer()) return restartSession(*this, s, err);
    const auto& a = applied_;
    // A failed backend keeps the fallback that runs: "vulkan" asked but OpenGL running is not a change by itself.
    const bool backendChange = s.renderer.backend != a.renderer.backend && wanted(s) != front_.backend();
    if (backendChange || s.display.display != a.display.display) return restartSession(*this, s, err);
    if (s.renderer.msaa != a.renderer.msaa || s.renderer.anisotropy != a.renderer.anisotropy ||
        s.renderer.uiFilter != a.renderer.uiFilter || s.renderer.validation != a.renderer.validation) {
#if HR_HAVE_RENDERERS
        // New backend of the same kind on the same window (no window flicker, fullscreen kept).
        const Backend b = front_.backend();
        const render::InitOptions opts = initOptions(s);
        front_.bind(nullptr);
        render::prepareWindowHints(b, opts);
        auto r = render::createRenderer(b, window->handle(), opts, err);
        if (!r) {
            hlog::error("renderer {}: {}; reopening", render::backendName(b), err);
            return restartSession(*this, s, err);
        }
        front_.bind(std::move(r));
        hlog::info("renderer {} recreated (msaa {}, anisotropy {}, menu scaling {})", render::backendName(b),
                   s.renderer.msaa, s.renderer.anisotropy, s.renderer.uiFilter);
#endif
    }
    platform::WindowMode m{};
    platform::parseWindowMode(s.display.mode, m);
    if (m != window->mode() || s.display.width != a.display.width || s.display.height != a.display.height) {
        if (!window->setMode(m, s.display.width, s.display.height, err)) return false;
        int w = 0, h = 0;
        window->pixelSize(w, h);
        front_.resize(w, h);
    }
    if (s.renderer.vsync != a.renderer.vsync) front_.setVsync(s.renderer.vsync && !forceNoVsync);
    if (s.input.confineMouse != a.input.confineMouse) SDL_SetWindowMouseGrab(window->handle(), s.input.confineMouse);
    applied_ = s;
    return true;
}

bool restartSession(Session& s, core::Settings& settings, std::string& error)
{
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
    return true;
}

} // namespace hr::app
