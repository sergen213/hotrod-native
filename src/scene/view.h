// A self-contained "look at something" scene used by tools/viewer and the scene_view self-test op:
// an optional level, an optional assembled car (at SPAWNPOINT01 inside a level), an optional plain CMX model and
// an optional PKG particle package, plus a camera rule.
#pragma once

#include <memory>
#include <string>

#include "scene/camera.h"
#include "scene/car.h"
#include "scene/level_scene.h"
#include "scene/model.h"
#include "scene/particles.h"

namespace hr::scene {

struct ViewSpec {
    std::string level; // "levels/TRACK_01.LVL" ("" = none: grey background, ShowRoom paint environment)
    std::string car;   // "CARA_01" ("" = none)
    std::string model; // any CMX; one with TIRE_FRONT_LEFT is assembled as a car
    std::string pkg;   // particle package emitting at the car / origin
    std::string rims;  // Tires.ini name
    std::string camera; // orbit | chase | start | end | replayN ("" = chase in a level with no car, else orbit)
    glm::vec3 color{0.75f, 0.1f, 0.1f};
    int gloss = 1, decal = -1, lod = 0;
    float yaw = 215.0f, pitch = 12.0f, dist = 0.0f; // orbit, degrees / units (0 = fit)
    float time = 0.0f;                              // seconds of animation to pre-run
    bool brake = false, flames = false, disks = false;
};

class SceneView {
public:
    static std::unique_ptr<SceneView> create(SceneContext& ctx, const ViewSpec& spec, std::string& error);
    ~SceneView();

    void orbitBy(float dyaw, float dpitch); // radians; switches to the orbit camera
    void zoom(float factor);
    void update(double seconds);
    Camera camera() const;
    glm::vec4 clearColor() const;
    // Queues one complete scene into the viewport (between beginFrame and endFrame).
    void draw(render::IRenderer& r, const render::Rect& viewport);
    // beginFrame .. endFrame for a w x h window. False when the renderer skipped the frame.
    bool renderFrame(render::IRenderer& r, int w, int h);

    CarVisual* car() { return car_.get(); }
    LevelScene* level() { return level_.get(); }

private:
    SceneView() = default;
    ViewSpec spec_;
    std::unique_ptr<LevelScene> level_;
    std::unique_ptr<CarVisual> car_;
    std::unique_ptr<ModelInstance> model_;
    std::unique_ptr<ParticlePackage> pkg_;
    Environment env_;
    LevelLook look_;
    glm::vec3 target_{0.0f};
    float yaw_ = 0, pitch_ = 0, dist_ = 1, radius_ = 1;
    double seconds_ = 0;
};

} // namespace hr::scene
