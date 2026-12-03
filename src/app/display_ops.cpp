// Display self-test ops (tests/selftest/display_*.json): live resize, window modes, minimise, renderer restarts
// (the Display screen's applyVideo path), aspect-ratio layout assertions and GPU validation checks.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <format>
#include <cstring>
#include <chrono>
#include <map>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#endif
#if __has_include(<renderdoc_app.h>)
#include <renderdoc_app.h>
#endif

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "app/game_app.h"
#include "app/session.h"
#include "audio/mixer.h"
#include "physics/vehicle.h"
#include "race/race_mode.h"
#include "render/canvas.h"
#include "ui/menu.h"
#if HR_HAVE_RENDERERS
#include "render_gl/gl_renderer.h"
#include "render_vk/vk_renderer.h"
#endif

namespace hr::app {

namespace {

using devtools::Context;
using devtools::StepResult;
using nlohmann::json;

GameApp* g_game = nullptr;

struct Kept {
    std::vector<std::uint8_t> rgba;
    int w = 0, h = 0;
};
std::map<std::string, Kept>& kept()
{
    static std::map<std::string, Kept> k;
    return k;
}

Session* sessionOf(Context& c) { return dynamic_cast<Session*>(c.session); }

void pump(Context& c)
{
    if (c.pumpEvents) c.pumpEvents();
}

double rssMb()
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    const double bytes = GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc) ? double(pmc.WorkingSetSize) : 0.0;
    return bytes / (1024.0 * 1024.0);
#else
    long pages = 0, resident = 0;
    if (FILE* f = std::fopen("/proc/self/statm", "r")) {
        if (std::fscanf(f, "%ld %ld", &pages, &resident) != 2) resident = 0;
        std::fclose(f);
    }
    return static_cast<double>(resident) * static_cast<double>(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0);
#endif
}

std::uint32_t validationMessages()
{
#if HR_HAVE_RENDERERS
    return render::vk::validationMessageCount() + render::gl::debugMessageCount();
#else
    return 0;
#endif
}

// Window pixel size must match the frame just read back.
StepResult framesAt(Context& c, int frames, std::string_view what)
{
    auto* s = sessionOf(c);
    if (auto r = c.renderFrames(frames); !r.ok) return r;
    int pw = 0, ph = 0;
    s->pixelSize(pw, ph);
    if (c.lastWidth != pw || c.lastHeight != ph)
        return StepResult::fail(std::format("{}: frame {}x{} but window pixels {}x{}", what, c.lastWidth, c.lastHeight, pw, ph));
    return StepResult::pass(std::format("{}: {}x{} px", what, pw, ph));
}

StepResult opResize(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !s->window) return StepResult::fail("no session");
    const int w = a.at("width").get<int>(), h = a.at("height").get<int>();
    SDL_Window* win = s->window->handle();
    if (!SDL_SetWindowSize(win, w, h)) return StepResult::fail(std::format("SDL_SetWindowSize: {}", SDL_GetError()));
    SDL_SyncWindow(win);
    pump(c);
    auto r = framesAt(c, a.value("frames", 3), "resize");
    if (!r.ok) return r;
    const float density = SDL_GetWindowPixelDensity(win);
    const int ew = static_cast<int>(std::lround(w * density)), eh = static_cast<int>(std::lround(h * density));
    if (std::abs(c.lastWidth - ew) > 1 || std::abs(c.lastHeight - eh) > 1)
        return StepResult::fail(std::format("asked {}x{} (density {}), got {}x{}", w, h, density, c.lastWidth, c.lastHeight));
    return StepResult::pass(std::format("{} density {}", r.message, density));
}

StepResult opMode(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !s->window) return StepResult::fail("no session");
    platform::WindowMode m{};
    if (!platform::parseWindowMode(a.at("mode").get<std::string>(), m)) return StepResult::fail("bad mode");
    std::string err;
    if (!s->window->setMode(m, a.value("width", 1024), a.value("height", 768), err)) return StepResult::fail(err);
    pump(c);
    auto r = framesAt(c, a.value("frames", 3), platform::windowModeName(m));
    if (!r.ok) return r;
    if ((a.contains("expect_width") && c.lastWidth != a["expect_width"].get<int>()) ||
        (a.contains("expect_height") && c.lastHeight != a["expect_height"].get<int>()))
        return StepResult::fail(r.message + ", unexpected size");
    const bool fs = SDL_GetWindowFlags(s->window->handle()) & SDL_WINDOW_FULLSCREEN;
    if (fs != (m != platform::WindowMode::Windowed)) return StepResult::fail(r.message + ", fullscreen flag mismatch");
    return r;
}

