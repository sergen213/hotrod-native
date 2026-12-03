// PKG particle packages (cpPackageEntity + cpParticleSystemEntity), reimplemented from Cineplay:
// postLoad @1001fcc0, emit @10020110, findFreeParticle @100200a0, updateParticles @1001fe70, vUpdate @100204b0.
// Time is in entity units = key frames (1/30 s): a particle's CMX is played at its age, and it dies when the age
// reaches the CMX length (cpHierManager::getMaxTime), e.g. 60 frames for smoke.
//  - emit: at most one particle per update, when (now - lastEmit) > EmitRate; the slot is the first dead
//    particle, else the oldest. Direction = the emitter node's Y axis after rotating by random whole degrees in
//    [-v/2, v/2) about X (v = EmitVariance.x) and Y (v = EmitVariance.y); velocity = dir * EjectForce * 0.2;
//    position = emitter world position; orientation = identity or the last setRotation().
//  - update (h = dt * 0.1): accel += Gravity * 0.01 * h; vel += accel * h; pos += vel * h.
//  MaxVelocity, Chaos and EmitTimeVar are loaded but unused by this code (as in the original).
#pragma once

#include <memory>
#include <random>
#include <string>
#include <vector>

#include "formats/level.h"
#include "scene/model.h"

namespace hr::scene {

class ParticlePackage {
public:
    // name: "FX_PEELOUTSMOKE_01_PKG.PKG" (resolved through the pkg addPath dir).
    static std::unique_ptr<ParticlePackage> load(SceneContext& ctx, std::string_view name, std::string& error);

    void setTransform(const glm::mat4& renderWorld) { transform_ = renderWorld; } // emitter parent
    void setEmitting(bool on) { emitting_ = on; }
    void setRotation(const glm::mat3& renderRotation); // cpParticleSystemEntity::setRotation
    void update(double frames);                          // advance by dt in key frames
    // cpParticleSystemEntity::emit(1000.0, t) as called by HotRod.exe Race_EmitEffect (0x45bd60): sets the emitter parent and
    // rotation, then emits one particle from every emitter now (EmitRate ignored).
    void emitBurst(const glm::mat4& renderWorld, const glm::mat3& renderRotation);
    // alpha in [0,1]: position/age between the last two update() calls (frames drawn between sim ticks).
    void draw(const DrawContext& ctx, double alpha = 1.0);
    std::size_t liveParticles() const;
    // Sum of the particle positions the last draw() placed (xyz) and their count (w): frame-rate self-tests.
    const glm::vec4& drawnProbe() const { return drawn_; }

private:
    struct Particle {
        bool dead = true;
        double spawn = 0, age = 0, prevAge = 0;
        glm::vec3 accel{0}, vel{0}, pos{0}, prevPos{0}; // render space
        glm::mat3 rot{1};
        std::unique_ptr<ModelInstance> inst;
    };
    struct Emitter {
        formats::level::ParticleSystem params;
        glm::mat4 local{1}; // emitter node, render space
        std::shared_ptr<const Model> model;
        double maxTime = 0;
        double lastEmit = -1;
        std::vector<Particle> particles;
    };
    void emit(Emitter& e);

    std::vector<Emitter> emitters_;
    glm::mat4 transform_{1.0f};
    glm::mat3 rotation_{1.0f};
    bool hasRotation_ = false;
    bool emitting_ = true;
    double now_ = 0;
    glm::vec4 drawn_{0};
    std::minstd_rand rng_{12345};
};

} // namespace hr::scene
