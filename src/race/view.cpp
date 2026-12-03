#include "race/view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>

#include <glm/gtc/matrix_transform.hpp>

#include "core/log.h"
#include "game/data.h"
#include "net/race_link.h"
#include "scene/space.h"

namespace hr::race {

namespace {

constexpr float kFov = 0.87266463f; // Camera_SetModeFov (0x41a2f0) mode 0/3: 50 deg (pi/180 * 50)
constexpr float kShowroomFov = 1.1344640f; // Level_LoadShowroom (0x41f540) showroom camera: 65 deg (pi/180 * 65)
constexpr const char* kPkgs[4] = {"FX_PEELOUTSMOKE_01_PKG.PKG", "FX_TAILPIPEFLAMESMOKE_PKG_01.PKG", "FX_CAR_SMOKE.PKG",
                                  "E_CAR_SMOKE_BLACK.PKG"};
// Start-line flare cpCMXEntities RACE_3/2/1/GO (TRACK_TEST_00, TRACK_02, TRACK_DRAG_01, all at the start line on the
// centre line) stay hidden: none of the original's race captures (analysis/reference/screens/race_*) shows them, and
// drawn they are an animated additive beam in the middle of the road.
constexpr std::size_t kSkidPool = 0x800; // Skid_CreatePool (0x467d80): addCMXResource("FX_Skidmark.CMX", 0x800)
constexpr float kSkidStep = 0.1f;        // Race_LaySkidMarks (0x46a980) [0x477dc8]: one mark per 0.1 units of tyre travel
constexpr float kSkidY = 0.025f;         // Race_LaySkidMarks+0x19c 0x46ab1c: marks sit at world y = 0.025
// renderer.timeOfDay hours: "dusk" just before sunset, "night" at midnight; "cycle" runs a 24-hour day in 12 minutes of
// racing, kept across races of a session and starting in the late afternoon.
constexpr double kDuskHours = 17.7, kNightHours = 0.0, kCycleHoursPerSecond = 24.0 / (12.0 * 60.0);
double g_cycleHours = 16.5;
constexpr float kHeadlightsOn = 0.25f; // LevelScene::nightAmount above which the cars drive with headlights

// Headlamp lens centres per retail body (Cine car space, right side; the left side mirrors x). Retail CMX have no
// headlight nodes: measured on each body mesh as the front-facing, unpainted (texture alpha 255), bright lens
// triangles; CARC/CARD (pods) and CARH (lamps hidden in the grille) placed by eye on a front view.
struct Headlamps {
    std::string_view car;
    int n;
    glm::vec3 lens[2];
};
constexpr Headlamps kHeadlamps[] = {
    {"CARA_01", 1, {{0.147f, 0.420f, 0.742f}}},
    {"CARB_01", 1, {{0.171f, 0.357f, 0.771f}}},
    {"CARC_01", 1, {{0.210f, 0.370f, 0.947f}}},
    {"CARD_01", 1, {{0.260f, 0.366f, 0.938f}}},
    {"CARE_01", 2, {{0.295f, 0.288f, 0.954f}, {0.223f, 0.288f, 0.962f}}},
    {"CARF_01", 2, {{0.200f, 0.248f, 0.857f}, {0.271f, 0.248f, 0.853f}}},
    {"CARG_01", 1, {{0.240f, 0.217f, 0.876f}}},
    {"CARH_01", 1, {{0.225f, 0.250f, 0.866f}}},
    {"CARI_01", 2, {{0.303f, 0.282f, 0.900f}, {0.232f, 0.281f, 0.900f}}},
    {"CARJ_01", 2, {{0.220f, 0.257f, 0.892f}, {0.294f, 0.258f, 0.892f}}},
    {"CARK_01", 1, {{0.292f, 0.297f, 0.956f}}},
    {"CARL_01", 2, {{0.287f, 0.257f, 1.005f}, {0.211f, 0.258f, 1.005f}}},
    {"CARM_01", 1, {{0.280f, 0.251f, 0.860f}}},
    {"CARN_01", 2, {{0.321f, 0.254f, 0.970f}, {0.243f, 0.254f, 0.973f}}},
    {"CARO_01", 2, {{0.155f, 0.268f, 0.936f}, {0.298f, 0.268f, 0.936f}}},
    {"CARP_01", 2, {{0.224f, 0.268f, 0.960f}, {0.295f, 0.268f, 0.952f}}},
    {"CARQ_01", 1, {{0.239f, 0.244f, 0.878f}}},
    {"CARR_01", 1, {{0.277f, 0.274f, 0.818f}}},
    {"CARS_01", 1, {{0.209f, 0.246f, 0.930f}}},
    {"CART_01", 1, {{0.270f, 0.235f, 0.881f}}},
};

// "CarA_01", "CARA_01.CMX" or "cmx/CARA_01.CMX" => its table row (mod cars: none).
const Headlamps* headlamps(std::string_view carCmx)
{
    carCmx = carCmx.substr(carCmx.find_last_of('/') + 1);
    carCmx = carCmx.substr(0, carCmx.find('.'));
    for (const auto& h : kHeadlamps)
        if (std::ranges::equal(h.car, carCmx, [](char a, char b) { return a == std::toupper(static_cast<unsigned char>(b)); }))
            return &h;
    return nullptr;
}

double lastKey(const formats::level::Level& lvl, std::string_view node)
{
    const auto* n = lvl.scene.findNode(node);
    return n && !n->keys.empty() ? n->keys.back().time : 0.0;
}

scene::Camera withLens(scene::Camera c)
{
    c.fovY = kFov;
    c.nearZ = 0.05f;
    c.farZ = 10000.0f;
    return c;
}

} // namespace

RaceView::~RaceView()
{
    if (ctx_) {
        if (glowMesh_) ctx_->renderer().destroyMesh(glowMesh_);
        if (glowTex_) ctx_->renderer().destroyTexture(glowTex_);
    }
    for (auto& f : fx_) f.reset();
    for (auto& c : cars_) c.visual.reset();
    level_.reset();
}

void RaceView::setLighting(bool sunShadows, std::string_view timeOfDay)
{
    // Car_Shadow.CMX stays with sun shadows: it is the cars' contact shadow, which an overhead sun (TRACK_01) hides
    // under the body, leaving the cars floating over the road.
    level_->setSunShadows(sunShadows);
    timeOfDay_ = timeOfDay;
    if (timeOfDay_ == "dusk") level_->setTimeOfDay(kDuskHours);
    else if (timeOfDay_ == "night") level_->setTimeOfDay(kNightHours);
    else if (timeOfDay_ == "cycle") level_->setTimeOfDay(g_cycleHours);
    else level_->setTimeOfDay(std::nullopt);
}

std::unique_ptr<RaceView> RaceView::create(scene::SceneContext& ctx, const RaceSetup& setup, std::string& error)
{
    std::unique_ptr<RaceView> v(new RaceView);
    v->ctx_ = &ctx;
    v->level_ = scene::LevelScene::load(ctx, setup.level.empty() ? levelForLocation(setup.location) : setup.level, error);
    if (!v->level_) return nullptr;
    for (const auto& o : v->level_->level().physicsObjects) {
        if (!o.collisionEnabled || o.phantom) continue;
        const auto tris = formats::level::collisionTriangles(o);
        for (std::size_t t = 0; t + 2 < tris.size(); t += 3) {
            const glm::vec3 a = scene::toRender(tris[t]), b = scene::toRender(tris[t + 1]), c = scene::toRender(tris[t + 2]);
            const glm::vec3 n = glm::cross(b - a, c - a);
            const float len = glm::length(n);
            if (len > 1e-8f && std::abs(n.y) / len > 0.7f) v->floor_.insert(v->floor_.end(), {a, b, c});
        }
    }
    for (int i = 0; i < 2; ++i) {
        const CarSpec* spec = i == 0 ? &setup.player : (setup.opponent ? &*setup.opponent : nullptr);
        if (!spec) continue;
        Car& c = v->cars_[static_cast<std::size_t>(i)];
        c.visual = scene::CarVisual::create(ctx, spec->cmx, error);
        if (!c.visual) return nullptr;
        scene::CarPaint p;
        p.color = spec->color;
        p.gloss = spec->gloss;
        const auto& decals = c.visual->decals();
        // Paint shop names ("Paintshop\\CARA_01\\X.tga") vs scene paths: compare the file names only.
        auto file = [](std::string_view n) { return n.substr(n.find_last_of("/\\") + 1); };
        for (std::size_t d = 0; d < decals.size(); ++d)
            if (!spec->decal.empty() && game::equalsNoCase(file(decals[d]), file(spec->decal))) p.decal = static_cast<int>(d);
        c.visual->setPaint(p);
        c.visual->setPart(scene::CarPart::Rims, spec->rims);
        c.visual->setPart(scene::CarPart::Boost, spec->nitroLevel ? "on" : "");
        const int lane = setup.net && !setup.net->isHost() ? 1 - i : i; // MP client drives SPAWNPOINT02
        c.spawn = v->level_->spawn(lane).value_or(glm::mat4(1));
        // Level_LoadShowroom (0x41f540) (showroom/car lot) places the car at SPAWNPOINT01's location only (Car_PlaceAtSpawnPoint (0x42a400)), keeping
        // the model's own orientation.
        if (setup.type == RaceType::Showroom) c.spawn = glm::translate(glm::mat4(1), glm::vec3(c.spawn[3]));
        c.present = true;
        c.grounded = setup.type != RaceType::Showroom;
    }
    for (int i = 0; i < 4; ++i) {
        std::string e;
        v->fx_[static_cast<std::size_t>(i)] = scene::ParticlePackage::load(ctx, kPkgs[i], e);
        if (auto& f = v->fx_[static_cast<std::size_t>(i)]) f->setEmitting(false);
        else core::log::warn("race: effect {}: {}", kPkgs[i], e);
    }
    // cpJeep init cpJeep::init (0x4293d0): CAR_CAM_01..04 of Car_Cam.cmx relative to the car (distance, forward part, rest).
    if (auto cam = ctx.model("Car_Cam.cmx", &error)) {
        static constexpr const char* kNodes[4] = {"CAR_CAM_01", "CAR_CAM_02", "CAR_CAM_03", "CAR_CAM_04"};
        for (int i = 0; i < 4; ++i) {
            const auto& sc = cam->scene();
            const auto* n = sc.findNode(kNodes[i]);
            if (!n) continue;
            const glm::vec3 p(sc.worldTransform(static_cast<int>(n - sc.nodes.data()))[3]);
            const float d = glm::length(p);
            if (d <= 0) continue;
            const glm::vec3 dir = p / d;
            auto& cc = v->carCams_[static_cast<std::size_t>(i)];
            cc.dist = d;
            cc.scale = dir.z; // forward = Cine +Z
            cc.offset = scene::toRender(dir - glm::vec3(0, 0, dir.z));
        }
    }
    if (auto m = ctx.model("FX_Skidmark.CMX", &error)) {
        v->skidMax_ = m->animLength(); // cpHierManager::getMaxTime (60 key frames)
        v->skidModel_ = std::make_unique<scene::ModelInstance>(std::move(m));
        v->skids_.resize(kSkidPool);
    } else {
        core::log::warn("race: FX_Skidmark.CMX: {}", error);
    }
    { // headlight glow: white, alpha (1 - r)^2 over a 64x64 disc; a unit quad drawn camera-facing
        constexpr int n = 64;
        std::vector<std::uint8_t> px(n * n * 4, 255);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float r = std::min(1.0f, glm::length(glm::vec2(x + 0.5f, y + 0.5f) / (n * 0.5f) - 1.0f));
                px[static_cast<std::size_t>(y * n + x) * 4 + 3] = static_cast<std::uint8_t>((1 - r) * (1 - r) * 255.0f);
            }
        render::TextureDesc td;
        td.width = td.height = n;
        td.filter = render::Filter::Linear;
        td.wrapU = td.wrapV = render::Wrap::Clamp;
        td.generateMips = false;
        td.pixels = px;
        td.debugName = "headlight_glow";
        v->glowTex_ = ctx.renderer().createTexture(td);
        render::Vertex q[4];
        const glm::vec2 corners[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 4; ++i) {
            q[i].position = glm::vec3(corners[i], 0);
            q[i].uv0 = corners[i] * 0.5f + 0.5f;
        }
        const std::uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
        render::MeshDesc md;
        md.vertices = q;
        md.indices = idx;
        md.debugName = "headlight_glow";
        v->glowMesh_ = ctx.renderer().createMesh(md);
    }
    error.clear();
    v->restart(false);
    return v;
}