StepResult opApply(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !g_game || !c.settings) return StepResult::fail("display_apply needs the game and a session");
    auto& st = *c.settings;
    // Defaults: the running backend and window mode (a "both" scenario keeps each run on its own backend).
    st.renderer.backend = a.value("backend", std::string(render::backendName(c.renderer->backend())));
    st.display.mode = a.value("mode", std::string(platform::windowModeName(s->window->mode())));
    st.display.width = a.value("width", c.lastWidth > 0 ? c.lastWidth : st.display.width);
    st.display.height = a.value("height", c.lastHeight > 0 ? c.lastHeight : st.display.height);
    st.renderer.validation = a.value("validation", st.renderer.validation);
    st.renderer.anisotropy = a.value("anisotropy", st.renderer.anisotropy);
    st.renderer.msaa = a.value("msaa", st.renderer.msaa);
    st.renderer.fogDistance = a.value("fog_distance", st.renderer.fogDistance);
    st.renderer.uiFilter = a.value("ui_filter", st.renderer.uiFilter);
    st.renderer.shadows = a.value("shadows", st.renderer.shadows);
    st.renderer.timeOfDay = a.value("time_of_day", st.renderer.timeOfDay);
    st.display.hudLayout = a.value("hud_layout", st.display.hudLayout);
    st.renderer.vsync = a.value("vsync", st.renderer.vsync);
    st.display.fpsLimit = a.value("fps_limit", st.display.fpsLimit);
    st.input.confineMouse = a.value("confine_mouse", st.input.confineMouse);
    // live: Session::apply (Options > Video, least work); else a full window + backend restart. Either way the GPU
    // objects of the game and of earlier ops stay valid (SwappableRenderer re-uploads them).
    std::string err;
    if (a.value("live", false) ? !s->apply(st, err) : !restartSession(*s, st, err)) return StepResult::fail(err);
    c.renderer = s->renderer();
    const std::string used(render::backendName(c.renderer->backend()));
    if (a.contains("expect_backend") && used != a["expect_backend"].get<std::string>())
        return StepResult::fail("renderer " + used + " started instead of " + a["expect_backend"].get<std::string>());
    auto r = framesAt(c, a.value("frames", 3), used);
    if (r.ok)
        r.message += std::format(" | kept {} textures, {} meshes, {:.1f} MB", s->swappable().liveTextures(),
                                 s->swappable().liveMeshes(), static_cast<double>(s->swappable().keptBytes()) / 1048576.0);
    return r;
}

StepResult opMinimize(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !s->window) return StepResult::fail("no session");
    SDL_Window* win = s->window->handle();
    const bool minimize = a.value("minimize", true);
    if (minimize) SDL_MinimizeWindow(win);
    else SDL_RestoreWindow(win);
    SDL_SyncWindow(win);
    pump(c);
    const bool flag = SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED;
    // xdg-shell has no "unminimize" request: on Wayland only the compositor (user) restores a minimised window.
    if (!minimize && flag && std::string_view(SDL_GetCurrentVideoDriver()) == "wayland")
        return StepResult::pass("wayland: restore is compositor-driven, not scriptable (verified under X11)");
    if (flag != minimize) return StepResult::fail(std::format("minimized flag {} after {}", flag, minimize ? "minimize" : "restore"));
    // The game keeps running; the renderer must skip frames while minimised and draw again after restore.
    for (int i = 0; i < 3; ++i) {
        pump(c);
        c.drawFrame(*c.renderer);
    }
    const bool drew = c.renderer->beginFrame({0, 0, 0, 1});
    if (drew) c.renderer->endFrame();
    if (drew == minimize) return StepResult::fail(std::format("beginFrame {} while {}", drew, minimize ? "minimized" : "restored"));
    if (!minimize) return framesAt(c, 3, "restored");
    return StepResult::pass("frames skipped while minimized");
}

