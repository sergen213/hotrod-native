// Paint shop 0x10 (docs/re/screens/paintshop.md): HSV paint sliders, gloss, decals (original paintshop/<CAR>/ jobs
// and user-made ones with a _GUI.jpg icon), live preview on the 3D car, purchase.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include <glm/gtc/matrix_transform.hpp>

#include "career_ui/garage_internal.h"
#include "core/vfs.h"

namespace hr::career_ui {

namespace {

namespace sid = ui::screen_id;

constexpr std::array<int, 8> kTileRid = {1, 2, 7, 8, 12, 13, 15, 16};
constexpr std::array<std::uint8_t, 8> kTileKey = {0xe8, 0xe4, 0xe0, 0xdc, 0xd8, 0xd4, 0xd0, 0xcc};
constexpr std::array<int, 3> kSliderRid = {22, 23, 24};          // tint, intensity, brightness
constexpr std::array<std::uint8_t, 3> kSliderKey = {0xb4, 0xb0, 0xac};
constexpr float kRotSpeed = 1.1775f; // k_PaintShopRotSpeed 0x479c80 rad/s
constexpr float kResetYaw = -1.57f;

glm::mat4 rotY(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)); }

class PaintShopScreen final : public ui::Screen {
public:
    explicit PaintShopScreen(ui::MenuSystem& m)
        : Screen(m, sid::PaintShop, "menu\\paintshop\\paint_background.jpg", "menu\\paintshop\\paint_hit.tga",
                 "menu\\paintshop\\paint_ref.tga"),
          stage_(m)
    {
    }

    void enter() override // 00447bf0
    {
        load();
        noMoney_ = sure_ = false;
        slider_ = -1;
        addStatic("menu\\generic\\voicetip.jpg", 3);
        addPopup("menu\\paintshop\\paint_nomoney_popup.JPG", &noMoney_, 0, 212, 310);
        addPopup("menu\\paintshop\\paint_areyousure_popup.JPG", &sure_, 1, 212, 310);
        addRollover("menu\\generic\\voicetip_roll.jpg", 3, 0x94000000);
        addRollover("menu\\paintshop\\paint_zoomin_roll.jpg", 4, 0xff000000);
        addRollover("menu\\paintshop\\paint_decalarrow_up.jpg", 5, 0xc8000000);
        addRollover("menu\\paintshop\\paint_zoomout_roll.jpg", 6, 0xfc000000);
        addRollover("menu\\paintshop\\paint_rotateup_roll.jpg", 9, 0xf8000000);
        addRollover("menu\\paintshop\\paint_decalarrow_down.jpg", 10, 0xc4000000);
        addRollover("menu\\paintshop\\paint_rotatedown_roll.jpg", 11, 0xf4000000);
        addRollover("menu\\paintshop\\paint_rotateleft_roll.jpg", 14, 0xf0000000);
        addRollover("menu\\paintshop\\paint_rotateright_roll.jpg", 17, 0xec000000);
        addRollover("menu\\paintshop\\paint_nodecal_roll.jpg", 18, 0xc0000000);
        addRollover("menu\\paintshop\\paint_autorotate_roll.jpg", 19, 0xbc000000);
        addRollover("menu\\paintshop\\paint_resetdefault_roll.jpg", 20, 0xb8000000);
        glossEl_[0] = addRollover("menu\\paintshop\\paint_gloss_rattlecan_select.JPG", 28, 0xa4000000);
        glossEl_[1] = addRollover("menu\\paintshop\\paint_gloss_standard_select.jpg", 29, 0xa0000000);
        glossEl_[2] = addRollover("menu\\paintshop\\paint_gloss_custom_select.jpg", 30, 0x9e000000);
        addRollover("menu\\paintshop\\paint_buyit_roll.jpg", 26, 0x98000000);
        addRollover("menu\\paintshop\\paint_back_roll.jpg", 27, 0xa8000000);
        if (menu_.initialising()) return;
        if (menu_.claimVoiceTip(16)) { // g_VoiceTipPlayed_PaintShop (0x4a0dcc)
            menu_.playSound(gsnd::PaintTip);
        }
        stage_.unload();
        decals_.clear();
        auto* c = career();
        const auto* car = c ? c->profile().currentCar() : nullptr;
        if (!car || !stage_.load(*c, *car)) return;
        stage_.rotation = rotY(kResetYaw);
        stage_.fovDeg = zoom_;
        stage_.eyeY = 0.4f;
        stage_.lookY = 0.3f;
        // shortcut: paint shop camera distance = car bounding radius, tuned on paintshop_decal.png (not traced).
        stage_.dist = stage_.radius();
        if (const auto* vfs = menu_.services().vfs) decals_ = paintShopDecals(*vfs, stage_.car()->decals());
        const glm::vec3 hsv = rgbToHsv({car->rgb[0], car->rgb[1], car->rgb[2]}); // Paint_RgbToHsv (0x4486e0)
        tint_ = 1.0f - hsv.x * (1.0f / 360.0f);
        intensity_ = hsv.y;
        brightness_ = hsv.z;
        gloss_ = car->gloss == 0 || car->gloss > 3 ? 1 : car->gloss;
        decalOn_ = car->decal != 0;
        decal_ = -1;
        if (decalOn_) {
            const std::string want = decalFile(game::getStr(car->decalName));
            for (std::size_t i = 0; i < decals_.size(); ++i)
                if (game::equalsNoCase(decalFile(decals_[i].name), want)) decal_ = static_cast<int>(i);
            if (decal_ < 0) decalOn_ = false; // decal file gone (custom decal deleted): shown without one
        }
        const auto& d = c->data();
        auto price = [&](const char* id, int& cost, int& hours) {
            if (const int k = d.findPart(id); k >= 0) {
                cost = d.parts[static_cast<std::size_t>(k)].cost;
                hours = static_cast<int>(d.parts[static_cast<std::size_t>(k)].install);
            }
        };
        price("B_Paint_00", cost_[0], hours_[0]);
        price("B_Paint_01", cost_[1], hours_[1]);
        price("B_Paint_02", cost_[2], hours_[2]);
        price("B_Decal_00", decalCost_, decalHours_);
    }

