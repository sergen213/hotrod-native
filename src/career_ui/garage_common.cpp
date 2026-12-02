#include <algorithm>
#include <cmath>

#include "career_ui/garage_internal.h"
#include "core/log.h"
#include "core/vfs.h"
#include "race/setup.h"
#include "render/canvas.h"
#include "scene/camera.h"
#include "save/settings_cfg.h"

namespace hr::career_ui {

CarReadout carReadout(const game::Career& c, const game::Car& car)
{
    const race::CarSpec s = race::carSpec(c, car); // same getters as Car_BuildRaceCarRecord (0x408b20) (tweaks, engine-complete rule)
    return {static_cast<int>(s.quarterTime), (static_cast<double>(s.mods.wTrac) + s.mods.sTrac) * 0.5};
}

std::string decalFile(std::string_view name)
{
    const auto p = name.find_last_of("/\\");
    return std::string(p == std::string_view::npos ? name : name.substr(p + 1));
}

std::vector<DecalEntry> paintShopDecals(const core::Vfs& vfs, const std::vector<std::string>& list)
{
    std::vector<DecalEntry> out;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string& tga = list[i];
        // cpMenu3DCar::loadCar (0x4325b0): ".tga" -> "_GUI" + ".jpg" (the modding guide's icon naming).
        std::string thumb = tga.substr(0, tga.size() - 4) + "_GUI.jpg";
        if (!vfs.exists(thumb)) {
            core::log::warn("paint shop: decal {} has no thumbnail {}; skipped", tga, thumb);
            continue;
        }
        // [INFERENCE] runtime name = the Paintshop scan path (Paint_ScanDecalDirRecursive (0x408350) dir + "\" + file), FindFirstFile case.
        std::string orig = tga;
        const auto dirEnd = tga.find_last_of('/');
        for (const auto& f : vfs.list(tga.substr(0, dirEnd), false))
            if (game::equalsNoCase(f.path, tga) && !f.originalPath.empty()) orig = f.originalPath;
        std::ranges::replace(orig, '\\', '/');
        const auto slash = orig.find_last_of('/');
        const auto dirStart = slash == 0 ? std::string::npos : orig.find_last_of('/', slash - 1);
        const std::string dir = orig.substr(dirStart == std::string::npos ? 0 : dirStart + 1,
                                            slash - (dirStart == std::string::npos ? 0 : dirStart + 1));
        std::string name = "Paintshop\\" + dir + "\\" + orig.substr(slash + 1);
        out.push_back({static_cast<int>(i), std::move(thumb), std::move(name)});
    }
    return out;
}

glm::vec3 hsvToRgb(float h, float s, float v)
{
    if (s <= 0.0f) return {v, v, v};
    float hh = h;
    if (hh >= 360.0f) hh = 0.0f;
    hh /= 60.0f;
    const int i = static_cast<int>(std::floor(hh));
    const float f = hh - static_cast<float>(i);
    const float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i) {
    case 0: return {v, t, p};
    case 1: return {q, v, p};
    case 2: return {p, v, t};
    case 3: return {p, q, v};
    case 4: return {t, p, v};
    default: return {v, p, q};
    }
}

glm::vec3 rgbToHsv(glm::vec3 c)
{
    const float mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b});
    const float d = mx - mn;
    const float s = mx != 0.0f ? d / mx : 0.0f;
    if (s == 0.0f) return {-1.0f, 0.0f, mx};
    float h;
    if (c.r == mx) h = (c.g - c.b) / d;
    else if (c.g == mx) h = 2.0f + (c.b - c.r) / d;
    else h = 4.0f + (c.r - c.g) / d;
    h *= 60.0f;
    if (h < 0.0f) h += 360.0f;
    return {h, s, mx};
}

CarStage::CarStage(ui::MenuSystem& m) : menu_(m)
{
    hook_ = m.painter().addDetachHook([this] { unload(); });
}

CarStage::~CarStage()
{
    menu_.painter().removeDetachHook(hook_);
    unload();
}

void CarStage::unload() // cpMenu3DCar::unloadCar (0x432400)
{
    car_.reset();
    ctx_.reset();
    renderer_ = nullptr;
}