// The running session: {"backend": "opengl|vulkan", "mode": "windowed|fullscreen|borderless"} (each optional).
StepResult opExpect(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !s->window || !c.renderer) return StepResult::fail("no session");
    const std::string be(render::backendName(c.renderer->backend())), mode(platform::windowModeName(s->window->mode()));
    const std::string msg = std::format("{} {}", be, mode);
    if ((a.contains("backend") && a["backend"].get<std::string>() != be) || (a.contains("mode") && a["mode"].get<std::string>() != mode))
        return StepResult::fail(msg);
    return StepResult::pass(msg);
}

StepResult opKeep(Context& c, const json& a)
{
    if (c.lastFrame.empty()) return StepResult::fail("no frame");
    kept()[a.at("name").get<std::string>()] = {c.lastFrame, c.lastWidth, c.lastHeight};
    return StepResult::pass(std::format("{}x{}", c.lastWidth, c.lastHeight));
}

// The kept frame must equal the centre of the current frame (Hor+ 3D, 4:3 HUD, pillarboxed menus).
StepResult opCompareCenter(Context& c, const json& a)
{
    const auto it = kept().find(a.at("name").get<std::string>());
    if (it == kept().end()) return StepResult::fail("nothing kept under that name");
    const Kept& k = it->second;
    if (k.w > c.lastWidth || k.h > c.lastHeight) return StepResult::fail("kept frame larger than the current one");
    const int ox = (c.lastWidth - k.w) / 2, oy = (c.lastHeight - k.h) / 2;
    std::vector<std::uint8_t> crop(static_cast<std::size_t>(k.w) * k.h * 4);
    for (int y = 0; y < k.h; ++y)
        std::copy_n(&c.lastFrame[(static_cast<std::size_t>(y + oy) * c.lastWidth + ox) * 4], static_cast<std::size_t>(k.w) * 4,
                    &crop[static_cast<std::size_t>(y) * k.w * 4]);
    // mask_canvas: [[x, y, w, h], ...] 800x600 canvas rects left out (animated content, e.g. the garage turntable);
    // only_canvas: compare only inside these rects. Statistics cover the compared pixels only.
    const render::Rect fit = render::fitCanvas({ui::kCanvasW, ui::kCanvasH}, k.w, k.h);
    std::vector<char> use(static_cast<std::size_t>(k.w) * k.h, a.contains("only_canvas") ? 0 : 1);
    const auto mark = [&](const json& rects, char v) {
        const float sx = static_cast<float>(fit.w) / ui::kCanvasW, sy = static_cast<float>(fit.h) / ui::kCanvasH;
        for (const auto& m : rects) {
            const int x0 = fit.x + static_cast<int>(m[0].get<float>() * sx), y0 = fit.y + static_cast<int>(m[1].get<float>() * sy);
            const int x1 = std::min(k.w, x0 + static_cast<int>(std::ceil(m[2].get<float>() * sx)) + 1);
            const int y1 = std::min(k.h, y0 + static_cast<int>(std::ceil(m[3].get<float>() * sy)) + 1);
            for (int y = std::max(y0, 0); y < y1; ++y)
                for (int x = std::max(x0, 0); x < x1; ++x) use[static_cast<std::size_t>(y) * k.w + x] = v;
        }
    };
    mark(a.value("only_canvas", json::array()), 1);
    mark(a.value("mask_canvas", json::array()), 0);
    std::vector<std::uint8_t> pa, pb;
    for (std::size_t i = 0; i < use.size(); ++i)
        if (use[i]) {
            pa.insert(pa.end(), &crop[i * 4], &crop[i * 4 + 4]);
            pb.insert(pb.end(), &k.rgba[i * 4], &k.rgba[i * 4 + 4]);
        }
    const int n = static_cast<int>(pa.size() / 4);
    const auto d = devtools::compareRgba(pa, n, 1, pb, n, 1);
    const std::string msg = std::format("centre {}x{} at +{}+{}: rmse {:.3f} psnr {:.2f} dB max {:.0f}", k.w, k.h, ox, oy,
                                        d.rmse, d.psnr, d.maxAbs);
    if (a.value("expect_different", false))
        return d.rmse >= a.value("min_rmse", 1.0) ? StepResult::pass(msg) : StepResult::fail(msg + " (expected a difference)");
    return d.rmse <= a.value("max_rmse", 1.0) && d.psnr >= a.value("min_psnr", 0.0) ? StepResult::pass(msg)
                                                                                      : StepResult::fail(msg);
}

