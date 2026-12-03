// Self-test runner (`hotrod --self-test file.json`, format in docs/ARCHITECTURE.md) and op registry.
// Modules register ops with registerOp(); services they need are found through Context::get<T>() so
// devtools does not depend on game/ui/audio. The app supplies window/renderer creation via RunnerHooks.
#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <typeindex>
#include <unordered_map>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "render/renderer.h"

namespace hr::core {
class Vfs;
struct Settings;
} // namespace hr::core

namespace hr::devtools {

struct StepResult {
    bool ok = true;
    std::string message;
    static StepResult pass(std::string m = {}) { return {true, std::move(m)}; }
    static StepResult fail(std::string m) { return {false, std::move(m)}; }
};

class Context;
using StepFn = std::function<StepResult(Context&, const nlohmann::json& args)>;

void registerOp(std::string name, StepFn fn); // replaces an existing op with the same name
const StepFn* findOp(std::string_view name);
std::vector<std::string> opNames();
void registerBuiltinOps(); // vfs_read, vfs_list_count, ini_get, image_decode, render_frames, screenshot, compare_screenshot, sleep_frames

class Context {
public:
    core::Vfs* vfs = nullptr;
    core::Settings* settings = nullptr;
    render::IRenderer* renderer = nullptr; // null when "renderer": "none"
    class BackendSession* session = nullptr; // app-owned window+renderer of the current run
    std::string backend;                   // "opengl" | "vulkan" | "none"
    std::filesystem::path scenarioDir;     // relative reference paths resolve here
    std::filesystem::path outputDir;       // relative screenshot paths resolve here (default: cwd)

    // Draws one complete frame (begin..end) with the current renderer; set by the app. Also pumps events.
    std::function<void(render::IRenderer&)> drawFrame;
    std::function<void()> pumpEvents;
    double frameDt = 1.0 / 60.0; // real seconds drawFrame advances the game by (fps sweeps change it)

    // Renders n frames and keeps a readback of the last one in lastFrame.
    StepResult renderFrames(int n);
    std::vector<std::uint8_t> lastFrame;
    int lastWidth = 0, lastHeight = 0;

    // Type-erased service locator (non-owning).
    template <class T> void set(T* p) { services_[std::type_index(typeid(T))] = p; }
    template <class T> T* get() const
    {
        auto it = services_.find(std::type_index(typeid(T)));
        return it == services_.end() ? nullptr : static_cast<T*>(it->second);
    }
    // Owning storage for state ops keep between steps (e.g. loaded scenes), keyed by name.
    std::unordered_map<std::string, std::shared_ptr<void>> scratch;

    std::filesystem::path resolveInput(const std::string& p) const;
    std::filesystem::path resolveOutput(const std::string& p) const;

private:
    std::unordered_map<std::type_index, void*> services_;
};

struct WindowConfig {
    int width = 1024;
    int height = 768;
    bool hidden = true;
};

// One backend instance (window + renderer) owned by the app.
class BackendSession {
public:
    virtual ~BackendSession() = default;
    virtual render::IRenderer* renderer() = 0;
};

struct RunnerHooks {
    // Creates a fresh window + renderer for "opengl"/"vulkan". Null + error when unavailable.
    std::function<std::unique_ptr<BackendSession>(render::Backend, const WindowConfig&, std::string& error)> openBackend;
    // Called after a session opened (or once for "none") to fill drawFrame/pumpEvents and services.
    std::function<void(Context&)> prepare;
    // Called before the session is destroyed (release textures etc.).
    std::function<void(Context&)> release;
};

// Image comparison of two RGBA8 buffers of equal size (RGB channels; 0..255 scale).
struct ImageDiff {
    bool sameSize = false;
    double rmse = 0.0;
    double psnr = 0.0;      // dB; +inf when identical
    double maxAbs = 0.0;
};
ImageDiff compareRgba(const std::vector<std::uint8_t>& a, int aw, int ah, const std::vector<std::uint8_t>& b, int bw,
                      int bh);

// Runs a scenario. Returns process exit code: 0 pass, 1 fail, 2 invalid scenario, 77 skipped (game data absent).
int runSelfTest(const std::filesystem::path& scenario, const std::optional<std::filesystem::path>& reportPath,
                Context base, const RunnerHooks& hooks);

} // namespace hr::devtools
