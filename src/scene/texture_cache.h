// GPU texture cache keyed by normalised VFS path.
//
// Resolution follows the original: cpTextureFile names are opened as "images\<name>" (Cine3D
// cpTextureFileIOHandler::import, strings @10030e08); dx.dll srBinIFStream::open then tries the path inside
// resource.rod, then each addPath dir, then the loose install directory, case-insensitively — all of which
// core::Vfs::locate implements (docs/re/data.md §1.1). The loose install keeps the candy-coat bodies in
// Images/ and the paint jobs in paintshop/<CAR>/.
//
// Decoding: TGA alpha is kept, JPG is opaque (DevIL path in the original; no colour key is applied anywhere —
// every transparent asset is a 32-bit TGA). Textures are uploaded with a CPU mip chain, trilinear filtering
// and wrap addressing (the D3D8 path sets MIPFILTER LINEAR and WRAP; cpD3D8 cpD3D8_extCommand (0x100014d0) blit path aside).
// A missing texture returns 0, which renders white like the original's NULL texture.
#pragma once

#include <string>
#include <string_view>
#include <unordered_map>

#include "core/vfs.h"
#include "render/renderer.h"

namespace hr::scene {

class TextureCache {
public:
    TextureCache(render::IRenderer& r, const core::Vfs& vfs) : r_(r), vfs_(vfs) {}
    TextureCache(const TextureCache&) = delete;
    TextureCache& operator=(const TextureCache&) = delete;
    ~TextureCache() { clear(); }

    // Texture named by a CMX/LVL cpTextureFile chunk ("images/<name>").
    render::TextureHandle cmxTexture(std::string_view name) { return file("images/" + std::string(name)); }
    // Any VFS path ("IMAGES\\Candycoat_Showroom.tga", "paintshop/CARA_01/CandyCoat_carA_Body01.tga").
    render::TextureHandle file(std::string_view path);
    bool missing(std::string_view path) const;
    void clear();

    render::IRenderer& renderer() const { return r_; }
    const core::Vfs& vfs() const { return vfs_; }
    std::size_t size() const { return map_.size(); }

private:
    render::IRenderer& r_;
    const core::Vfs& vfs_;
    std::unordered_map<std::string, render::TextureHandle> map_; // 0 = known missing
};

} // namespace hr::scene