// pillarbox/letterbox: outside the aspect-fitted rect is black, the content reaches every edge of the rect.
// fill: the frame has content up to every window edge (3D views).
StepResult opExpectLayout(Context& c, const json& a)
{
    if (c.lastFrame.empty()) return StepResult::fail("no frame");
    const int W = c.lastWidth, H = c.lastHeight, blackMax = a.value("black_max", 8);
    const auto px = [&](int x, int y) {
        const std::uint8_t* p = &c.lastFrame[(static_cast<std::size_t>(y) * W + x) * 4];
        return std::max({p[0], p[1], p[2]});
    };
    // Fraction of non-black pixels along a column or row.
    const auto colLit = [&](int x, int y0, int y1) {
        int n = 0;
        for (int y = y0; y < y1; ++y) n += px(x, y) > blackMax;
        return static_cast<double>(n) / std::max(y1 - y0, 1);
    };
    const auto rowLit = [&](int y, int x0, int x1) {
        int n = 0;
        for (int x = x0; x < x1; ++x) n += px(x, y) > blackMax;
        return static_cast<double>(n) / std::max(x1 - x0, 1);
    };
    const double minLit = a.value("min_edge_lit", 0.2);
    const std::string expect = a.value("expect", "pillarbox");
    if (expect == "fill") {
        const double l = colLit(0, 0, H), r = colLit(W - 1, 0, H), t = rowLit(0, 0, W), b = rowLit(H - 1, 0, W);
        const std::string msg = std::format("{}x{} edges lit l {:.2f} r {:.2f} t {:.2f} b {:.2f}", W, H, l, r, t, b);
        return std::min({l, r, t, b}) >= minLit ? StepResult::pass(msg) : StepResult::fail(msg);
    }
    const glm::vec2 canvas{a.value("canvas_w", 800.0f), a.value("canvas_h", 600.0f)};
    const render::Rect fit = render::fitCanvas(canvas, W, H);
    int stray = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if ((x < fit.x || x >= fit.x + fit.w || y < fit.y || y >= fit.y + fit.h) && px(x, y) > blackMax) ++stray;
    const double l = colLit(fit.x, fit.y, fit.y + fit.h), r = colLit(fit.x + fit.w - 1, fit.y, fit.y + fit.h),
                 t = rowLit(fit.y, fit.x, fit.x + fit.w), b = rowLit(fit.y + fit.h - 1, fit.x, fit.x + fit.w);
    const std::string msg = std::format("{}x{}: canvas rect {}x{}+{}+{}, {} lit pixels outside, edges lit l {:.2f} r {:.2f} "
                                        "t {:.2f} b {:.2f}",
                                        W, H, fit.w, fit.h, fit.x, fit.y, stray, l, r, t, b);
    if (stray > 0 || std::min({l, r, t, b}) < minLit) return StepResult::fail(msg);
    // Scale must be uniform (no stretching): the rect keeps the canvas aspect within one pixel.
    if (std::abs(fit.w * canvas.y - fit.h * canvas.x) > std::max(canvas.x, canvas.y)) return StepResult::fail(msg + ", stretched");
    return StepResult::pass(msg);
}

