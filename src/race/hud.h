// In-race HUD (docs/re/screens/hud.md): the HUD_*.CMX models drawn with their own camera (location (0,0,-0.7),
// vertical FOV 60, aspect 4/3) in three scene passes, plus the cpFont3D letter pool (LETTER.CMX quads with font /
// digit / LED textures) for the car labels, elapsed times, speedometer, gear and boost LEDs.
#pragma once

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
    // Draws the HUD into `rect` (the 4:3 area of the window) after the world.
    void draw(render::IRenderer& r, const render::Rect& rect, const RaceSession& s);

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
    double fade_ = 0, bannerT_ = 0;
    bool bannerLatched_ = false;
    int lightsLatched_ = 0;
};

} // namespace hr::race
