// An IRenderer whose backend can be replaced while the game runs (Options > Video: OpenGL <-> Vulkan, MSAA,
// anisotropy, menu scaling; GPU device lost). Every texture and mesh is kept CPU-side and uploaded again into the
// new backend, so the handles the game holds (scenes, HUD, menu painter, race) stay valid across the swap.
#pragma once

#include <memory>
#include <vector>

#include "render/renderer.h"

namespace hr::render {

class SwappableRenderer final : public IRenderer {
public:
    // Replaces the backend: the old one is destroyed (after its resources), every live resource is re-created in
    // `b`. nullptr only releases the backend (resources stay recorded; frames are skipped until the next bind).
    void bind(std::unique_ptr<IRenderer> b);
    IRenderer* backendRenderer() const { return backend_.get(); }
    std::size_t liveTextures() const;
    std::size_t liveMeshes() const;
    std::size_t keptBytes() const; // CPU copies of texture pixels + mesh data

    Backend backend() const override { return backend_ ? backend_->backend() : Backend::OpenGL; }
    const Capabilities& capabilities() const override { return backend_ ? backend_->capabilities() : noCaps_; }

    TextureHandle createTexture(const TextureDesc& desc) override;
    void updateTexture(TextureHandle h, std::span<const std::uint8_t> rgba) override;
    void destroyTexture(TextureHandle h) override;
    MeshHandle createMesh(const MeshDesc& desc) override;
    void updateMesh(MeshHandle h, std::span<const Vertex> vertices, std::span<const std::uint32_t> indices) override;
    void destroyMesh(MeshHandle h) override;

    bool beginFrame(const glm::vec4& clearColor) override { return backend_ && backend_->beginFrame(clearColor); }
    void setViewport(const Rect& r) override { backend_->setViewport(r); }
    void setScene(const SceneParams& p) override { backend_->setScene(p); }
    void draw(const DrawItem& item) override;
    void setCanvas(glm::vec2 canvasSize, const Rect& windowRect) override { backend_->setCanvas(canvasSize, windowRect); }
    void sprite(const Sprite& s) override;
    void endFrame() override { backend_->endFrame(); }
    bool readback(std::vector<std::uint8_t>& rgba, int& width, int& height) override
    {
        return backend_ && backend_->readback(rgba, width, height);
    }
    void resize(int width, int height) override
    {
        if (backend_) backend_->resize(width, height);
    }
    void setVsync(bool on) override
    {
        if (backend_) backend_->setVsync(on);
    }
    FrameStats stats() const override { return backend_ ? backend_->stats() : FrameStats{}; }
    bool deviceLost() const override { return backend_ && backend_->deviceLost(); }

private:
    struct Tex {
        bool live = false;
        TextureDesc desc; // pixels points into `pixels`
        std::vector<std::uint8_t> pixels;
        TextureHandle real = 0;
    };
    struct Mesh {
        bool live = false;
        MeshDesc desc; // spans point into the vectors
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
        MeshHandle real = 0;
    };
    TextureHandle realTex(TextureHandle h) const { return h && h <= tex_.size() ? tex_[h - 1].real : 0; }
    void upload(Tex& t);
    void upload(Mesh& m);

    std::unique_ptr<IRenderer> backend_;
    std::vector<Tex> tex_;   // handle = index + 1
    std::vector<Mesh> mesh_; // handle = index + 1
    std::vector<TextureHandle> freeTex_;
    std::vector<MeshHandle> freeMesh_;
    Capabilities noCaps_;
};

} // namespace hr::render
