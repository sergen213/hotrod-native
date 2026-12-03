// Window + renderer of the executable ("session"): opened from settings at start-up, changed live by Options > Video
// (apply), self-test backends and the display self-test ops. renderer() is a render::SwappableRenderer: its backend
// can be replaced (OpenGL <-> Vulkan, MSAA, anisotropy, menu scaling, device lost) while every texture/mesh handle the
// game holds stays valid, so menus and a running race keep their state.
#pragma once

#include <memory>
#include <string>

#include "core/settings.h"
#include "devtools/selftest.h"
#include "platform/platform.h"
#include "render/renderer.h"
#include "render/swappable_renderer.h"

namespace hr::app {

class GameApp;

class Session final : public devtools::BackendSession {
public:
    std::unique_ptr<platform::Window> window;
    bool hidden = false;       // self-tests: hidden window, never presented
    bool forceNoVsync = false; // self-tests: hidden windows get no presentation feedback

    ~Session() override { close(); }
    // The game's renderer (stable for the session's lifetime); null while no backend is open.
    render::IRenderer* renderer() override { return front_.backendRenderer() ? &front_ : nullptr; }
    const render::SwappableRenderer& swappable() const { return front_; }
    void pixelSize(int& w, int& h) const { window->pixelSize(w, h); }
    // Destroys the backend and the window; recorded resources stay (a later open re-uploads them).
    void close()
    {
        front_.bind(nullptr);
        window.reset();
    }
    // Opens one backend in a new window; false (session closed, error filled) when it cannot start.
    bool open(render::Backend b, const platform::WindowDesc& wd, const render::InitOptions& opts, std::string& err);
    // Window/renderer from settings. "auto" = Vulkan, else OpenGL; an explicit backend that cannot start falls back
    // to the other one (reason logged).
    bool openFromSettings(const core::Settings& settings, std::string& err);
    // Applies changed video settings to the running session with the least work: window mode/size, vsync and mouse
    // confinement on the live window; MSAA, anisotropy, menu scaling and validation by a new backend on the same
    // window; a backend or display change by a new window + backend. False (error filled) when nothing could open;
    // on a failed reopen it falls back like restartSession.
    bool apply(core::Settings& settings, std::string& err);

private:
    render::InitOptions initOptions(const core::Settings& s) const;

    render::SwappableRenderer front_;
    core::Settings applied_; // what the open window/backend were made from
};

// Full restart (device lost, display self-tests): reopens window + backend from the current settings; the game's GPU
// resources are re-uploaded. When the new settings fail, reverts to OpenGL windowed 1024x768.
bool restartSession(Session& s, core::Settings& settings, std::string& error);

// Self-test ops that drive the session: display_resize, display_mode, display_apply, display_minimize,
// display_restore, display_keep, display_expect_layout, display_compare_center, display_renderer_cycle,
// expect_validation_clean.
void registerDisplaySelfTestOps(GameApp* game);

} // namespace hr::app
