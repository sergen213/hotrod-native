// Launcher window (normal startup or `hotrod --launcher`): game folder, renderer and graphics options, audio,
// controller and saves, drawn on the 800x600 canvas through IRenderer (both backends) with the game's menu font and
// art when the game folder is usable, else a plain built-in font.
#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL_events.h>

#include "core/vfs.h"
#include "formats/font.h"
#include "launcher/model.h"
#include "render/renderer.h"
#include "ui/painter.h"

namespace hr::input {
class InputState;
}

namespace hr::platform {
class Window;
}

namespace hr::launcher {

enum class Result { None, Launch, ConfigureControls, Quit };

class Launcher {
public:
    explicit Launcher(Model& model);
    ~Launcher();
    Launcher(const Launcher&) = delete;
    Launcher& operator=(const Launcher&) = delete;

    void attach(render::IRenderer* r); // also reads the GPU facts into the model
    void detach();                     // frees GPU textures (call while the renderer exists)

    void handleEvent(const SDL_Event& e);
    void frame(int winW, int winH); // one complete frame (begin..end)

    // Canvas-space input (800x600), also used by self-tests.
    void hover(int x, int y);
    bool click(int x, int y, bool right = false);
    void key(SDL_Keycode k);
    void navigate(const input::InputState& pad);
    // Buttons: Browse/Import saves open the native folder dialog, Import ISO/ZIP the file dialog; Launch/Quit/
    // ConfigureControls set the result.
    void activate(Field f);
    // Validates and stores the game folder; re-mounts the art/font when it is usable.
    bool setGameDir(const std::filesystem::path& dir);
    // Imports the game files from a CD image (.iso/.zip/CD folder) into dest on a worker thread; progress and the
    // result go to message(), and dest becomes the game folder on success. False while an import runs.
    bool startImport(const std::filesystem::path& source, const std::filesystem::path& dest);
    bool importing() const { return import_ != nullptr; }
    void pollImport(); // also called by frame()

    Result result() const { return result_; }
    const std::string& message() const { return message_; }
    std::optional<Field> selected() const;
    Model& model() { return model_; }
    void setWindow(SDL_Window* w) { window_ = w; } // parent of the folder dialogs

    struct Item {
        Field field;
        render::Rect rect;          // whole row / button (canvas)
        render::Rect minus, plus;   // choice rows: step buttons
    };
    const std::vector<Item>& layout() const { return items_; }

private:
    enum class Size { Large, Small };
    struct GameFont {
        formats::font::Font2D font;
        std::string key;
    };
    void mountGameData();
    void buildLayout();
    void pollDialog();
    int textWidth(std::string_view s, Size sz) const;
    int textHeight(Size sz) const;
    void text(std::string_view s, int x, int y, Size sz, glm::vec4 color);
    void textFit(std::string s, int x, int y, int maxW, Size sz, glm::vec4 color, bool cutLeft = false); // "..." cut
    void textCentered(std::string_view s, const render::Rect& r, Size sz, glm::vec4 color);
    bool gameFontCan(std::string_view s) const;
    const core::Image& builtinText(const std::string& s, int scale);
    void drawButton(const Item& it, bool hot, bool enabled);
    void drawRow(const Item& it, bool hot);

    Model& model_;
    render::IRenderer* renderer_ = nullptr;
    SDL_Window* window_ = nullptr;
    std::unique_ptr<core::Vfs> vfs_; // game data for art and font (own mount; empty when unusable)
    std::unique_ptr<ui::Painter> painter_;
    std::optional<GameFont> large_, small_;
    std::unordered_map<std::string, core::Image> builtin_; // rendered built-in-font strings
    std::vector<Item> items_;
    int selected_ = -1, hot_ = -1;
    Result result_ = Result::None;
    std::string message_;
    bool messageError_ = false;

    // Folder dialog: the callback may run on another thread, and after this object is gone.
    struct Dialog {
        std::mutex mutex;
        std::optional<std::string> result; // empty string = cancelled
    };
    std::shared_ptr<Dialog> dialog_;
    Field dialogFor_ = Field::Browse;

    // CD import worker: publishes progress under the mutex.
    struct Import {
        std::mutex mutex;
        std::string stage;
        float fraction = 0.0f;
        bool done = false;
        bool ok = false;
        std::string error;
        std::filesystem::path dest;
    };
    std::shared_ptr<Import> import_;
    std::jthread importThread_; // joined on destruction (the import finishes first)
};

// Runs the launcher in an existing window/renderer until Launch/Configure controls/Quit (window close = Quit).
Result run(Model& model, platform::Window& window, render::IRenderer& renderer);

// Self-test ops: launcher_open, launcher_set, launcher_cycle, launcher_click, launcher_key, launcher_activate,
// launcher_expect, launcher_expect_file, launcher_reload, launcher_import, launcher_import_cd.
void registerSelfTestOps();

} // namespace hr::launcher
