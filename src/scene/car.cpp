#include "scene/car.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include "core/log.h"

namespace hr::scene {

namespace {

std::string upper(std::string_view s)
{
    std::string o(s);
    for (auto& c : o) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return o;
}

std::string baseName(std::string_view s)
{
    if (auto p = s.find_last_of("/\\"); p != std::string_view::npos) s.remove_prefix(p + 1);
    if (s.size() > 4 && upper(s.substr(s.size() - 4)) == ".CMX") s.remove_suffix(4);
    return std::string(s);
}

constexpr const char* kTireNodes[4] = {"TIRE_FRONT_LEFT", "TIRE_FRONT_RIGHT", "TIRE_BACK_LEFT", "TIRE_BACK_RIGHT"};

} // namespace

CarVisual::~CarVisual() = default;

std::unique_ptr<ModelInstance> CarVisual::instance(std::string_view cmx, bool required)
{
    std::string err;
    auto m = ctx_->model(cmx, &err);
    if (!m) {
        if (required) core::log::warn("car {}: {}", name_, err);
        return nullptr;
    }
    auto inst = std::make_unique<ModelInstance>(std::move(m));
    inst->setTime(1.0);
    return inst;
}

std::unique_ptr<CarVisual> CarVisual::create(SceneContext& ctx, std::string_view carCmx, std::string& error)
{
    std::unique_ptr<CarVisual> car(new CarVisual);
    car->ctx_ = &ctx;
    car->name_ = baseName(carCmx);
    car->upper_ = upper(car->name_);
    car->body_ = car->instance(car->upper_ + ".CMX", true);
    if (!car->body_) {
        error = "cannot load car model " + car->upper_ + ".CMX";
        return nullptr;
    }
    car->body_->style.overrideFlag = true; // setTextureOverride(tex, 1) in both loaders
    for (int i = 0; i < 4; ++i) car->tireNode_[i] = car->body_->findNode(kTireNodes[i]);
    car->shadow_ = car->instance("Car_Shadow.CMX", true);
    if (car->shadow_) car->body_->attach(0, car->shadow_.get());
    for (int i = 0; i < 2; ++i) {
        const int node = car->body_->findNode(i == 0 ? "BRAKELIGHT_01" : "BRAKELIGHT_02");
        if (node < 0) continue;
        car->brakeLights_[i] = car->instance("Car_BrakeLight_01.cmx", true);
        if (!car->brakeLights_[i]) continue;
        car->brakeLights_[i]->setHidden(true);
        car->body_->attach(node, car->brakeLights_[i].get());
    }
    for (const auto& f : ctx.vfs().list("paintshop/" + car->upper_, false))
        if (f.path.size() > 4 && f.path.ends_with(".tga")) car->decals_.push_back(f.path);
    std::sort(car->decals_.begin(), car->decals_.end());
    car->setPart(CarPart::Rims, "STOCK_B");
    car->setPaint(CarPaint{});
    return car;
}

void CarVisual::setPaint(const CarPaint& p)
{
    paint_ = p;
    paint_.gloss = std::clamp(p.gloss, 0, 3);
    InstanceStyle& s = body_->style;
    // Bytes = round(clamp(c, 0, 1) * 255) (cpMenu3DCar::loadCar (0x4325b0) / cpJeep::init (0x4293d0)).
    for (int i = 0; i < 3; ++i) s.vertexColor[i] = std::round(std::clamp(p.color[i], 0.0f, 1.0f) * 255.0f) / 255.0f;
    static constexpr float kEnv[4] = {0.0f, 0x10 / 255.0f, 0x30 / 255.0f, 0x60 / 255.0f};
    s.envFactor = kEnv[paint_.gloss];
    s.textureOverride = 0;
    if (paint_.gloss == 0) {
        std::string n = name_;
        if (!n.empty() && n.back() == '1' && n.size() >= 3) n.resize(n.size() - 3); // "CarA_01" -> "CarA"
        s.textureOverride = ctx_->textures.file("images/CandyCoat_" + n + "_Body.tga");
    } else if (paint_.decal >= 0 && paint_.decal < static_cast<int>(decals_.size())) {
        s.textureOverride = ctx_->textures.file(decals_[paint_.decal]);
    }
}

bool CarVisual::setPart(CarPart slot, std::string_view variant)
{
    switch (slot) {
    case CarPart::Rims: {
        std::string tire = variant.empty() ? std::string("STOCK_B") : std::string(variant);
        std::unique_ptr<ModelInstance> w[4];
        for (int i = 0; i < 4; ++i) {
            if (tireNode_[i] < 0) continue;
            w[i] = instance(tire + ((i & 1) ? "_R.cmx" : "_L.cmx"), true);
            if (!w[i]) return false;
        }
        for (int i = 0; i < 4; ++i) {
            if (wheels_[i]) body_->detach(wheels_[i].get());
            wheels_[i] = std::move(w[i]);
            if (wheels_[i]) body_->attach(tireNode_[i], wheels_[i].get());
        }
        rims_ = tire;
        updateWheelLocals();
        return true;
    }
    case CarPart::DiskBrakes:
        for (int i = 0; i < 4; ++i) {
            if (disks_[i]) body_->detach(disks_[i].get());
            disks_[i].reset();
            if (variant.empty() || tireNode_[i] < 0) continue;
            disks_[i] = instance("Car_DiskBrake_01.CMX", true);
            if (disks_[i]) body_->attach(tireNode_[i], disks_[i].get());
        }
        updateWheelLocals();
        return true;
    case CarPart::Boost:
        for (int i = 0; i < 2; ++i) {
            if (flames_[i]) body_->detach(flames_[i].get());
            flames_[i].reset();
            const int node = body_->findNode(i == 0 ? "BOOST_NODE_01" : "BOOST_NODE_02");
            if (variant.empty() || node < 0) continue;
            flames_[i] = instance("FX_TAILPIPEFLAME_01.CMX", true);
            if (!flames_[i]) continue;
            flames_[i]->setLooping(true);
            flames_[i]->setTime(0);
            flames_[i]->setHidden(!flamesOn_);
            body_->attach(node, flames_[i].get());
        }
        return true;
    case CarPart::LicensePlate: {
        if (plate_) body_->detach(plate_.get());
        plate_.reset();
        const int node = body_->findNode("LICENSEPLATE_01");
        if (variant.empty() || node < 0) return node >= 0 || variant.empty();
        plate_ = instance("Car_LicensePlate_01.CMX", true);
        if (plate_) body_->attach(node, plate_.get());
        return plate_ != nullptr;
    }
    }
    return false;
}

void CarVisual::updateWheelLocals()
{
    for (int i = 0; i < 4; ++i) {
        const float steer = i < 2 ? steer_ : 0.0f;
        const glm::mat4 st = glm::rotate(glm::mat4(1), steer, glm::vec3(0, 1, 0));
        // Rolling forward (render -Z): the tyre top moves towards -Z => negative rotation about +X.
        if (wheels_[i]) body_->setAttachmentLocal(wheels_[i].get(), st * glm::rotate(glm::mat4(1), -spin_, {1, 0, 0}));
        if (disks_[i]) body_->setAttachmentLocal(disks_[i].get(), st);
    }
}

void CarVisual::setWheelSpin(float radians)
{
    spin_ = radians;
    updateWheelLocals();
}

void CarVisual::setSteer(float radians)
{
    steer_ = radians;
    updateWheelLocals();
}

void CarVisual::setBrakeLights(bool on)
{
    for (auto& b : brakeLights_)
        if (b) b->setHidden(!on);
}

void CarVisual::setFlames(bool on)
{
    flamesOn_ = on;
    for (auto& f : flames_)
        if (f) f->setHidden(!on);
}

void CarVisual::setShadow(bool on)
{
    if (shadow_) shadow_->setHidden(!on);
}

void CarVisual::update(double seconds)
{
    for (auto& f : flames_)
        if (f && flamesOn_) f->advance(seconds);
}

void CarVisual::draw(const DrawContext& ctx) { body_->draw(ctx); }

std::vector<const ModelInstance*> CarVisual::instances() const
{
    std::vector<const ModelInstance*> out{body_.get()};
    for (const auto* p : {&shadow_, &plate_, &brakeLights_[0], &brakeLights_[1], &flames_[0], &flames_[1]})
        if (*p) out.push_back(p->get());
    for (int i = 0; i < 4; ++i) {
        if (wheels_[i]) out.push_back(wheels_[i].get());
        if (disks_[i]) out.push_back(disks_[i].get());
    }
    return out;
}

} // namespace hr::scene
