// Visual car assembly as built by HotRod.exe (race: cpJeep cpJeep::init (0x4293d0) / cpJeep::attachShadow (0x42a3c0); garage: cpMenu3DCar
// cpMenu3DCar::loadCar (0x4325b0)):
//  - body cmx/<CAR>.CMX, frame 1.0 (vtable+0x480 setTime(1.0)), texture override / vertex colour / env factor
//    from the paint (below);
//  - wheels "<Tires.ini name>_L.cmx" at TIRE_FRONT_LEFT and TIRE_BACK_LEFT, "_R.cmx" at the right nodes
//    (no rims part => "STOCK_B");
//  - Car_DiskBrake_01.CMX at the four tyre nodes when the car has rotors (+0x18);
//  - Car_BrakeLight_01.cmx at BRAKELIGHT_01/02 (billboard, additive);
//  - FX_TAILPIPEFLAME_01.CMX at BOOST_NODE_01/02, created hidden, only for cars with nitrous (+400);
//  - Car_LicensePlate_01.CMX only if the car has a LICENSEPLATE_01 node (no retail car has one);
//  - Car_Shadow.CMX under the car root.
// Paint (Car_ApplyPaintRecord (0x46ae20) and the two loaders):
//  - gloss 0 (no paint job): override "images\CandyCoat_<CAR_CMX minus a trailing _01>_Body.tga" (rusty);
//  - gloss > 0 with a decal: override = the decal TGA from paintshop/<CAR>/ (FindFirstFile order);
//  - gloss > 0 without a decal: no override (the CMX's CANDYCOAT_<CAR>_BODY00.TGA);
//  - vertex colour = paint RGB (clamped, *255 rounded), env factor alpha 0/0x10/0x30/0x60 for gloss 0..3.
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "scene/model.h"

namespace hr::scene {

struct CarPaint {
    glm::vec3 color{1.0f}; // 0..1 (profile paintRGB / RacerNN R,G,B)
    int gloss = 1;         // 0 none, 1 stock gloss, 2 custom, 3 deluxe custom (paintType)
    int decal = -1;        // index into decals(), -1 none
};

enum class CarPart : std::uint8_t {
    Rims,         // variant = Tires.ini name ("Stock_B", "Hub_01", "Hub_02", "WW", "Race_01".."Race_04")
    DiskBrakes,   // "" off, anything else on
    Boost,        // tail-pipe flame models present (nitrous); "" off
    LicensePlate, // only effective on cars with a LICENSEPLATE_01 node
};

class CarVisual {
public:
    // carCmx: "CarA_01", "CARA_01.CMX" or "cmx/CARA_01.CMX".
    static std::unique_ptr<CarVisual> create(SceneContext& ctx, std::string_view carCmx, std::string& error);
    ~CarVisual();

    const std::string& name() const { return name_; } // CMX base name as given ("CarA_01")

    void setPaint(const CarPaint& p);
    const CarPaint& paint() const { return paint_; }
    // Paint-shop decal TGAs for this car (paintshop/<CAR>/*.tga, name order).
    const std::vector<std::string>& decals() const { return decals_; }

    bool setPart(CarPart slot, std::string_view variant);
    const std::string& rims() const { return rims_; }

    void setWheelSpin(float radians); // rolling angle, positive = forward
    void setSteer(float radians);     // front wheels, positive = left
    void setBrakeLights(bool on);
    void setFlames(bool on);
    void setShadow(bool on); // Car_Shadow.CMX (the menu 3D car draws body + wheels only)
    // Every model instance of the assembly, body first (asset checks).
    std::vector<const ModelInstance*> instances() const;

    void setTransform(const glm::mat4& renderWorld) { body_->setTransform(renderWorld); }
    const glm::mat4& transform() const { return body_->transform(); }
    void update(double seconds); // flame animation
    void draw(const DrawContext& ctx);

    ModelInstance& body() { return *body_; }

private:
    CarVisual() = default;
    std::unique_ptr<ModelInstance> instance(std::string_view cmx, bool required);
    void updateWheelLocals();

    SceneContext* ctx_ = nullptr;
    std::string name_, upper_;
    CarPaint paint_;
    std::string rims_;
    std::vector<std::string> decals_;
    std::unique_ptr<ModelInstance> body_, shadow_, plate_;
    std::unique_ptr<ModelInstance> wheels_[4], disks_[4], brakeLights_[2], flames_[2];
    int tireNode_[4] = {-1, -1, -1, -1}; // FL, FR, BL, BR (cpMenu3DCar order)
    float spin_ = 0, steer_ = 0;
    bool flamesOn_ = false;
};

} // namespace hr::scene