TrackFacts RaceView::trackFacts() const
{
    TrackFacts t;
    const auto& tr = level_->track();
    if (tr.raceLength > 0) t.raceLength = tr.raceLength;
    for (int i = 0; i < 2; ++i)
        if (tr.spawn[static_cast<std::size_t>(i)]) t.laneX[static_cast<std::size_t>(i)] = -tr.spawn[static_cast<std::size_t>(i)]->position.x;
    t.startCamFrames = lastKey(level_->level(), "STARTCAM");
    t.endCamFrames = lastKey(level_->level(), "ENDCAM");
    return t;
}

void RaceView::restart(bool replay)
{
    replay_ = replay;
    for (auto& c : cars_) {
        c.prev = c.cur = {};
        settle(c, c.cur);
        c.prev = c.cur;
        c.fxTimer = 0;
        c.skidPrev = false;
    }
    for (auto& m : skids_) m.age = -1; // Race_RestartForReplay (0x4230d0) -> Skid_ResetPool (0x467cd0)
    // Camera_InitChaseAtCar (0x41a0f0): at the car, moveBackward(3.1), moveUp(0.75); sub mode 0.
    const glm::mat4 m = carMatrix(cars_[0], 1.0);
    camCur_ = camPrev_ = glm::vec3(m[3]) + glm::normalize(glm::vec3(m[2])) * 3.1f + glm::vec3(0, 0.75f, 0);
    target_ = targetPrev_ = glm::vec3(m[3]);
    saved_ = savedPrev_ = camCur_;
    rollPrev_ = roll_;
    handoff_ = false;
    camTimePrev_ = camTimeCur_ = 0;
    if (!replay) sub_ = 0;
}