    void leave() override { stage_.unload(); }

    void drawStatics() override // 00446610
    {
        drawAt(0, 3);
        Screen::drawStatics();
        for (std::size_t t = 0; t < kTileRid.size(); ++t) {
            const std::size_t d = t + static_cast<std::size_t>(row_) * 2;
            if (d >= decals_.size()) break;
            drawImage(decals_[d].thumb, rx(kTileRid[t]), ry(kTileRid[t]), false);
        }
        for (int i = 0; i < 3; ++i)
            drawImage(slider_ == i ? "menu\\paintshop\\paint_greenslider.jpg" : "menu\\paintshop\\paint_redslider.jpg",
                      knobX(i), ry(kSliderRid[static_cast<std::size_t>(i)]), false);
        if (gloss_ >= 1 && gloss_ <= 3) {
            const int el = glossEl_[static_cast<std::size_t>(gloss_ - 1)];
            drawAt(el, elements()[static_cast<std::size_t>(el)].rid);
        }
        drawPopup();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 0044eab0
    {
        if (popupBlocking()) return;
        Screen::hover(key, dx, dy);
    }

    void frame(std::uint32_t key) override // 00446ad0
    {
        if (noMoney_ || sure_) key = 0;
        const double dt = menu_.frameDt();
        if (slider_ < 0 && menu_.leftHeld())
            for (int i = 0; i < 3; ++i)
                if (key >> 24 == kSliderKey[static_cast<std::size_t>(i)]) {
                    const auto& r = ref(kSliderRid[static_cast<std::size_t>(i)]);
                    slider_ = i;
                    value(i) = static_cast<float>(menu_.mouseX() - static_cast<int>(r.x0)) / static_cast<float>(r.x1 - r.x0);
                    menu_.setCursorHidden(true);
                    menu_.setCursorFrozen(true);
                }
        if (slider_ >= 0) {
            value(slider_) = std::clamp(value(slider_) + static_cast<float>(menu_.mouseDX()) * 0.005f, 0.0f, 1.0f);
            menu_.moveCursor(knobX(slider_), ry(kSliderRid[static_cast<std::size_t>(slider_)]));
        }
        if (menu_.leftHeld() && stage_.loaded()) {
            // shortcut: rotations are about the fixed screen axes; the original derives them from the car heading
            // with two atan2 terms (UNKNOWN multiplication order, paintshop.md §10).
            const float a = static_cast<float>(dt) * kRotSpeed;
            glm::mat4 r(1.0f);
            switch (key >> 24) {
            case 0xf8: r = glm::rotate(r, a, glm::vec3(1, 0, 0)); break;
            case 0xf4: r = glm::rotate(r, -a, glm::vec3(1, 0, 0)); break;
            case 0xf0: r = glm::rotate(r, -a, glm::vec3(0, 1, 0)); break;
            case 0xec: r = glm::rotate(r, a, glm::vec3(0, 1, 0)); break;
            case 0xff: zoom_ = std::max(15.0f, zoom_ - 5.0f); break;
            case 0xfc: zoom_ = std::min(90.0f, zoom_ + 5.0f); break;
            default: break;
            }
            stage_.rotation = r * stage_.rotation;
            stage_.fovDeg = zoom_;
            if ((key >> 24) >= 0xec && (key >> 24) <= 0xf8) menu_.setCursorFrozen(true);
        }
        if (!menu_.leftHeld()) {
            slider_ = -1;
            menu_.setCursorFrozen(false);
            menu_.setCursorHidden(false);
        }
        auto* c = career();
        print(0, rx(21) + 4, ry(21) + 4, std::format("${}", c ? c->profile().money : 0));
        print(0, rx(25) + 4, ry(25) + 4, std::format("${}  {} hours", totalCost(), totalHours()));
        stage_.clearViewport(ref(0));
    }

    void click(std::uint32_t key) override // 004475c0
    {
        if (noMoney_ || sure_) return;
        for (std::size_t t = 0; t < kTileKey.size(); ++t)
            if (key >> 24 == kTileKey[t] && (key & 0xffffff) == 0) {
                const int d = static_cast<int>(t) + row_ * 2;
                if (d < static_cast<int>(decals_.size())) {
                    decal_ = d;
                    decalOn_ = true;
                }
                return;
            }
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        auto* c = career();
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 3: menu_.playSound(gsnd::PaintTip); break;
        case 5:
            if (row_ > 0) --row_;
            break;
        case 10:
            if (row_ + 4 < (static_cast<int>(decals_.size()) + 1) / 2) ++row_;
            break;
        case 18: decalOn_ = false; break;
        case 19: autoRotate_ = !autoRotate_; break;
        case 20:
            stage_.rotation = rotY(kResetYaw);
            zoom_ = 65.0f;
            stage_.fovDeg = zoom_;
            autoRotate_ = true;
            break;
        case 26:
            if (c && totalCost() > c->profile().money) noMoney_ = true;
            else sure_ = true;
            break;
        case 27: // Back (0x18 not stopped here)
            stage_.unload();
            menu_.switchTo(sid::Garage);
            break;
        case 28: gloss_ = 1; break;
        case 29: gloss_ = 2; break;
        case 30: gloss_ = 3; break;
        default: break;
        }
    }