// Real SDL mouse motion in window (logical) coordinates must land on the same canvas point at any size/density.
StepResult opMouse(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    auto* m = c.get<ui::MenuSystem>();
    if (!s || !m) return StepResult::fail("needs the menus and a session");
    SDL_Window* win = s->window->handle();
    int lw = 0, lh = 0;
    SDL_GetWindowSize(win, &lw, &lh);
    const int cx = a.at("x").get<int>(), cy = a.at("y").get<int>();
    const render::Rect fit = render::fitCanvas({ui::kCanvasW, ui::kCanvasH}, lw, lh);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = SDL_GetWindowID(win);
    e.motion.x = static_cast<float>(fit.x) + (static_cast<float>(cx) + 0.5f) * static_cast<float>(fit.w) / ui::kCanvasW;
    e.motion.y = static_cast<float>(fit.y) + (static_cast<float>(cy) + 0.5f) * static_cast<float>(fit.h) / ui::kCanvasH;
    m->handleEvent(e);
    const std::string msg = std::format("window {}x{} logical (density {}): ({:.1f},{:.1f}) -> canvas ({},{})", lw, lh,
                                        SDL_GetWindowPixelDensity(win), e.motion.x, e.motion.y, m->mouseX(), m->mouseY());
    if (m->mouseX() != cx || m->mouseY() != cy) return StepResult::fail(msg);
    return StepResult::pass(msg);
}

// Repeated renderer restarts (GL <-> VK, the Display screen's path): no RSS growth beyond the limit, validation clean.
StepResult opRendererCycle(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !g_game || !c.settings) return StepResult::fail("needs the game and a session");
    const int n = a.value("n", 6), frames = a.value("frames", 10);
    const double maxGrowth = a.value("max_rss_growth_mb", 32.0);
    const std::uint32_t v0 = validationMessages();
    double warm = 0.0, last = 0.0;
    std::string seq;
    for (int i = 0; i < n; ++i) {
        const bool gl = c.renderer->backend() == render::Backend::OpenGL;
        json step = {{"backend", gl ? "vulkan" : "opengl"}, {"expect_backend", gl ? "vulkan" : "opengl"}, {"frames", frames}};
        step["live"] = a.value("live", false);
        if (auto r = opApply(c, step); !r.ok) return StepResult::fail(std::format("cycle {}: {}", i, r.message));
        seq += gl ? "VK " : "GL ";
        last = rssMb();
        if (i == 1) warm = last; // both backends loaded once (driver libraries, shader caches)
    }
    const std::uint32_t v = validationMessages() - v0;
    const std::string msg = std::format("{}| RSS warm {:.1f} MB, end {:.1f} MB (+{:.1f}), validation messages {}", seq, warm,
                                        last, last - warm, v);
#if defined(__SANITIZE_ADDRESS__)
    constexpr bool kAsan = true; // ASan's free quarantine inflates RSS; LSan reports real leaks in that build
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
    constexpr bool kAsan = true;
#else
    constexpr bool kAsan = false;
#endif
#else
    constexpr bool kAsan = false;
#endif
    if (!kAsan && n > 2 && last - warm > maxGrowth) return StepResult::fail(msg + " (leak)");
    if (v) return StepResult::fail(msg);
    return StepResult::pass(msg);
}

