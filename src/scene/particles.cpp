#include "scene/particles.h"

#include <cmath>
#include <numbers>

#include <glm/gtc/matrix_transform.hpp>

#include "scene/space.h"

namespace hr::scene {

namespace lvl = formats::level;

std::unique_ptr<ParticlePackage> ParticlePackage::load(SceneContext& ctx, std::string_view name, std::string& error)
{
    auto bytes = ctx.vfs().read(name);
    if (!bytes) bytes = ctx.vfs().read("pkg/" + std::string(name));
    if (!bytes) {
        error = std::string(name) + ": not found";
        return nullptr;
    }
    auto level = lvl::parse(*bytes, error);
    if (!level) return nullptr;
    auto pkg = std::make_unique<ParticlePackage>();
    for (const auto& e : level->entities) {
        if (!e.particles) continue;
        Emitter em;
        em.params = *e.particles;
        if (e.node >= 0) em.local = toRender(level->scene.worldTransform(e.node));
        em.model = ctx.model(em.params.cmx, &error);
        if (!em.model) return nullptr;
        em.maxTime = em.model->animLength();
        em.particles.resize(std::min<std::uint32_t>(em.params.maxParticles, 120)); // refreshPBlock clamps to 0x78
        pkg->emitters_.push_back(std::move(em));
    }
    return pkg;
}

void ParticlePackage::setRotation(const glm::mat3& r)
{
    rotation_ = r;
    hasRotation_ = true;
}

void ParticlePackage::emit(Emitter& e)
{
    if (e.particles.empty()) return;
    Particle* p = nullptr;
    for (auto& q : e.particles)
        if (q.dead) {
            p = &q;
            break;
        }
    if (!p) {
        p = &e.particles.front();
        for (auto& q : e.particles)
            if (q.spawn < p->spawn) p = &q;
    }
    p->dead = false;
    p->spawn = now_;
    p->age = 0;
    p->accel = glm::vec3(0);
    // Random whole degrees in [-v/2, v/2): (rand() % v) * pi/180 - (v >> 1) * pi/180.
    auto angle = [&](float var) {
        const auto v = static_cast<std::uint32_t>(var);
        if (v == 0) return 0.0f;
        const float k = std::numbers::pi_v<float> / 180.0f;
        return static_cast<float>(rng_() % v) * k - static_cast<float>(v >> 1) * k;
    };
    const float ax = angle(e.params.emitVariance.x), ay = angle(e.params.emitVariance.y);
    // Cine-space rotations, converted with the emitter frame (the node's Y axis is unaffected by mirroring Z).
    const glm::mat4 world = transform_ * e.local;
    glm::mat4 r = glm::rotate(glm::mat4(1), ay, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), -ax, glm::vec3(1, 0, 0));
    const glm::vec3 dir = glm::normalize(glm::mat3(world) * glm::vec3(r[1]));
    p->vel = dir * e.params.ejectForce * 0.2f;
    p->pos = p->prevPos = glm::vec3(world[3]);
    p->prevAge = 0;
    p->rot = hasRotation_ ? rotation_ : glm::mat3(1);
    if (!p->inst) p->inst = std::make_unique<ModelInstance>(e.model);
}

void ParticlePackage::emitBurst(const glm::mat4& at, const glm::mat3& rot)
{
    transform_ = at;
    setRotation(rot);
    for (auto& e : emitters_) emit(e);
}

void ParticlePackage::update(double frames)
{
    now_ += frames;
    for (auto& e : emitters_) {
        if (emitting_) {
            if (e.lastEmit < 0) e.lastEmit = now_;
            if (now_ - e.lastEmit > e.params.emitRate) {
                emit(e);
                e.lastEmit = now_;
            }
        }
        const float h = static_cast<float>(frames * 0.1);
        const glm::vec3 g = toRender(e.params.gravity);
        for (auto& p : e.particles) {
            if (p.dead) continue;
            p.prevAge = p.age;
            p.prevPos = p.pos;
            p.age += frames;
            if (p.age >= e.maxTime) {
                p.dead = true;
                continue;
            }
            p.accel += g * 0.01f * h;
            p.vel += p.accel * h;
            p.pos += p.vel * h;
        }
    }
}

void ParticlePackage::draw(const DrawContext& ctx, double alpha)
{
    const auto a = static_cast<float>(alpha);
    drawn_ = glm::vec4(0);
    for (auto& e : emitters_)
        for (auto& p : e.particles) {
            if (p.dead || !p.inst) continue;
            glm::mat4 m(p.rot);
            m[3] = glm::vec4(glm::mix(p.prevPos, p.pos, a), 1);
            p.inst->setTransform(m);
            drawn_ += glm::vec4(glm::vec3(m[3]), 1);
            p.inst->setTime(p.prevAge + (p.age - p.prevAge) * alpha);
            p.inst->draw(ctx);
        }
}

std::size_t ParticlePackage::liveParticles() const
{
    std::size_t n = 0;
    for (const auto& e : emitters_)
        for (const auto& p : e.particles) n += !p.dead;
    return n;
}

} // namespace hr::scene
