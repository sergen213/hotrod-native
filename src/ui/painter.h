// 2D drawing on the original 800x600 menu canvas through IRenderer sprites (pillar/letterboxed, never stretched).
// Textures are loaded from the Vfs on first use and cached by path; detach() frees every GPU texture so the
// renderer can be restarted (they are re-created lazily on the next draw).
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "core/image.h"
#include "render/renderer.h"

namespace hr::core {
class Vfs;
}

namespace hr::ui {

inline constexpr int kCanvasW = 800, kCanvasH = 600;

struct Texture {
    render::TextureHandle handle = 0;
    int width = 0, height = 0;
};

class Painter {
public:
    explicit Painter(const core::Vfs& vfs) : vfs_(vfs) {}
    ~Painter() { detach(); }

    void attach(render::IRenderer* r) { renderer_ = r; }
    void detach(); // destroys all GPU textures (call while the renderer still exists)
    render::IRenderer* renderer() const { return renderer_; }
    // Called at the start of every detach() (while the renderer still exists): screens that own their own GPU
    // objects (garage / paint shop 3D car) free them here. Returns an id for removeDetachHook.
    int addDetachHook(std::function<void()> f)
    {
        hooks_.emplace_back(++hookId_, std::move(f));
        return hookId_;
    }
    void removeDetachHook(int id) { std::erase_if(hooks_, [id](const auto& h) { return h.first == id; }); }

    // Archive path ("menu\\main\\main_background.jpg"); nullptr when missing (logged once).
    const Texture* texture(std::string_view path);
    // Texture from pixels kept by the painter (font glyphs, generated images); key must be unique.
    const Texture* texture(const std::string& key, const core::Image& image); // copied on first use only

    // Starts canvas drawing for a winW x winH framebuffer (setViewport + setCanvas).
    void begin(int winW, int winH);
    // Blits at native size with the top-left at (x,y). blend: alpha blend (TGA alpha), else opaque copy.
    void draw(const Texture* t, float x, float y, bool blend, glm::vec4 color = glm::vec4(1.0f));
    void drawScaled(const Texture* t, float x, float y, float w, float h, bool blend,
                    glm::vec4 color = glm::vec4(1.0f));
    void fill(float x, float y, float w, float h, glm::vec4 color);
    // Sub-rectangle (sx,sy,sw,sh in texture pixels) drawn into (x,y,w,h); w/h <= 0: native size.
    void drawRegion(const Texture* t, float sx, float sy, float sw, float sh, float x, float y, bool blend, float w = 0,
                    float h = 0);

private:
    struct Entry {
        std::optional<core::Image> pixels; // generated textures only (archive images are re-read after detach)
        Texture tex;
        bool failed = false;
    };
    Entry* load(std::string_view path);
    const Texture* upload(Entry& e, const std::string& name);

    const core::Vfs& vfs_;
    render::IRenderer* renderer_ = nullptr;
    std::unordered_map<std::string, Entry> cache_;
    std::vector<std::pair<int, std::function<void()>>> hooks_;
    int hookId_ = 0;
};

} // namespace hr::ui