    void update() override // 00448430
    {
        const auto pr = popupInput();
        if (pr.answered) {
            if (pr.index == 2 && pr.yes && buy()) menu_.switchTo(sid::Garage);
            return;
        }
        if (pr.index == 0 && menu_.keyboard().consume(ui::dik::Escape)) {
            stage_.unload();
            menu_.stopSound(gsnd::PaintTip); // PaintShop_OnBack (0x4484a0)
            menu_.switchTo(sid::Garage);
        }
    }

    void render3D() override // 00446350
    {
        auto* car = stage_.car();
        if (!car) return;
        if (autoRotate_) stage_.rotation = rotY(static_cast<float>(menu_.frameDt())) * stage_.rotation;
        scene::CarPaint p;
        p.color = glm::clamp(previewRgb(), glm::vec3(0.0f), glm::vec3(1.0f));
        p.gloss = gloss_;
        p.decal = decalOn_ && decal_ >= 0 ? decals_[static_cast<std::size_t>(decal_)].visual : -1;
        const auto& cur = car->paint();
        if (cur.color != p.color || cur.gloss != p.gloss || cur.decal != p.decal) car->setPaint(p);
        stage_.render(ref(0));
    }

private:
    game::Career* career() { return menu_.services().career; }
    int rx(int rid) const { return static_cast<int>(ref(rid).x0); }
    int ry(int rid) const { return static_cast<int>(ref(rid).y0); }
    void drawAt(int element, int rid) { drawElementAt(element, rx(rid), ry(rid)); }
    float& value(int i) { return i == 0 ? tint_ : i == 1 ? intensity_ : brightness_; }
    int knobX(int i)
    {
        const auto& r = ref(kSliderRid[static_cast<std::size_t>(i)]);
        return static_cast<int>(r.x0) + static_cast<int>(static_cast<float>(r.x1 - r.x0) * value(i));
    }
    glm::vec3 previewRgb() const { return hsvToRgb(360.0f - tint_ * 360.0f, intensity_, brightness_); }
    int totalCost() const { return cost_[static_cast<std::size_t>(std::clamp(gloss_, 1, 3) - 1)] + (decalOn_ ? decalCost_ : 0); } // PaintShop_GetTotalCost (0x448830)
    int totalHours() const { return hours_[static_cast<std::size_t>(std::clamp(gloss_, 1, 3) - 1)] + (decalOn_ ? decalHours_ : 0); } // PaintShop_GetTotalHours (0x448850)

