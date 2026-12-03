#include "render/swappable_renderer.h"

#include <utility>

namespace hr::render {

void SwappableRenderer::upload(Tex& t)
{
    t.desc.pixels = t.pixels;
    t.real = backend_->createTexture(t.desc);
}

void SwappableRenderer::upload(Mesh& m)
{
    m.desc.vertices = m.vertices;
    m.desc.indices = m.indices;
    m.real = backend_->createMesh(m.desc);
}

void SwappableRenderer::bind(std::unique_ptr<IRenderer> b)
{
    if (backend_) { // the old backend's objects go while it still exists
        for (auto& t : tex_)
            if (t.real) backend_->destroyTexture(std::exchange(t.real, 0));
        for (auto& m : mesh_)
            if (m.real) backend_->destroyMesh(std::exchange(m.real, 0));
    }
    backend_ = std::move(b);
    if (!backend_) return;
    for (auto& t : tex_)
        if (t.live) upload(t);
    for (auto& m : mesh_)
        if (m.live) upload(m);
}

std::size_t SwappableRenderer::liveTextures() const
{
    return tex_.size() - freeTex_.size();
}

std::size_t SwappableRenderer::liveMeshes() const
{
    return mesh_.size() - freeMesh_.size();
}

std::size_t SwappableRenderer::keptBytes() const
{
    std::size_t n = 0;
    for (const auto& t : tex_) n += t.pixels.capacity();
    for (const auto& m : mesh_) n += m.vertices.capacity() * sizeof(Vertex) + m.indices.capacity() * sizeof(std::uint32_t);
    return n;
}

TextureHandle SwappableRenderer::createTexture(const TextureDesc& desc)
{
    TextureHandle h;
    if (!freeTex_.empty()) {
        h = freeTex_.back();
        freeTex_.pop_back();
    } else {
        tex_.emplace_back();
        h = static_cast<TextureHandle>(tex_.size());
    }
    Tex& t = tex_[h - 1];
    t.live = true;
    t.desc = desc;
    t.pixels.assign(desc.pixels.begin(), desc.pixels.end());
    if (backend_) upload(t);
    return h;
}

void SwappableRenderer::updateTexture(TextureHandle h, std::span<const std::uint8_t> rgba)
{
    if (!h || h > tex_.size() || !tex_[h - 1].live) return;
    Tex& t = tex_[h - 1];
    t.pixels.assign(rgba.begin(), rgba.end());
    if (backend_ && t.real) backend_->updateTexture(t.real, rgba);
}

void SwappableRenderer::destroyTexture(TextureHandle h)
{
    if (!h || h > tex_.size() || !tex_[h - 1].live) return;
    Tex& t = tex_[h - 1];
    if (backend_ && t.real) backend_->destroyTexture(t.real);
    t = Tex{};
    freeTex_.push_back(h);
}

MeshHandle SwappableRenderer::createMesh(const MeshDesc& desc)
{
    MeshHandle h;
    if (!freeMesh_.empty()) {
        h = freeMesh_.back();
        freeMesh_.pop_back();
    } else {
        mesh_.emplace_back();
        h = static_cast<MeshHandle>(mesh_.size());
    }
    Mesh& m = mesh_[h - 1];
    m.live = true;
    m.desc = desc;
    m.vertices.assign(desc.vertices.begin(), desc.vertices.end());
    m.indices.assign(desc.indices.begin(), desc.indices.end());
    if (backend_) upload(m);
    return h;
}

void SwappableRenderer::updateMesh(MeshHandle h, std::span<const Vertex> vertices, std::span<const std::uint32_t> indices)
{
    if (!h || h > mesh_.size() || !mesh_[h - 1].live) return;
    Mesh& m = mesh_[h - 1];
    m.vertices.assign(vertices.begin(), vertices.end());
    m.indices.assign(indices.begin(), indices.end());
    if (backend_ && m.real) backend_->updateMesh(m.real, vertices, indices);
}

void SwappableRenderer::destroyMesh(MeshHandle h)
{
    if (!h || h > mesh_.size() || !mesh_[h - 1].live) return;
    Mesh& m = mesh_[h - 1];
    if (backend_ && m.real) backend_->destroyMesh(m.real);
    m = Mesh{};
    freeMesh_.push_back(h);
}

void SwappableRenderer::draw(const DrawItem& item)
{
    DrawItem d = item;
    d.mesh = item.mesh && item.mesh <= mesh_.size() ? mesh_[item.mesh - 1].real : 0;
    d.material.baseTexture = realTex(item.material.baseTexture);
    d.material.secondTexture = realTex(item.material.secondTexture);
    d.material.envTexture = realTex(item.material.envTexture);
    backend_->draw(d);
}

void SwappableRenderer::sprite(const Sprite& s)
{
    Sprite d = s;
    d.texture = realTex(s.texture);
    backend_->sprite(d);
}

} // namespace hr::render