bool CarStage::load(const game::Career& c, const game::Car& car) // cpMenu3DCar::loadCar (0x4325b0)
{
    unload();
    auto* r = menu_.painter().renderer();
    const auto* vfs = menu_.services().vfs;
    if (!r || !vfs) return false;
    const race::CarSpec spec = race::carSpec(c, car);
    ctx_ = std::make_unique<scene::SceneContext>(*r, *vfs);
    renderer_ = r;
    std::string err;
    car_ = scene::CarVisual::create(*ctx_, spec.cmx, err);
    if (!car_) {
        core::log::error("garage: {}", err);
        unload();
        return false;
    }
    scene::CarPaint p;
    p.color = spec.color;
    p.gloss = spec.gloss;
    if (!spec.decal.empty()) {
        const auto& d = car_->decals();
        for (std::size_t i = 0; i < d.size(); ++i)
            if (game::equalsNoCase(decalFile(d[i]), decalFile(spec.decal))) p.decal = static_cast<int>(i);
    }
    car_->setPaint(p);
    if (!car_->setPart(scene::CarPart::Rims, spec.rims)) car_->setPart(scene::CarPart::Rims, "STOCK_B");
    car_->setShadow(false); // garage apitrace: body + wheels only (no shadow, brake light or flame draws)
    // Menu car look (= scene::SceneView without a level): env map IMAGES\CANDYCOAT_01.TGA, material specular
    // 0.8 / power 500; AMBIENT white with all lights off (render()).
    env_ = {};
    env_.envMap = ctx_->textures.file("images/CANDYCOAT_01.TGA");
    env_.specular = glm::vec3(0.8f);
    env_.specularPower = 500.0f;
    glm::vec3 lo(1e30f), hi(-1e30f);
    car_->body().worldBounds(lo, hi);
    if (lo.x <= hi.x) radius_ = glm::length(hi - lo) * 0.5f;
    return true;
}

void CarStage::clearViewport(const formats::menumap::Rect& r) const
{
    if (!car_) return;
    menu_.painter().fill(static_cast<float>(r.x0), static_cast<float>(r.y0), static_cast<float>(r.x1 - r.x0),
                         static_cast<float>(r.y1 - r.y0), {0, 0, 0, 1});
}

void CarStage::render(float x, float y, float w, float h)
{
    auto* r = menu_.painter().renderer();
    if (!car_ || !r || r != renderer_) return;
    const render::Rect fit = render::fitCanvas({ui::kCanvasW, ui::kCanvasH}, menu_.windowWidth(), menu_.windowHeight());
    const float sx = static_cast<float>(fit.w) / ui::kCanvasW, sy = static_cast<float>(fit.h) / ui::kCanvasH;
    const render::Rect vp{fit.x + static_cast<int>(x * sx), fit.y + static_cast<int>(y * sy), static_cast<int>(w * sx),
                          static_cast<int>(h * sy)};
    if (vp.w <= 0 || vp.h <= 0) return;
    car_->setTransform(rotation);
    scene::Camera cam = scene::Camera::lookAt({0.0f, eyeY, dist}, {0.0f, lookY, 0.0f});
    cam.fovY = glm::radians(fovDeg);
    cam.nearZ = 0.05f;
    cam.farZ = 200.0f;
    render::SceneParams sp;
    sp.view = cam.view();
    sp.projection = cam.projection(static_cast<float>(vp.w) / static_cast<float>(vp.h));
    sp.cameraPosition = cam.position();
    sp.ambient = glm::vec3(1.0f); // AMBIENT 0xFFFFFFFF, lights off
    sp.sun.color = glm::vec3(0.0f);
    sp.shadows = false;
    r->setViewport(vp);
    r->setScene(sp);
    scene::DrawContext dc;
    dc.renderer = r;
    dc.view = sp.view;
    dc.eye = sp.cameraPosition;
    dc.env = &env_;
    dc.maxMipLevel = menu_.options().get(ui::opt::TextureDetail) == 0 ? 1.0f : 0.0f; // Display > Texture Detail Low
    car_->draw(dc);
}

} // namespace hr::career_ui
