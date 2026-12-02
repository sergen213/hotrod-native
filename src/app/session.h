// Window + renderer of the executable ("session"): opened from settings at start-up, restarted in place by the
// Display screen (applyVideo), self-test backends and the display self-test ops.
#pragma once

#include <memory>
#include <string>

#include "core/settings.h"
#include "devtools/selftest.h"
#include "platform/platform.h"
#include "render/renderer.h"

namespace hr::app {

class GameApp;

class Session final : public devtools::BackendSession {
public:
    std::unique_ptr<platform::Window> window;
    std::unique_ptr<render::IRenderer> renderer_;
    bool hidden = false;       // self-tests: hidden window, never presented
    bool forceNoVsync = false; // self-tests: hidden windows get no presentation feedback

    ~Session() override { close(); }
    render::IRenderer* renderer() override { return renderer_.get(); }
    void pixelSize(int& w, int& h) const { window->pixelSize(w, h); }
    void close()
    {
        renderer_.reset();
        window.reset();
    }
    // Opens one backend; false (session closed, error filled) when it cannot start.
    bool open(render::Backend b, const platform::WindowDesc& wd, const render::InitOptions& opts, std::string& err);
    // Window/renderer from settings. "auto" = Vulkan, else OpenGL; an explicit backend that cannot start falls back
    // to the other one (reason logged).
    bool openFromSettings(const core::Settings& settings, std::string& err);
};

// Display-screen restart (applyVideo): frees every GPU object of the game, reopens the session from the current
// settings and re-attaches the game. When the new settings fail, reverts to OpenGL windowed 1024x768.
bool restartSession(Session& s, GameApp& game, core::Settings& settings, std::string& error);

// Self-test ops that drive the session: display_resize, display_mode, display_apply, display_minimize,
// display_restore, display_keep, display_expect_layout, display_compare_center, display_renderer_cycle,
// expect_validation_clean.
void registerDisplaySelfTestOps(GameApp* game);

} // namespace hr::app
