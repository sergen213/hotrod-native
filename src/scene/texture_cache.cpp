#include "scene/texture_cache.h"

#include "core/image.h"
#include "core/log.h"

namespace hr::scene {

render::TextureHandle TextureCache::file(std::string_view path)
{
    std::string key = core::normalisePath(path);
    if (auto it = map_.find(key); it != map_.end()) return it->second;
    render::TextureHandle h = 0;
    std::string err;
    if (auto bytes = vfs_.read(key)) {
        if (auto img = core::decodeImage(*bytes, key, err)) {
            render::TextureDesc d;
            d.width = img->width;
            d.height = img->height;
            d.pixels = img->rgba;
            d.debugName = key;
            h = r_.createTexture(d);
        } else {
            core::log::warn("texture {}: {}", key, err);
        }
    } else {
        core::log::debug("texture {} not found", key);
    }
    map_.emplace(std::move(key), h);
    return h;
}

bool TextureCache::missing(std::string_view path) const
{
    auto it = map_.find(core::normalisePath(path));
    return it != map_.end() && it->second == 0;
}

void TextureCache::clear()
{
    for (auto& [k, h] : map_)
        if (h) r_.destroyTexture(h);
    map_.clear();
}

} // namespace hr::scene
