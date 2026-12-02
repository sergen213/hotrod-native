// Shared pieces of the garage family of career screens: garage 0x0c, parts store 0x11, paint shop 0x10 and last
// minute tweaks 0x0d (docs/re/screens/{garage,partstore,paintshop,lastminute}.md).
#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "formats/menumap.h"
#include "game/career.h"
#include "scene/car.h"
#include "scene/level_scene.h"
#include "ui/menu.h"

namespace hr::career_ui {

namespace gsnd {
inline constexpr int KeyHit = 2, WorkOnIt = 0x0d, GarageTip = 0x14, LastMinuteTip = 0x16, PaintTip = 0x18,
                     PartsTip = 0x19;
}

// Once-per-session voice tips: g_VoiceTipPlayed_Garage (0x4a0dbc) garage, g_VoiceTipPlayed_PartsStore (0x4a0dd0) parts store, g_VoiceTipPlayed_PaintShop (0x4a0dcc) paint shop,
// g_VoiceTipPlayed_LastMinute (0x4a0dc0) last minute.

// Performance read-outs of a car (cpCarStats getters with the car's own tweaks, race.md §12).
struct CarReadout {
    int hp = 0;            // cpCarStats::getGarageHorsepower (0x406360): trunc(hp * 700 + 180)
    double traction = 0;   // cpCarStats::getHandlingLabel (0x406920) input: (wheel + suspension traction) / 2
};
CarReadout carReadout(const game::Career& c, const game::Car& car);

// One decal of the paint shop list (cpMenu3DCar::loadCar (0x4325b0)): the TGA, its 55x55 "_GUI.jpg" thumbnail and the texture's
// runtime name saved in car+0x94.
struct DecalEntry {
    int visual = -1;     // index into scene::CarVisual::decals()
    std::string thumb;   // vfs path of the thumbnail
    std::string name;    // "Paintshop\<CAR>\<file>.tga"
};
// Decals whose thumbnail exists (the paint shop skips the others, as the original's importSurface failure does).
// `tgas` = scene::CarVisual::decals() (vfs paths); indices refer to it.
std::vector<DecalEntry> paintShopDecals(const core::Vfs& vfs, const std::vector<std::string>& tgas);
// File name part of a decal name (after the last '/' or '\').
std::string decalFile(std::string_view name);

// Paint_HsvToRgb (0x4484c0) (h degrees, s, v in [0,1]) and Paint_RgbToHsv (0x4486e0) (grey: s = 0, hue -1).
glm::vec3 hsvToRgb(float h, float s, float v);
glm::vec3 rgbToHsv(glm::vec3 rgb);

// cpMenu3D car scene (cpMenu3DCar::loadCar (0x4325b0) load, cpMenu3DCar::unloadCar (0x432400) unload, cpMenu3DCar::render (0x431c10) render) drawn into a REF rect.
// GPU objects are released before the menu painter detaches from its renderer.
class CarStage {
public:
    explicit CarStage(ui::MenuSystem& m);
    ~CarStage();
    CarStage(const CarStage&) = delete;
    CarStage& operator=(const CarStage&) = delete;

    bool load(const game::Career& c, const game::Car& car); // false: renderer/model missing (logged)
    void unload();
    bool loaded() const { return car_ != nullptr; }
    scene::CarVisual* car() { return car_.get(); }

    glm::mat4 rotation{1.0f}; // car node world rotation
    // Garage apitrace (docs/re/reference-harness.md): eye (0, 0.6, 2.0) pitched -8.5 deg at (0, 0.3, 0), FOV 45.
    float fovDeg = 45.0f;
    float eyeY = 0.6f, lookY = 0.3f; // moveUp / pitchAt of the menu camera
    float dist = 2.0f;                // eye distance from the turntable axis
    float radius() const { return radius_; } // car bounding radius

    // Opaque black backdrop of the viewport (canvas pass, before the 3D pass).
    void clearViewport(const formats::menumap::Rect& r) const;
    // Slot 9: the car into canvas rect (x, y, w, h) (original: REF x0, y0, x1-x0, y1-y0 scaled to the screen).
    void render(float x, float y, float w, float h);
    void render(const formats::menumap::Rect& r)
    {
        render(static_cast<float>(r.x0), static_cast<float>(r.y0), static_cast<float>(r.x1 - r.x0),
               static_cast<float>(r.y1 - r.y0));
    }

private:
    ui::MenuSystem& menu_;
    int hook_ = 0;
    render::IRenderer* renderer_ = nullptr;
    std::unique_ptr<scene::SceneContext> ctx_;
    std::unique_ptr<scene::CarVisual> car_;
    scene::Environment env_;
    float radius_ = 2.5f;
};

std::unique_ptr<ui::Screen> makeGarage(ui::MenuSystem& m);
std::unique_ptr<ui::Screen> makePartStore(ui::MenuSystem& m);
std::unique_ptr<ui::Screen> makePaintShop(ui::MenuSystem& m);
std::unique_ptr<ui::Screen> makeLastMinute(ui::MenuSystem& m);

} // namespace hr::career_ui
