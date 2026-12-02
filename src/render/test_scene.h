// Backend-neutral reference scene exercising every IRenderer feature. Used by tools/rendercompare and
// renderer tests to check that the OpenGL and Vulkan backends produce equivalent images.
#pragma once

#include <string>
#include <vector>

#include "render/renderer.h"

namespace hr::render {

class TestScene {
public:
    static constexpr glm::vec2 kCanvas{800.0f, 600.0f};

    TestScene() = default;
    TestScene(const TestScene&) = delete;
    TestScene& operator=(const TestScene&) = delete;
    ~TestScene() { destroy(); }

    // Creates all textures and meshes (procedural, deterministic). Returns false on failure.
    bool create(IRenderer& r, std::string& error);
    void destroy();

    // Records one complete frame (beginFrame .. endFrame) for a width x height window.
    // Deterministic for a given (width, height, timeSeconds). Returns beginFrame's result.
    bool renderFrame(int width, int height, float timeSeconds = 0.0f);

private:
    void drawWorld(const glm::mat4& view, float timeSeconds, bool full);

    IRenderer* r_ = nullptr;
    std::vector<TextureHandle> textures_;
    std::vector<MeshHandle> meshes_;
    // Textures
    TextureHandle texGround_ = 0, texLightmap_ = 0, texPaint_ = 0, texDecal_ = 0, texFence_ = 0, texEnv_ = 0,
                  texCrate_ = 0, texGlow_ = 0, texBlob_ = 0, texFlag_ = 0, texPanel_ = 0, texBar_ = 0;
    // Meshes
    MeshHandle meshGround_ = 0, meshBody_ = 0, meshCabin_ = 0, meshWheels_ = 0, meshDecal_ = 0, meshCube_ = 0,
               meshSphere_ = 0, meshFence_ = 0, meshQuadStrip_ = 0, meshBlob_ = 0, meshAxes_ = 0, meshFlag_ = 0;
};

} // namespace hr::render
