#include "ui/painter.h"

#include "core/log.h"
#include "core/vfs.h"
#include "render/canvas.h"

namespace hr::ui {

namespace hlog = core::log;

void Painter::detach()
{
    for (auto& h : hooks_) h.second();
    for (auto& [k, e] : cache_)
        if (e.tex.handle) {
            if (renderer_) renderer_->destroyTexture(e.tex.handle);
            e.tex.handle = 0;
        }
    renderer_ = nullptr;
}

const Texture* Painter::upload(Entry& e, const std::string& name)
{
    if (e.tex.handle) return &e.tex;
    if (!renderer_) return nullptr;
    std::optional<core::Image> decoded;
    const core::Image* img = e.pixels ? &*e.pixels : nullptr;
    if (!img) {
        auto bytes = vfs_.read(name);
        std::string err;
        if (bytes) decoded = core::decodeImage(*bytes, name, err);
        else err = "not found";
        if (!decoded) {
            hlog::error("ui: cannot load {}: {}", name, err);
            e.failed = true;
            return nullptr;
        }
        img = &*decoded;
    }
    render::TextureDesc d;
    d.width = img->width;
    d.height = img->height;
    d.filter = render::Filter::Linear;
    d.wrapU = d.wrapV = render::Wrap::Clamp;
    d.generateMips = false;
    d.pixels = img->rgba;
    d.debugName = name;
    e.tex.handle = renderer_->createTexture(d);
    e.tex.width = static_cast<int>(img->width);
    e.tex.height = static_cast<int>(img->height);
    return e.tex.handle ? &e.tex : nullptr;
}

const Texture* Painter::texture(std::string_view path)
{
    std::string key = core::normalisePath(path);
    auto& e = cache_[key];
    if (e.failed) return nullptr;
    return upload(e, key);
}

const Texture* Painter::texture(const std::string& key, const core::Image& image)
{
    auto& e = cache_["#" + key];
    if (!e.pixels) e.pixels = image;
    return upload(e, key);
}

void Painter::begin(int winW, int winH)
{
    if (!renderer_) return;
    renderer_->setViewport({0, 0, winW, winH});
    renderer_->setCanvas({kCanvasW, kCanvasH}, render::fitCanvas({kCanvasW, kCanvasH}, winW, winH));
}

void Painter::drawScaled(const Texture* t, float x, float y, float w, float h, bool blend, glm::vec4 color)
{
    if (!t || !renderer_) return;
    render::Sprite s;
    s.texture = t->handle;
    s.pos = {x, y};
    s.size = {w, h};
    s.color = color;
    s.blend = blend || color.a < 1.0f ? render::BlendMode::AlphaBlend : render::BlendMode::Opaque;
    renderer_->sprite(s);
}

void Painter::draw(const Texture* t, float x, float y, bool blend, glm::vec4 color)
{
    if (t) drawScaled(t, x, y, static_cast<float>(t->width), static_cast<float>(t->height), blend, color);
}

void Painter::drawRegion(const Texture* t, float sx, float sy, float sw, float sh, float x, float y, bool blend, float w,
                         float h)
{
    if (!t || !renderer_ || t->width <= 0 || t->height <= 0) return;
    render::Sprite s;
    s.texture = t->handle;
    s.pos = {x, y};
    s.size = {w > 0 ? w : sw, h > 0 ? h : sh};
    s.uvMin = {sx / static_cast<float>(t->width), sy / static_cast<float>(t->height)};
    s.uvMax = {(sx + sw) / static_cast<float>(t->width), (sy + sh) / static_cast<float>(t->height)};
    s.blend = blend ? render::BlendMode::AlphaBlend : render::BlendMode::Opaque;
    renderer_->sprite(s);
}

void Painter::fill(float x, float y, float w, float h, glm::vec4 color)
{
    static const core::Image white{1, 1, {255, 255, 255, 255}};
    drawScaled(texture("white", white), x, y, w, h, true, color);
}

} // namespace hr::ui