// display.pauseOnFocusLoss / input.confineMouse through the real event path: window focus events pushed into SDL's
// queue during a running race. Paused: the sim ticks, the race clock and the audio mixer stand still while unfocused
// and resume exactly (no catch-up) afterwards; the mouse grab follows confineMouse and the focus.
StepResult opFocus(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    race::RaceMode* r = g_game ? g_game->race() : nullptr;
    if (!s || !s->window || !r || !c.settings || !c.renderer) return StepResult::fail("needs a session and a running race");
    const bool pause = a.value("pause", true), confine = a.value("confine", true);
    const int frames = a.value("frames", 20);
    const auto wait = std::chrono::milliseconds(a.value("wait_ms", 300));
    c.settings->display.pauseOnFocusLoss = pause;
    c.settings->input.confineMouse = confine;
    SDL_Window* win = s->window->handle();
    // The grab the game asked for (SDL_GetWindowMouseGrab also needs the compositor's real focus, which a hidden or
    // background test window does not get; SDL applies the request whenever the window has the focus).
    auto grabbed = [&] { return platform::mouseGrabRequested(win); };
    auto focus = [&](bool gained) {
        SDL_Event e{};
        e.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
        e.window.timestamp = SDL_GetTicksNS();
        e.window.windowID = SDL_GetWindowID(win);
        SDL_PushEvent(&e);
        pump(c);
    };
    auto draw = [&](int n) {
        for (int i = 0; i < n; ++i) {
            pump(c);
            c.drawFrame(*c.renderer);
        }
    };
    struct Snap {
        std::uint64_t ticks;
        double et;
        std::uint64_t mixed;
    };
    auto snap = [&] { return Snap{r->ticks(), r->session().clock().et(), g_game->mixer().renderedFrames()}; };
    std::string fails;
    auto expect = [&](bool ok, std::string what) {
        if (!ok) fails += (fails.empty() ? "" : "; ") + what;
    };

    focus(true);
    expect(grabbed() == confine, std::format("focused: grab {} (confine {})", grabbed(), confine));
    const Snap s0 = snap();
    draw(frames);
    std::this_thread::sleep_for(wait);
    const Snap s1 = snap();
    expect(s1.ticks > s0.ticks && s1.et > s0.et, "the race does not run while focused (race_drive stop_et first)");
    expect(s1.mixed > s0.mixed, "the mixer does not run while focused (no audio device?)");

    focus(false);
    expect(g_game->focusPaused() == pause && g_game->audioPaused() == pause,
           std::format("unfocused: paused {} audio paused {} (pause {})", g_game->focusPaused(), g_game->audioPaused(), pause));
    expect(!grabbed(), "unfocused: the mouse is still grabbed");
    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // a device callback already running finishes
    const Snap s2 = snap();
    draw(frames);
    std::this_thread::sleep_for(wait);
    draw(frames);
    const Snap s3 = snap();
    if (pause)
        expect(s3.ticks == s2.ticks && s3.et == s2.et && s3.mixed == s2.mixed,
               std::format("unfocused: ticks +{} ET +{:.4f} mixed +{}", s3.ticks - s2.ticks, s3.et - s2.et, s3.mixed - s2.mixed));
    else
        expect(s3.ticks > s2.ticks && s3.mixed > s2.mixed, "pause off: the race stopped while unfocused");

    focus(true);
    expect(!g_game->focusPaused() && !g_game->audioPaused(), "focused again: still paused");
    expect(grabbed() == confine, "focused again: grab state");
    draw(frames);
    std::this_thread::sleep_for(wait);
    const Snap s4 = snap();
    const double dEt = s4.et - s3.et, want = static_cast<double>(s4.ticks - s3.ticks) * physics::kSimDt;
    expect(s4.ticks - s3.ticks == static_cast<std::uint64_t>(frames), std::format("resumed: {} ticks in {} frames", s4.ticks - s3.ticks, frames));
    expect(std::abs(dEt - want) < 1e-9, std::format("resumed: ET +{:.6f}, expected +{:.6f}", dEt, want));
    expect(s4.mixed > s3.mixed, "resumed: the mixer does not run");
    c.settings->display.pauseOnFocusLoss = false;
    c.settings->input.confineMouse = false;
    SDL_SetWindowMouseGrab(win, false);
    const std::string msg = std::format("pause {} confine {}: focused ticks +{} mixed +{}; unfocused ticks +{} ET +{:.4f} mixed +{}; "
                                        "resumed ticks +{} ET +{:.4f} mixed +{}",
                                        pause, confine, s1.ticks - s0.ticks, s1.mixed - s0.mixed, s3.ticks - s2.ticks,
                                        s3.et - s2.et, s3.mixed - s2.mixed, s4.ticks - s3.ticks, dEt, s4.mixed - s3.mixed);
    return fails.empty() ? StepResult::pass(msg) : StepResult::fail(fails + " -- " + msg);
}

// A real key press through SDL's event queue (the race reads keys this way, unlike ui_key which feeds the menus):
// {"key": "Escape", "frames": 1} -> key down, `frames` frames, key up, `frames_after` frames (default 1). frames 0
// only delivers the events (the pause dialog's Y/N/O act on the key-down event, no frame needed).
StepResult opAppKey(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !s->window) return StepResult::fail("no session");
    const std::string name = a.at("key").get<std::string>();
    const SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
    if (sc == SDL_SCANCODE_UNKNOWN) return StepResult::fail("unknown key " + name);
    const auto send = [&](bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.windowID = s->window->id();
        e.key.timestamp = SDL_GetTicksNS();
        e.key.scancode = sc;
        e.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
        e.key.down = down;
        SDL_PushEvent(&e);
        pump(c);
    };
    send(true);
    if (const int n = a.value("frames", 1); n > 0)
        if (auto r = c.renderFrames(n); !r.ok) return r;
    send(false);
    if (const int n = a.value("frames_after", 1); n > 0)
        if (auto r = c.renderFrames(n); !r.ok) return r;
    return StepResult::pass(name);
}