    bool buy() // PaintShop_Buy (0x448870)
    {
        auto* c = career();
        if (!c) return false;
        const glm::vec3 rgb = previewRgb();
        const bool decal = decalOn_ && decal_ >= 0;
        const std::string name = decal ? decals_[static_cast<std::size_t>(decal_)].name : std::string();
        return c->paintCar(gloss_, decal, name, {rgb.r, rgb.g, rgb.b}) == game::Status::Ok;
    }

    CarStage stage_;
    std::vector<DecalEntry> decals_;      // +0x39c textures / +0x3ac thumbnails
    std::array<int, 3> glossEl_{};
    float tint_ = 0.5f, intensity_ = 0.9f, brightness_ = 0.9f; // +0x3f4 / +0x3f8 / +0x3fc
    int slider_ = -1;
    int gloss_ = 1;                        // +0x40c
    bool decalOn_ = false;                 // +0x3d8
    int decal_ = -1;                       // +0x3e0
    int row_ = 0;                          // +0x3dc (kept across visits)
    bool autoRotate_ = true;               // +0x3e4
    float zoom_ = 65.0f;                   // +0x400 (FOV degrees, kept across visits)
    std::array<int, 3> cost_{}, hours_{};  // +0x420.. / +0x410..
    int decalCost_ = 0, decalHours_ = 0;   // +0x42c / +0x41c
    bool noMoney_ = false, sure_ = false;  // +0x430 / +0x434
};

} // namespace

std::unique_ptr<ui::Screen> makePaintShop(ui::MenuSystem& m) { return std::make_unique<PaintShopScreen>(m); }

} // namespace hr::career_ui
