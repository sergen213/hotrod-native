#include "scene/selftest_ops.h"

#include <format>

#include <nlohmann/json.hpp>

#include "devtools/selftest.h"
#include "scene/view.h"

namespace hr::scene {

namespace {

// Owned through ctx.scratch; the app's RunnerHooks::release clears scratch before the renderer dies.
struct ViewState {
    std::unique_ptr<SceneContext> ctx;
    std::unique_ptr<SceneView> view;
    ~ViewState() { view.reset(); }
};

} // namespace

void registerSelfTestOps()
{
    devtools::registerOp("scene_view", [](devtools::Context& ctx, const nlohmann::json& a) {
        if (!ctx.vfs) return devtools::StepResult::fail("no game data mounted");
        if (!ctx.renderer) return devtools::StepResult::fail("scene_view needs a renderer");
        ViewSpec s;
        s.level = a.value("level", std::string{});
        s.car = a.value("car", std::string{});
        s.model = a.value("model", std::string{});
        s.pkg = a.value("pkg", std::string{});
        s.rims = a.value("rims", std::string{});
        s.camera = a.value("camera", std::string{});
        if (auto c = a.find("color"); c != a.end() && c->is_array() && c->size() == 3)
            s.color = {c->at(0).get<float>(), c->at(1).get<float>(), c->at(2).get<float>()};
        s.gloss = a.value("gloss", s.gloss);
        s.decal = a.value("decal", s.decal);
        s.lod = a.value("lod", s.lod);
        s.yaw = a.value("yaw", s.yaw);
        s.pitch = a.value("pitch", s.pitch);
        s.dist = a.value("dist", s.dist);
        s.time = a.value("time", s.time);
        s.brake = a.value("brake", false);
        s.flames = a.value("flames", false);
        s.disks = a.value("disks", false);
        s.textureDetailLow = a.value("texture_detail", std::string("high")) == "low";

        auto st = std::make_shared<ViewState>();
        ctx.scratch.erase("scene_view"); // drop a previous view before building the next one
        st->ctx = std::make_unique<SceneContext>(*ctx.renderer, *ctx.vfs);
        std::string err;
        st->view = SceneView::create(*st->ctx, s, err);
        if (!st->view) return devtools::StepResult::fail(err);
        ViewState* raw = st.get(); // not a shared_ptr: drawFrame must not keep GPU objects past release
        ctx.scratch["scene_view"] = std::move(st);
        auto pump = ctx.pumpEvents;
        ctx.drawFrame = [raw, pump](render::IRenderer& r) {
            if (pump) pump();
            std::vector<std::uint8_t> px;
            int w = 0, h = 0;
            // Window size = last frame size; the first call primes it with an empty frame.
            if (!r.readback(px, w, h) || w <= 0 || h <= 0) {
                if (r.beginFrame(raw->view->clearColor())) r.endFrame();
                if (!r.readback(px, w, h)) return;
            }
            raw->view->renderFrame(r, w, h);
        };
        return devtools::StepResult::pass(std::format("level '{}' car '{}' model '{}'", s.level, s.car, s.model));
    });
}

} // namespace hr::scene