// {"race": bool, "paused": bool, "options_over_race": bool, "backend": "opengl|vulkan", "msaa": n, "width": w,
//  "height": h (window pixels), "vsync": bool, "mode": "...", "mouse_grab": bool, "race_fog": x,
//  "race_hud_wide": bool (what the running race uses)}: the running game and session (each key optional).
// mouse_grab is input.confineMouse as the game must request it: the grab the game requested (platform::setMouseGrab)
// equals mouse_grab while the game has the keyboard focus and is off while it has not (the compositor may take the focus
// from a test window at any time; SDL only makes the request effective on a focused window).
StepResult opAppExpect(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !g_game || !c.renderer || !c.settings) return StepResult::fail("needs the game and a session");
    auto* race = g_game->race();
    int pw = 0, ph = 0;
    s->pixelSize(pw, ph);
    const auto& st = *c.settings;
    const std::string be(render::backendName(c.renderer->backend())), mode(platform::windowModeName(s->window->mode()));
    const bool grab = platform::mouseGrabRequested(s->window->handle());
    const bool focused = g_game->windowFocused();
    const std::string msg = std::format("race {} paused {} over-race {} fog {} hud-wide {} | {} {} {}x{} msaa {} vsync {} "
                                        "grab {} (effective {}, focused {}) screen 0x{:02x}",
                                        race != nullptr, race && race->paused(), g_game->racePaused(),
                                        race ? race->fogScale() : 0.0f, race && race->hudWide(), be, mode, pw, ph,
                                        st.renderer.msaa, st.renderer.vsync, grab,
                                        SDL_GetWindowMouseGrab(s->window->handle()), focused, g_game->menu().current());
    const bool ok = (!a.contains("race") || a["race"].get<bool>() == (race != nullptr)) &&
                    (!a.contains("paused") || (race && a["paused"].get<bool>() == race->paused())) &&
                    (!a.contains("options_over_race") || a["options_over_race"].get<bool>() == g_game->racePaused()) &&
                    (!a.contains("backend") || a["backend"].get<std::string>() == be) &&
                    (!a.contains("mode") || a["mode"].get<std::string>() == mode) &&
                    (!a.contains("msaa") || a["msaa"].get<int>() == st.renderer.msaa) &&
                    (!a.contains("vsync") || a["vsync"].get<bool>() == st.renderer.vsync) &&
                    (!a.contains("width") || a["width"].get<int>() == pw) && (!a.contains("height") || a["height"].get<int>() == ph) &&
                    (!a.contains("mouse_grab") || (a["mouse_grab"].get<bool>() && focused) == grab) &&
                    (!a.contains("race_fog") || (race && std::abs(a["race_fog"].get<float>() - race->fogScale()) < 1e-4f)) &&
                    (!a.contains("race_hud_wide") || (race && a["race_hud_wide"].get<bool>() == race->hudWide()));
    return ok ? StepResult::pass(msg) : StepResult::fail(msg);
}

// The game loop's frame limiter as runGame drives it (FixedStepLoop, settings.display.fpsLimit re-read every frame):
// {"seconds": 1.5, "expect": [min, max]} renders game frames for that long and checks the measured rate.
StepResult opFrameRate(Context& c, const json& a)
{
    if (!c.settings || !c.renderer) return StepResult::fail("needs settings and a renderer");
    const double secs = a.value("seconds", 1.5);
    platform::FixedStepLoop loop(c.settings->display.simHz);
    const double t0 = platform::nowSeconds();
    loop.run({
        .pump = [&] { pump(c); return platform::nowSeconds() - t0 < secs; },
        .update = [](double) {},
        .render = [&](double) {
            loop.setFpsLimit(c.settings->display.fpsLimit);
            c.drawFrame(*c.renderer);
        },
    });
    const double fps = loop.measuredFps();
    const auto r = a.value("expect", std::array<double, 2>{0.0, 1e9});
    const std::string msg = std::format("fps limit {} -> measured {:.1f} fps over {} frames", c.settings->display.fpsLimit,
                                        fps, loop.frames());
    return fps >= r[0] && fps <= r[1] ? StepResult::pass(msg) : StepResult::fail(msg);
}

