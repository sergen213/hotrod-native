#include "platform/platform.h"

#include <algorithm>
#include <chrono>
#include <thread>

#include <SDL3/SDL.h>

#include "core/log.h"

namespace hr::platform {

namespace log = hr::core::log;

namespace {

SDL_DisplayID displayId(int index)
{
    int n = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&n);
    SDL_DisplayID id = 0;
    if (ids && n > 0) id = ids[std::clamp(index, 0, n - 1)];
    SDL_free(ids);
    return id ? id : SDL_GetPrimaryDisplay();
}

bool g_init = false;

} // namespace

bool initSdl(std::string& error)
{
    if (g_init) return true;
    SDL_SetAppMetadata("Hot Rod: American Street Drag", nullptr, "net.hotrod.native");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK)) {
        error = std::string("SDL_Init failed: ") + SDL_GetError();
        return false;
    }
    g_init = true;
    log::info("SDL {}.{}.{} video driver {}", SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),
              SDL_VERSIONNUM_MINOR(SDL_GetVersion()), SDL_VERSIONNUM_MICRO(SDL_GetVersion()),
              SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?");
    return true;
}

void shutdownSdl()
{
    if (g_init) SDL_Quit();
    g_init = false;
}

bool parseWindowMode(std::string_view s, WindowMode& out)
{
    if (s == "windowed") out = WindowMode::Windowed;
    else if (s == "fullscreen") out = WindowMode::Fullscreen;
    else if (s == "borderless") out = WindowMode::Borderless;
    else return false;
    return true;
}

std::string_view windowModeName(WindowMode m)
{
    switch (m) {
    case WindowMode::Fullscreen: return "fullscreen";
    case WindowMode::Borderless: return "borderless";
    default: return "windowed";
    }
}

int displayCount()
{
    int n = 0;
    SDL_free(SDL_GetDisplays(&n));
    return n;
}

std::vector<DisplayMode> displayModes(int displayIndex)
{
    std::vector<DisplayMode> out;
    int n = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(displayId(displayIndex), &n);
    for (int i = 0; modes && i < n; ++i)
        out.push_back({modes[i]->w, modes[i]->h, modes[i]->refresh_rate, modes[i]->pixel_density});
    SDL_free(modes);
    return out;
}

DisplayMode desktopMode(int displayIndex)
{
    const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(displayId(displayIndex));
    if (!m) return {};
    return {m->w, m->h, m->refresh_rate, m->pixel_density};
}

std::unique_ptr<Window> Window::create(const WindowDesc& desc, std::string& error)
{
    SDL_WindowFlags flags = desc.backendFlags | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (desc.resizable) flags |= SDL_WINDOW_RESIZABLE;
    if (desc.hidden) flags |= SDL_WINDOW_HIDDEN;
    SDL_Window* w = SDL_CreateWindow(desc.title.c_str(), desc.width, desc.height, flags);
    if (!w) {
        error = std::string("SDL_CreateWindow failed: ") + SDL_GetError();
        return nullptr;
    }
    std::unique_ptr<Window> win(new Window());
    win->window_ = w;
    win->display_ = desc.display;
    if (desc.mode != WindowMode::Windowed && !win->setMode(desc.mode, desc.width, desc.height, error)) return nullptr;
    return win;
}

Window::~Window()
{
    if (window_) SDL_DestroyWindow(window_);
}

std::uint32_t Window::id() const { return SDL_GetWindowID(window_); }

void Window::pixelSize(int& w, int& h) const
{
    if (!SDL_GetWindowSizeInPixels(window_, &w, &h)) w = h = 0;
}

bool Window::setMode(WindowMode m, int width, int height, std::string& error)
{
    bool ok = true;
    if (m == WindowMode::Windowed) {
        ok = SDL_SetWindowFullscreen(window_, false) && SDL_SetWindowSize(window_, width, height);
    } else if (m == WindowMode::Borderless) {
        ok = SDL_SetWindowFullscreenMode(window_, nullptr) && SDL_SetWindowFullscreen(window_, true);
    } else {
        SDL_DisplayMode mode{};
        if (!SDL_GetClosestFullscreenDisplayMode(displayId(display_), width, height, 0.0f, true, &mode)) {
            error = std::format("no fullscreen mode close to {}x{}: {}", width, height, SDL_GetError());
            return false;
        }
        ok = SDL_SetWindowFullscreenMode(window_, &mode) && SDL_SetWindowFullscreen(window_, true);
        if (ok) log::info("fullscreen mode {}x{}@{:.1f}", mode.w, mode.h, mode.refresh_rate);
    }
    if (!ok) {
        error = std::string("cannot switch window mode: ") + SDL_GetError();
        return false;
    }
    SDL_SyncWindow(window_);
    mode_ = m;
    return true;
}

void Window::setTitle(const std::string& t) { SDL_SetWindowTitle(window_, t.c_str()); }
void Window::show() { SDL_ShowWindow(window_); }

namespace {
constexpr const char* kGrabProp = "hr.mouse_grab_requested";
}

void setMouseGrab(SDL_Window* w, bool on)
{
    if (!w) return;
    SDL_SetBooleanProperty(SDL_GetWindowProperties(w), kGrabProp, on);
    SDL_SetWindowMouseGrab(w, on); // false while SDL cannot grab yet (no focus): the request stands, re-sent on focus
}

bool mouseGrabRequested(SDL_Window* w) { return w && SDL_GetBooleanProperty(SDL_GetWindowProperties(w), kGrabProp, false); }

std::uint64_t nowNs()
{
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

double nowSeconds() { return static_cast<double>(nowNs()) * 1e-9; }

void sleepNs(std::uint64_t ns)
{
    const std::uint64_t end = nowNs() + ns;
    if (ns > 1'500'000) std::this_thread::sleep_for(std::chrono::nanoseconds(ns - 1'000'000));
    while (nowNs() < end) std::this_thread::yield();
}

int EventPump::subscribe(Listener l)
{
    listeners_.emplace_back(nextId_, std::move(l));
    return nextId_++;
}

void EventPump::unsubscribe(int id)
{
    std::erase_if(listeners_, [id](const auto& p) { return p.first == id; });
}

bool EventPump::poll()
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit_ = true;
        for (const auto& [id, l] : listeners_) l(e);
    }
    return !quit_;
}

int FixedStepLoop::accumulate(double elapsed)
{
    accumulator_ += std::max(0.0, elapsed);
    int n = static_cast<int>(accumulator_ / dt_);
    accumulator_ -= n * dt_;
    if (n > maxSteps_) n = maxSteps_; // drop the backlog
    return n;
}

void FixedStepLoop::run(const Callbacks& cb)
{
    const std::uint64_t start = nowNs();
    std::uint64_t prev = start;
    std::uint64_t deadline = start; // frame limiter: absolute deadlines, so event pumping and sleep overshoot
                                    // do not accumulate into a lower rate than requested
    while (!cb.pump || cb.pump()) {
        const std::uint64_t frameStart = nowNs();
        const int n = accumulate(static_cast<double>(frameStart - prev) * 1e-9);
        prev = frameStart;
        for (int i = 0; i < n; ++i) {
            if (cb.update) cb.update(dt_);
            ++steps_;
        }
        if (cb.render) cb.render(alpha());
        ++frames_;
        if (frameNs_) {
            deadline += frameNs_;
            const std::uint64_t now = nowNs();
            if (now < deadline) sleepNs(deadline - now);
            else if (now - deadline > frameNs_) deadline = now; // fell behind (load, vsync): no catch-up burst
        }
    }
    runNs_ = nowNs() - start;
}

} // namespace hr::platform
