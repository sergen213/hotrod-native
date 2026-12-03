// SDL3 window/display management, event pump, clocks and fixed-timestep main loop.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL_events.h>

struct SDL_Window;

namespace hr::platform {

bool initSdl(std::string& error); // video + events + gamepad/joystick; idempotent
void shutdownSdl();

enum class WindowMode : std::uint8_t { Windowed, Fullscreen, Borderless };
bool parseWindowMode(std::string_view s, WindowMode& out); // windowed|fullscreen|borderless
std::string_view windowModeName(WindowMode m);

struct DisplayMode {
    int width = 0;
    int height = 0;
    float refreshRate = 0.0f;
    float pixelDensity = 1.0f;
};
int displayCount();
// Fullscreen modes of a display (index into SDL_GetDisplays), largest first.
std::vector<DisplayMode> displayModes(int displayIndex = 0);
DisplayMode desktopMode(int displayIndex = 0);

struct WindowDesc {
    std::string title = "Hot Rod: American Street Drag";
    int width = 1024;
    int height = 768;
    WindowMode mode = WindowMode::Windowed;
    int display = 0;
    bool hidden = false;
    bool resizable = true;
    std::uint64_t backendFlags = 0; // hr::render::requiredWindowFlags(backend)
};

class Window {
public:
    // Call hr::render::prepareWindowHints(backend, opts) before this for OpenGL.
    static std::unique_ptr<Window> create(const WindowDesc& desc, std::string& error);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    SDL_Window* handle() const { return window_; }
    std::uint32_t id() const;
    void pixelSize(int& w, int& h) const;
    WindowMode mode() const { return mode_; }
    // Fullscreen picks the display mode closest to width x height; borderless uses the desktop mode.
    bool setMode(WindowMode m, int width, int height, std::string& error);
    void setTitle(const std::string& t);
    void show();

private:
    Window() = default;
    SDL_Window* window_ = nullptr;
    WindowMode mode_ = WindowMode::Windowed;
    int display_ = 0;
};

// input.confineMouse: asks SDL to confine the pointer to `w` and records the request on the window. SDL only applies a
// grab to the window with the keyboard focus, and whether it keeps the request flag of an unfocused window differs
// between SDL versions (3.2 clears SDL_WINDOW_MOUSE_GRABBED when the backend cannot grab yet, 3.4 keeps it), so the
// game's own record is the request; SDL_GetWindowMouseGrab is what is in effect.
void setMouseGrab(SDL_Window* w, bool on);
bool mouseGrabRequested(SDL_Window* w);

// Monotonic high-resolution clock.
std::uint64_t nowNs();
double nowSeconds();
void sleepNs(std::uint64_t ns); // precise (spin for the last ~1 ms)

// Event pump with subscribers so input/ui modules receive raw SDL events without owning the loop.
class EventPump {
public:
    using Listener = std::function<void(const SDL_Event&)>;
    int subscribe(Listener l);
    void unsubscribe(int id);
    // Drains SDL's queue, dispatches to listeners; returns false once quit was requested.
    bool poll();
    bool quitRequested() const { return quit_; }
    void requestQuit() { quit_ = true; }

private:
    std::vector<std::pair<int, Listener>> listeners_;
    int nextId_ = 1;
    bool quit_ = false;
};

// Fixed simulation step with render interpolation and an optional frame limiter.
class FixedStepLoop {
public:
    explicit FixedStepLoop(double simHz = 60.0) { setSimHz(simHz); }
    void setSimHz(double hz) { dt_ = 1.0 / (hz > 0 ? hz : 60.0); }
    double simDt() const { return dt_; }
    void setFpsLimit(double fps) { frameNs_ = fps > 0 ? static_cast<std::uint64_t>(1e9 / fps) : 0; }
    void setMaxStepsPerFrame(int n) { maxSteps_ = n; }

    // Feeds elapsed time (seconds since previous call); returns the number of sim steps to run now.
    // Excess beyond maxSteps is dropped (no spiral of death).
    int accumulate(double elapsed);
    double alpha() const { return accumulator_ / dt_; } // interpolation factor in [0,1)

    struct Callbacks {
        std::function<bool()> pump;               // false => stop
        std::function<void(double dt)> update;    // fixed dt
        std::function<void(double alpha)> render;
    };
    void run(const Callbacks& cb);
    std::uint64_t frames() const { return frames_; }
    std::uint64_t steps() const { return steps_; }
    // Mean rendered frames per second of the last run() (wall clock, first frame to return).
    double measuredFps() const { return runNs_ ? static_cast<double>(frames_) * 1e9 / static_cast<double>(runNs_) : 0.0; }

private:
    double dt_ = 1.0 / 60.0;
    double accumulator_ = 0.0;
    std::uint64_t frameNs_ = 0;
    int maxSteps_ = 8;
    std::uint64_t frames_ = 0;
    std::uint64_t steps_ = 0;
    std::uint64_t runNs_ = 0;
};

} // namespace hr::platform