// {"gained": true}: a window focus event through SDL's queue (what the compositor sends), handled by the game.
StepResult opFocusEvent(Context& c, const json& a)
{
    auto* s = sessionOf(c);
    if (!s || !s->window) return StepResult::fail("no session");
    SDL_Event e{};
    e.type = a.value("gained", true) ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    e.window.timestamp = SDL_GetTicksNS();
    e.window.windowID = s->window->id();
    SDL_PushEvent(&e);
    pump(c);
    return StepResult::pass(g_game && g_game->windowFocused() ? "focused" : "unfocused");
}

StepResult opValidationClean(Context& c, const json&)
{
    const std::uint32_t n = validationMessages();
    const std::string msg = std::format("validation {}, messages {}", c.settings && c.settings->renderer.validation ? "on" : "off", n);
    return n == 0 ? StepResult::pass(msg) : StepResult::fail(msg);
}

// One frame captured through RenderDoc's in-application API (the process runs under `renderdoccmd capture`).
// Start/EndFrameCapture work for hidden windows too (no present needed).
StepResult opRenderdoc(Context& c, const json& a)
{
#if __has_include(<renderdoc_app.h>)
    void* lib = dlopen("librenderdoc.so", RTLD_NOW | RTLD_NOLOAD);
    if (!lib) return StepResult::fail("RenderDoc is not injected (run under `renderdoccmd capture`)");
    auto get = reinterpret_cast<pRENDERDOC_GetAPI>(dlsym(lib, "RENDERDOC_GetAPI"));
    RENDERDOC_API_1_6_0* api = nullptr;
    if (!get || !get(eRENDERDOC_API_Version_1_6_0, reinterpret_cast<void**>(&api)) || !api) {
        dlclose(lib);
        return StepResult::fail("RENDERDOC_GetAPI 1.6.0 unavailable");
    }
    const std::string tmpl = c.resolveOutput(a.at("path").get<std::string>()).string();
    api->SetCaptureFilePathTemplate(tmpl.c_str());
    if (c.pumpEvents) c.pumpEvents();
    api->StartFrameCapture(nullptr, nullptr);
    c.drawFrame(*c.renderer);
    const bool ok = api->EndFrameCapture(nullptr, nullptr) != 0;
    std::string file(1024, '\0');
    std::uint32_t len = static_cast<std::uint32_t>(file.size());
    const std::uint32_t n = api->GetNumCaptures();
    if (n == 0 || !api->GetCapture(n - 1, file.data(), &len, nullptr)) file.clear();
    file.resize(std::strlen(file.c_str()));
    dlclose(lib);
    return ok && !file.empty() ? StepResult::pass(file) : StepResult::fail("EndFrameCapture failed");
#else
    (void)c;
    (void)a;
    return StepResult::fail("built without renderdoc_app.h");
#endif
}

} // namespace

void registerDisplaySelfTestOps(GameApp* game)
{
    g_game = game;
    devtools::registerOp("display_resize", opResize);
    devtools::registerOp("display_mode", opMode);
    devtools::registerOp("display_apply", opApply);
    devtools::registerOp("display_minimize", opMinimize);
    devtools::registerOp("display_keep", opKeep);
    devtools::registerOp("display_expect", opExpect);
    devtools::registerOp("display_compare_center", opCompareCenter);
    devtools::registerOp("display_expect_layout", opExpectLayout);
    devtools::registerOp("display_mouse", opMouse);
    devtools::registerOp("display_renderer_cycle", opRendererCycle);
    devtools::registerOp("app_focus", opFocus);
    devtools::registerOp("expect_validation_clean", opValidationClean);
    devtools::registerOp("renderdoc_capture", opRenderdoc);
    devtools::registerOp("app_key", opAppKey);
    devtools::registerOp("app_expect", opAppExpect);
    devtools::registerOp("app_frame_rate", opFrameRate);
    devtools::registerOp("app_focus_event", opFocusEvent);
}

} // namespace hr::app
