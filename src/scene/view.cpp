#include "scene/view.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace hr::scene {

SceneView::~SceneView() = default;

std::unique_ptr<SceneView> SceneView::create(SceneContext& ctx, const ViewSpec& spec, std::string& error)
{
    std::unique_ptr<SceneView> v(new SceneView);
    v->spec_ = spec;
    v->look_ = readLevelLook(ctx.vfs(), "ShowRoom.LVL");
    if (!spec.level.empty()) {
        v->level_ = LevelScene::load(ctx, spec.level, error);
        if (!v->level_) return nullptr;
    } else {
        v->env_.envMap = v->look_.envMap.empty() ? 0 : ctx.textures.file(v->look_.envMap);
        v->env_.specular = v->look_.specular;
        v->env_.specularPower = v->look_.specularPower;
    }
    std::string carName = spec.car;
    if (carName.empty() && !spec.model.empty()) {
        auto m = ctx.model(spec.model, &error);
        if (!m) return nullptr;
        if (ModelInstance(m).findNode("TIRE_FRONT_LEFT") >= 0) carName = spec.model;
        else v->model_ = std::make_unique<ModelInstance>(std::move(m));
    }
    if (!carName.empty()) {
        v->car_ = CarVisual::create(ctx, carName, error);
        if (!v->car_) return nullptr;
        v->car_->setPaint({spec.color, spec.gloss, spec.decal});
        if (!spec.rims.empty() && !v->car_->setPart(CarPart::Rims, spec.rims)) {
            error = "rims " + spec.rims + " not found";
            return nullptr;
        }
        v->car_->setPart(CarPart::DiskBrakes, spec.disks ? "1" : "");
        v->car_->setPart(CarPart::Boost, spec.flames ? "1" : "");
        v->car_->setFlames(spec.flames);
        v->car_->setBrakeLights(spec.brake);
        if (v->level_)
            if (auto s = v->level_->spawn(0)) v->car_->setTransform(*s);
    }
    if (v->model_) v->model_->setLooping(true);
    if (!spec.pkg.empty()) {
        v->pkg_ = ParticlePackage::load(ctx, spec.pkg, error);
        if (!v->pkg_) return nullptr;
        v->pkg_->setTransform(v->car_ ? v->car_->transform() : glm::mat4(1));
    }
    // Fixed-step pre-run so screenshots are deterministic.
    for (int i = 0; i < static_cast<int>(std::lround(spec.time * kKeyFramesPerSecond)); ++i)
        v->update(1.0 / kKeyFramesPerSecond);

    glm::vec3 lo(1e30f), hi(-1e30f);
    if (v->car_) v->car_->body().worldBounds(lo, hi);
    if (v->model_) v->model_->worldBounds(lo, hi);
    if (lo.x <= hi.x) {
        v->target_ = (lo + hi) * 0.5f;
        v->radius_ = glm::length(hi - lo) * 0.5f;
    }
    v->yaw_ = glm::radians(spec.yaw);
    v->pitch_ = glm::radians(spec.pitch);
    v->dist_ = spec.dist > 0 ? spec.dist : v->radius_ * 1.1f;
    error.clear();
    return v;
}

void SceneView::orbitBy(float dyaw, float dpitch)
{
    spec_.camera = "orbit";
    yaw_ += dyaw;
    pitch_ = std::clamp(pitch_ + dpitch, -1.5f, 1.5f);
}

void SceneView::zoom(float factor) { dist_ = std::max(0.05f, dist_ * factor); }

void SceneView::update(double seconds)
{
    seconds_ += seconds;
    if (level_) level_->update(seconds);
    if (car_) car_->update(seconds);
    if (model_) model_->advance(seconds);
    if (pkg_) pkg_->update(seconds * kKeyFramesPerSecond);
}

Camera SceneView::camera() const
{
    const std::string& mode = spec_.camera;
    const double frames = seconds_ * kKeyFramesPerSecond;
    if (level_ && mode == "start")
        if (auto c = level_->nodeCamera("STARTCAM", frames)) return *c;
    if (level_ && mode == "end")
        if (auto c = level_->nodeCamera("ENDCAM", frames)) return *c;
    if (level_ && mode.starts_with("replay")) {
        const auto cams = level_->replayCameras();
        const auto idx = static_cast<std::size_t>(std::atoi(mode.c_str() + 6));
        if (idx < cams.size()) return cams[idx];
    }
    if (level_ && (mode == "chase" || (mode.empty() && !car_ && !model_))) {
        const glm::mat4 at = car_ ? car_->transform() : level_->spawn(0).value_or(glm::mat4(1));
        const glm::vec3 p(at[3]), back = glm::normalize(glm::vec3(at[2]));
        return Camera::lookAt(p + back * 2.2f + glm::vec3(0, 0.7f, 0), p + glm::vec3(0, 0.3f, 0) - back);
    }
    Camera c = Camera::orbit(target_, yaw_, pitch_, dist_);
    c.nearZ = std::max(0.01f, dist_ * 0.01f);
    c.farZ = level_ ? 1000.0f : dist_ * 20.0f + radius_ * 4.0f;
    return c;
}

glm::vec4 SceneView::clearColor() const
{
    return level_ ? level_->clearColor() : glm::vec4(0.35f, 0.38f, 0.42f, 1.0f);
}

void SceneView::draw(render::IRenderer& r, const render::Rect& vp)
{
    const Camera cam = camera();
    auto extra = [&](const DrawContext& dc) {
        DrawContext d = dc;
        d.lodOverride = spec_.lod;
        if (car_) car_->draw(d);
        if (model_) model_->draw(d);
        if (pkg_) pkg_->draw(d);
    };
    if (level_) {
        level_->render(r, cam, vp, extra);
        return;
    }
    render::SceneParams sp;
    sp.view = cam.view();
    sp.projection = cam.projection(static_cast<float>(vp.w) / static_cast<float>(std::max(vp.h, 1)));
    sp.cameraPosition = cam.position();
    sp.ambient = look_.ambient;
    sp.sun.direction = glm::normalize(glm::vec3(-0.4f, -0.8f, -0.45f)); // viewer key light (no level lights)
    sp.sun.color = glm::vec3(1);
    sp.shadows = false;
    r.setViewport(vp);
    r.setScene(sp);
    DrawContext dc;
    dc.renderer = &r;
    dc.view = sp.view;
    dc.eye = sp.cameraPosition;
    dc.env = &env_;
    extra(dc);
}

bool SceneView::renderFrame(render::IRenderer& r, int w, int h)
{
    if (!r.beginFrame(clearColor())) return false;
    draw(r, {0, 0, w, h});
    r.endFrame();
    return true;
}

} // namespace hr::scene