void RaceView::switchCamera()
{
    sub_ = (sub_ + 1) % 5;
    if (sub_ > 2) sub_ = 0; // Camera_SetCarCamSubMode (0x41b3e0) clamps sub modes > 2 to the chase cam
}

float RaceView::floorY(const glm::vec3& p, float below) const
{
    float best = std::numeric_limits<float>::quiet_NaN();
    for (std::size_t t = 0; t + 2 < floor_.size(); t += 3) {
        const glm::vec3 &a = floor_[t], &b = floor_[t + 1], &c = floor_[t + 2];
        const float d = (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
        if (std::abs(d) < 1e-9f) continue;
        const float u = ((p.x - a.x) * (c.z - a.z) - (c.x - a.x) * (p.z - a.z)) / d;
        const float w = ((b.x - a.x) * (p.z - a.z) - (p.x - a.x) * (b.z - a.z)) / d;
        if (u < 0 || w < 0 || u + w > 1) continue;
        const float y = a.y + u * (b.y - a.y) + w * (c.y - a.y);
        if (y <= below && !(y <= best)) best = y;
    }
    return best;
}

void RaceView::settle(const Car& c, Pose& p) const
{
    p.y = c.spawn[3].y;
    p.slope = 0;
    if (!c.grounded) return;
    constexpr float kAxle = 0.65f; // half the wheelbase (TIRE_FRONT/BACK z = +0.66 / -0.64)
    glm::mat4 m = glm::translate(c.spawn, glm::vec3(-p.lat, 0, -p.dist));
    m = glm::rotate(m, static_cast<float>(p.heading), glm::vec3(0, 1, 0));
    const glm::vec3 o(m[3]), f = -glm::normalize(glm::vec3(m[2])) * kAxle;
    const float below = o.y + 1.0f; // the floor is at or under the spawn on every track
    const float h = floorY(o, below), hf = floorY(o + f, below), hb = floorY(o - f, below);
    if (!std::isnan(h)) p.y = h;
    if (!std::isnan(hf) && !std::isnan(hb)) p.slope = std::atan2(hf - hb, 2.0f * kAxle);
}

glm::mat4 RaceView::carMatrix(const Car& c, double a) const
{
    auto lerp = [a](double x, double y) { return static_cast<float>(x + (y - x) * a); };
    glm::mat4 m = c.spawn;
    m = glm::translate(m, glm::vec3(-lerp(c.prev.lat, c.cur.lat), 0, -lerp(c.prev.dist, c.cur.dist)));
    m[3].y = lerp(c.prev.y, c.cur.y);
    m = glm::rotate(m, lerp(c.prev.heading, c.cur.heading), glm::vec3(0, 1, 0));
    m = glm::rotate(m, lerp(c.prev.pitch + c.prev.slope, c.cur.pitch + c.cur.slope), glm::vec3(1, 0, 0));
    return m;
}

glm::vec3 RaceView::carPosCine(int car) const
{
    return scene::toCine(glm::vec3(carMatrix(cars_[static_cast<std::size_t>(car & 1)], 1.0)[3]));
}

void RaceView::emitAt(int pkg, const Car& c, std::string_view node, double alpha)
{
    auto& f = fx_[static_cast<std::size_t>(pkg)];
    if (!f || !c.visual) return;
    auto& body = c.visual->body();
    const glm::mat4 car = carMatrix(c, alpha);
    body.setTransform(car);
    glm::mat4 at = car;
    if (!node.empty()) {
        const int n = body.findNode(node);
        if (n < 0) return;
        at = body.nodeWorld(n);
    }
    f->emitBurst(glm::translate(glm::mat4(1), glm::vec3(at[3])), glm::mat3(car));
}

void RaceView::addSkid(const glm::vec3& pos, const glm::mat3& rot)
{
    // Skid_AddMark (0x467c30): the first free entry, else the oldest one.
    SkidMark* slot = nullptr;
    float oldest = -1000.0f; // k_ViewOldestAgeInit [0x479f04]
    for (auto& m : skids_) {
        if (m.age < 0) {
            slot = &m;
            break;
        }
        if (m.age > oldest) {
            oldest = m.age;
            slot = &m;
        }
    }
    if (slot) *slot = {pos, rot, 0.0f};
}

void RaceView::laySkid(Car& c, bool skid)
{
    // Race_LaySkidMarks (0x46a980) (rear tyres TIRE_BACK_LEFT/RIGHT, vehicle +0xfc/+0x100): while the skid flag (+0x344) is set,
    // marks are laid every 0.1 units from the last mark toward the tyre, flat at y 0.025, rotated to the car's
    // heading and pitch (no roll). A new skid starts at the tyre.
    if (!skid || skids_.empty() || !c.visual) {
        c.skidPrev = skid;
        return;
    }
    auto& body = c.visual->body();
    const glm::mat4 car = carMatrix(c, 1.0);
    body.setTransform(car);
    const glm::mat3 rot(glm::normalize(glm::vec3(car[0])), glm::normalize(glm::vec3(car[1])),
                        glm::normalize(glm::vec3(car[2])));
    static constexpr const char* kTires[2] = {"TIRE_BACK_LEFT", "TIRE_BACK_RIGHT"};
    for (std::size_t side = 0; side < 2; ++side) {
        const int n = body.findNode(kTires[side]);
        if (n < 0) continue;
        const glm::vec3 tire(body.nodeWorld(n)[3]);
        glm::vec3& last = c.skidLast[side];
        if (!c.skidPrev) last = tire;
        for (glm::vec3 d = tire - last; glm::length(d) > kSkidStep; d = tire - last) {
            last += glm::normalize(d) * kSkidStep;
            addSkid(glm::vec3(last.x, kSkidY, last.z), rot);
        }
    }
    c.skidPrev = skid;
}

void RaceView::effects(Car& c, std::uint32_t ev, bool nitro, bool peel, bool skid, bool broken, double dt)
{
    if (ev & physics::EvShiftUp) // cpVehiclePhysics::shiftUp (0x469160): smoke at the four tyres on every upshift
        for (const char* n : {"TIRE_FRONT_LEFT", "TIRE_FRONT_RIGHT", "TIRE_BACK_LEFT", "TIRE_BACK_RIGHT"}) emitAt(0, c, n, 1.0);
    auto every = [&](double period, auto&& fn) {
        c.fxTimer += dt;
        if (c.fxTimer >= period) {
            c.fxTimer = 0;
            fn();
        }
    };
    if (nitro) // Car_UpdateNitro (0x46a610): flame smoke at the boost nodes every 0.05 s
        every(0.05, [&] { for (const char* n : {"BOOST_NODE_01", "BOOST_NODE_02"}) emitAt(1, c, n, 1.0); });
    else if (peel) // Physics_UpdatePeelOut (0x46acc0): peel-out smoke at the rear tyres every 0.6 s
        every(0.6, [&] { for (const char* n : {"TIRE_BACK_LEFT", "TIRE_BACK_RIGHT"}) emitAt(0, c, n, 1.0); });
    else if (skid) // Car_UpdateSkidSmoke (0x46a830): skid smoke every 0.05 s
        every(0.05, [&] { for (const char* n : {"TIRE_BACK_LEFT", "TIRE_BACK_RIGHT"}) emitAt(0, c, n, 1.0); });
    if (broken) // Physics_UpdateBrokenDown (0x46bdf0): black smoke every 0.1 s (timer +0x2f0 shares the pace)
        every(0.1, [&] { emitAt(3, c, "", 1.0); });
    // FX_CAR_SMOKE.PKG (package 2) is loaded by Race_LoadEffectPackages (0x45b9f0) but no Race_EmitEffect (0x45bd60) call emits it (callers use 0, 1, 3).
}

void RaceView::tick(const RaceSession& s, double dt, std::uint32_t remoteEvents)
{
    const physics::VehicleSim* sims[2] = {&s.player(), s.opponent()};
    for (int i = 0; i < 2; ++i) {
        Car& c = cars_[static_cast<std::size_t>(i)];
        const physics::VehicleSim* v = sims[i];
        if (!c.present || !v) continue;
        c.prev = c.cur;
        c.cur = {v->distance(), v->lateral(), v->heading(), v->pitch(), c.cur.wheel + v->rearWheelSpin() * dt,
                 v->steerValue() * 0.25};
        settle(c, c.cur);
        const bool hb = i == 0 ? s.playerHandbrake()
                               : (!s.started() || v->finished() || v->hitOpponent() || v->brokenDown());
        c.visual->setBrakeLights(hb);
        c.visual->setFlames(v->nitroActive());
        c.visual->update(dt);
        effects(c, v->events(), v->nitroActive(), v->peeling(),
                i == 0 ? s.playerSkid() : (hb && std::abs(v->speed()) > 2.0), v->brokenDown(), dt);
        // Skid flag +0x344: set only by the handbrake above 2 units/s (cpVehiclePhysics::handbrake (0x468f80)), cleared every frame (cpVehiclePhysics::resetFrameInputs (0x468a80)).
        laySkid(c, hb && std::abs(v->speed()) > 2.0);
    }
    if (const net::RaceLink* n = s.net(); n && n->hasRemote() && cars_[1].present) { // cpJeepNet: not simulated
        Car& c = cars_[1];
        const net::CarState& r = n->remote();
        using F = net::CarState::Flag;
        c.prev = c.cur;
        c.cur = {r.distance, r.lateral, r.heading, r.pitch, c.cur.wheel + r.rearSpin * dt, r.steer * 0.25};
        settle(c, c.cur);
        if (c.prev.dist == 0 && c.prev.lat == 0) c.prev = c.cur;
        c.visual->setBrakeLights((r.flags & F::Handbrake) != 0);
        c.visual->setFlames((r.flags & F::Nitro) != 0);
        c.visual->update(dt);
        effects(c, remoteEvents, r.flags & F::Nitro, r.flags & F::Peel, false, r.flags & F::Broken, dt);
    }
    for (auto& f : fx_)
        if (f) f->update(dt * scene::kKeyFramesPerSecond);
    // Skid_Update (0x467cf0) (after the marks are laid): age in seconds; drawn at key time = age until the animation length.
    for (auto& m : skids_)
        if (m.age >= 0 && (m.age += static_cast<float>(dt)) >= skidMax_) m.age = -1;
    level_->update(dt);
    if (timeOfDay_ == "cycle") {
        g_cycleHours = std::fmod(g_cycleHours + dt * kCycleHoursPerSecond, 24.0);
        level_->setTimeOfDay(g_cycleHours);
    }

    // Chase camera cpHarleyCam::updateChase (0x41a650) (render space): 5 units from the target on the current bearing, 0.6 up,
    // at most 2 units of travel per frame, looking at the car (biased toward the opponent).
    camPrev_ = camCur_;
    targetPrev_ = target_;
    rollPrev_ = roll_;
    const glm::mat4 pm = carMatrix(cars_[0], 1.0);
    const glm::vec3 car(pm[3]), fwd = -glm::normalize(glm::vec3(pm[2]));
    glm::vec3 t = car;
    if (cars_[1].present) {
        const glm::vec3 d = glm::vec3(carMatrix(cars_[1], 1.0)[3]) - car;
        const float len = glm::length(d);
        if (len > 0) t += d / len * std::min(len, 5.0f) * 0.5f;
    }
    glm::vec3 h = camCur_ - t;
    h.y = 0;
    h = glm::length(h) > 1e-6f ? glm::normalize(h) : -fwd;
    glm::vec3 desired = glm::dot(h, fwd) > 0 ? t - h * 5.0f : t + h * 5.0f;
    desired.y = t.y + 0.6f;
    const glm::vec3 delta = desired - camCur_;
    const float dist = glm::length(delta);
    if (dist > 0) camCur_ += delta / dist * std::min(dist, 2.0f);
    target_ = t;
    const glm::vec3 view = glm::length(t - camCur_) > 0 ? glm::normalize(t - camCur_) : fwd;
    const double want = std::clamp(static_cast<double>(glm::cross(fwd, view).y) * 5.0, -0.2, 0.2);
    if (want > roll_ + 0.015) roll_ += 0.01;
    else if (want < roll_ - 0.015) roll_ -= 0.01;

    // Camera_UpdateFlyover (0x41c330) hand-off: before green, the camera glides from the flyover end to the chase position.
    camTimePrev_ = camTimeCur_;
    savedPrev_ = saved_;
    camTimeCur_ = s.camTime();
    if (s.flyover() && !s.over()) {
        if (auto c = level_->nodeCamera("STARTCAM", camTimeCur_)) saved_ = c->position();
        handoff_ = true;
    } else if (!s.over() && !s.started() && handoff_) {
        const glm::vec3 d = camCur_ - saved_;
        const float dd = glm::length(d);
        if (dt < dd) saved_ += d / dd * std::max(dd, 1.0f) * static_cast<float>(dt);
        else handoff_ = false;
    } else {
        handoff_ = false;
    }
}

scene::Camera RaceView::camera(const RaceSession& s, double a) const
{
    const auto fa = static_cast<float>(a);
    const glm::vec3 target = glm::mix(targetPrev_, target_, fa);
    const glm::vec3 carPos(carMatrix(cars_[0], a)[3]);
    if (orbit_) { // Showroom_Update (0x41dce0): spawn + R(sin az sin pol, cos pol, cos az sin pol) in Cine space, R = 1.65 (k_OrbitCamRadius 0x479740)
        const glm::vec3 spawn(cars_[0].spawn[3]);
        double daz = orbit_->x - orbitPrev_.x; // the azimuth wraps at 360
        daz -= 360.0 * std::round(daz / 360.0);
        const glm::dvec2 o(orbitPrev_.x + daz * a, orbitPrev_.y + (orbit_->y - orbitPrev_.y) * a);
        const double az = glm::radians(o.x), pol = glm::radians(o.y);
        const glm::vec3 off = scene::toRender(glm::vec3(glm::dvec3(std::sin(az) * std::sin(pol), std::cos(pol),
                                                                   std::cos(az) * std::sin(pol)) * 1.65));
        scene::Camera c = withLens(scene::Camera::lookAt(spawn + off, spawn));
        c.fovY = kShowroomFov;
        return c;
    }
    if (replay_) { // Camera_UpdateReplay (0x41b230) / Race_FindNearestReplayCamera (0x41f2d0): the camera entity nearest to the car (within 1000), looking at it
        const auto cams = level_->replayCameras();
        const scene::Camera* best = nullptr;
        float bestDist = 1000.0f;
        for (const auto& cam : cams)
            if (const float d = glm::length(cam.position() - carPos); d < bestDist) {
                bestDist = d;
                best = &cam;
            }
        if (best) return withLens(scene::Camera::lookAt(best->position(), carPos));
    }
    const double time = camTimePrev_ + (camTimeCur_ - camTimePrev_) * a;
    if (!replay_ && s.state() != 3 && s.state() != 4) {
        if (s.over()) {
            if (auto c = level_->nodeCamera("ENDCAM", time)) return withLens(scene::Camera::lookAt(c->position(), target));
        } else if (s.flyover()) {
            if (auto c = level_->nodeCamera("STARTCAM", time)) return withLens(scene::Camera::lookAt(c->position(), target));
        } else if (!s.started() && handoff_) {
            return withLens(scene::Camera::lookAt(glm::mix(savedPrev_, saved_, fa), target));
        }
    }
    if (sub_ == 1 || sub_ == 2) { // Camera_SetCarCamSubMode (0x41b3e0): CAR_CAM_01/02 with the car's rotation
        const auto& cc = carCams_[static_cast<std::size_t>(sub_ - 1)];
        glm::mat4 m = carMatrix(cars_[0], a);
        const glm::vec3 fwd = -glm::normalize(glm::vec3(m[2]));
        const glm::vec3 dir = fwd * static_cast<float>(cc.scale) + cc.offset;
        if (glm::length(dir) > 0) m[3] = glm::vec4(carPos + glm::normalize(dir) * static_cast<float>(cc.dist), 1);
        return withLens(scene::Camera::fromNode(m));
    }
    scene::Camera c = scene::Camera::lookAt(glm::mix(camPrev_, camCur_, fa), target);
    c.world = c.world * glm::rotate(glm::mat4(1), static_cast<float>(rollPrev_ + (roll_ - rollPrev_) * a), glm::vec3(0, 0, 1));
    return withLens(c);
}

void RaceView::draw(render::IRenderer& r, const render::Rect& vp, const RaceSession& s, double alpha)
{
    const scene::Camera cam = camera(s, alpha);
    micPos_ = scene::toCine(cam.position());
    micRight_ = scene::toCine(glm::vec3(cam.world[0]));
    for (auto& c : cars_) {
        if (!c.present) continue;
        c.visual->setTransform(carMatrix(c, alpha));
        const auto mix = [alpha](double p, double q) { return static_cast<float>(p + (q - p) * alpha); };
        c.visual->setSteer(mix(c.prev.steer, c.cur.steer));
        c.visual->setWheelSpin(mix(c.prev.wheel, c.cur.wheel));
    }
    level_->interpolate(alpha);
    // Night: per car two headlight cones (one per side, at the lens centres) with a glow on every lens, and red
    // tail-light glows at the brake-light nodes with a dim red cone onto the road behind.
    std::vector<render::SpotLight> spots;
    std::vector<glm::vec3> glows, tails;
    const float on = glm::smoothstep(kHeadlightsOn, 0.6f, level_->nightAmount());
    if (on > 0.0f) {
        for (auto& c : cars_) {
            if (!c.present) continue;
            const glm::mat4 m = c.visual->transform();
            const glm::vec3 fwd = -glm::normalize(glm::vec3(m[2])), up = glm::normalize(glm::vec3(m[1]));
            auto& body = c.visual->body();
            const auto at = [&m](glm::vec3 cine) { return glm::vec3(m * glm::vec4(scene::toRender(cine), 1)); };
            glm::vec3 brake[2];
            int nt = 0;
            for (const char* node : {"BRAKELIGHT_01", "BRAKELIGHT_02"})
                if (const int n = body.findNode(node); n >= 0) {
                    brake[nt] = glm::vec3(body.nodeWorld(n)[3]);
                    tails.push_back(brake[nt++] - fwd * 0.02f);
                }
            const Headlamps* h = headlamps(c.visual->name());
            for (const int side : {0, 1}) {
                glm::vec3 sum(0.0f);
                int k = 0;
                if (h)
                    for (; k < h->n; ++k) {
                        const glm::vec3 lens = at({side ? -h->lens[k].x : h->lens[k].x, h->lens[k].y, h->lens[k].z});
                        glows.push_back(lens + fwd * 0.02f);
                        sum += lens;
                    }
                else if (nt == 2) { // mod car: the brake light mirrored to the nose
                    const glm::vec3 rear(glm::inverse(m) * glm::vec4(brake[side], 1));
                    sum = glm::vec3(m * glm::vec4(rear.x, rear.y, -rear.z, 1));
                    glows.push_back(sum + fwd * 0.02f);
                    k = 1;
                }
                if (k == 0) continue;
                render::SpotLight sl;
                sl.position = sum / static_cast<float>(k);
                sl.direction = glm::normalize(fwd - up * 0.12f);
                sl.color = glm::vec3(1.0f, 0.93f, 0.78f) * (1.6f * on);
                sl.range = 18.0f;
                sl.cosInner = 0.978f; // 12 degrees
                sl.cosOuter = 0.906f; // 25 degrees
                spots.push_back(sl);
            }
            if (nt > 0) {
                render::SpotLight sl;
                sl.position = nt == 2 ? (brake[0] + brake[1]) * 0.5f : brake[0];
                sl.direction = glm::normalize(-fwd - up * 0.5f);
                sl.color = glm::vec3(0.35f, 0.02f, 0.01f) * on;
                sl.range = 2.5f;
                sl.cosInner = 0.7f;
                sl.cosOuter = 0.2f;
                spots.push_back(sl);
            }
        }
    }
    level_->setSpots(std::move(spots));
    level_->render(r, cam, vp, [&](const scene::DrawContext& dc) {
        for (auto& c : cars_)
            if (c.present) c.visual->draw(dc);
        if (skidModel_)
            for (const auto& m : skids_) {
                if (m.age < 0) continue;
                glm::mat4 w(m.rot);
                w[3] = glm::vec4(m.pos, 1);
                skidModel_->setTransform(w);
                skidModel_->setTime(m.age);
                skidModel_->draw(dc);
            }
        for (auto& f : fx_)
            if (f) f->draw(dc, alpha);
        if (!glowMesh_ || on <= 0.0f) return;
        render::DrawItem g;
        g.mesh = glowMesh_;
        render::Material& gm = g.material;
        gm.baseTexture = glowTex_;
        gm.blend = render::BlendMode::Additive;
        gm.cull = render::CullMode::None;
        gm.depthWrite = false;
        gm.lit = false;
        const glm::vec3 right(cam.world[0]), camUp(cam.world[1]), back(cam.world[2]);
        const auto glow = [&](const glm::vec3& p, float size) {
            g.model = glm::mat4(glm::vec4(right * size, 0), glm::vec4(camUp * size, 0), glm::vec4(back, 0), glm::vec4(p, 1));
            g.sortDepth = glm::length(p - cam.position());
            dc.renderer->draw(g);
        };
        gm.color = glm::vec4(1.0f, 0.96f, 0.88f, on);
        for (const glm::vec3& p : glows) glow(p, 0.13f);
        gm.color = glm::vec4(1.0f, 0.1f, 0.06f, 0.8f * on);
        for (const glm::vec3& p : tails) glow(p, 0.09f);
        gm.color = glm::vec4(1.0f, 0.78f, 0.5f, on); // sodium street lamps
        for (const glm::vec3& p : level_->streetLights()) glow(p, 0.7f);
    });
}

} // namespace hr::race
