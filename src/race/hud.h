// In-race HUD (docs/re/screens/hud.md): the HUD_*.CMX models drawn with their own camera (location (0,0,-0.7),
// vertical FOV 60, aspect 4/3) in three scene passes, plus the cpFont3D letter pool (LETTER.CMX quads with font /
// digit / LED textures) for the car labels, elapsed times, speedometer, gear and boost LEDs.
#pragma once

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "render/renderer.h"
#include "race/session.h"
#include "scene/model.h"

namespace hr::race {

class Hud {
public:
    static std::unique_ptr<Hud> create(scene::SceneContext& ctx, std::string& error);
    ~Hud();

    void restart(bool replay);       // Hud_RestartRace (0x427f10) race start / Hud_RestartReplay (0x428030) replay start
    void update(const RaceSession& s, double dt); // per sim tick: tree, banners, fade (Hud_Update (0x426dc0) logic part)
    void setEscape(bool shown);       // exit dialog (Hud_ShowEscapeDialog (0x4277e0) / Hud_HideEscapeDialog (0x427800))
    // Draws the HUD into `rect` (the 4:3 area of the window) after the world; alpha in [0,1] interpolates the needle,
    // the Christmas-tree slide and the loading fade between the last two sim ticks. wideWidth > rect.w: the
    // display.hudLayout "wide" layout over that window width (side boxes and cluster at the window edges).
    void draw(render::IRenderer& r, const render::Rect& rect, const RaceSession& s, double alpha = 1.0, int wideWidth = 0);
    double needleTime() const { return needleDrawn_; } // key time of the needle in the last draw
    // Opacity of the loading picture (HUD_BlackFade_01) in the last draw, 0 when hidden (hud.md §7 opacity keys).
    double fadeOpacity() const
    {
        const double t = fadeDrawn_;
        return t < 0 ? 0.0 : t <= 20 ? 1.0 : t <= 40 ? 1.0 - (t - 20) / 60.0 : std::max(0.0, (60 - t) / 30.0);
    }
    bool needleMoving() const { return needleCur_ != needlePrev_; } // the needle changed in the last tick

    bool bannerVisible(int which) const; // 0 WIN, 1 LOSE, 2 QUALIFIED, 3 DISQUALIFIED (tests)

private:
    Hud() = default;
    struct Letter {
        render::TextureHandle tex;
        glm::vec3 pos; // Cine world (camera at z -0.7)
    };
    void print(float col, float row, std::string_view text);  // cpFont3D::print (0x413da0) font, Z 13.5
    void digits(float col, float row, std::string_view text); // cpFont3D::printDigits (0x414010) digits, Z 9.0
    void glyph(render::TextureHandle t, float x, float y, float z);

    scene::SceneContext* ctx_ = nullptr;
    enum M {
        Cluster, Needle, PlayerBox, OppBox, Countdown, L1, L2, L3, L4, L5, CountdownR, L1R, L2R, L3R, L4R, L5R,
        Win, Qualified, Lose, Disqualified, Escape, Fade, Replay, Count
    };
    std::array<std::unique_ptr<scene::ModelInstance>, Count> m_;
    render::MeshHandle quad_ = 0;
    std::array<render::TextureHandle, 128> font_{};
    std::array<render::TextureHandle, 10> digit_{};
    render::TextureHandle period_ = 0, ledOn_ = 0, ledOff_ = 0;
    std::vector<Letter> letters_; // pool for this frame (hudR+0x14, 256 nodes)
    bool replay_ = false;
    double fade_ = 0, fadePrev_ = 0, bannerT_ = 0;
    double needlePrev_ = 0, needleCur_ = 0, needleDrawn_ = 0, treePrev_ = 0, treeCur_ = 0, fadeDrawn_ = -1;
    bool bannerLatched_ = false;
    int lightsLatched_ = 0;
};

} // namespace hr::race
