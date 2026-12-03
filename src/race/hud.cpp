#include "race/hud.h"

#include <cmath>
#include <format>

#include <glm/gtc/matrix_transform.hpp>

#include "scene/camera.h"

namespace hr::race {

namespace {

constexpr const char* kModels[] = {
    "HUD_Cluster.cmx", "HUD_Tach_Needle.CMX", "HUD_player.cmx", "HUD_opponent.cmx", "HUD_Countdown.cmx",
    "HUD_Lights_01.cmx", "HUD_Lights_02.cmx", "HUD_Lights_03.cmx", "HUD_Lights_04.cmx", "HUD_Lights_05.cmx",
    "HUD_Countdown_R.cmx", "HUD_Lights_01_R.cmx", "HUD_Lights_02_R.cmx", "HUD_Lights_03_R.cmx",
    "HUD_Lights_04_R.cmx", "HUD_Lights_05_R.cmx", "HUD_WIN.CMX", "HUD_You_Qualified.CMX", "HUD_LOSE.CMX",
    "HUD_Disqualified.CMX", "HUD_ESCAPE.CMX", "HUD_BlackFade_01.cmx", "HUD_Replay_01.CMX"};
constexpr float kLetterHalf = 0.197f; // LETTER.CMX quad
constexpr float kModelZ = 7.6f;       // every HUD model is loaded at (0, 0, 7.6) (Hud_LoadCmxModels+0x22 0x413612)
constexpr float kCameraZ = -0.7f;

} // namespace

Hud::~Hud()
{
    for (auto& m : m_) m.reset();
    if (quad_ && ctx_) ctx_->renderer().destroyMesh(quad_);
}

std::unique_ptr<Hud> Hud::create(scene::SceneContext& ctx, std::string& error)
{
    std::unique_ptr<Hud> h(new Hud);
    h->ctx_ = &ctx;
    for (int i = 0; i < Count; ++i) { // 004135f0
        auto model = ctx.model(kModels[i], &error);
        if (!model) return nullptr;
        h->m_[static_cast<std::size_t>(i)] = std::make_unique<scene::ModelInstance>(model);
        h->m_[static_cast<std::size_t>(i)]->setTransform(
            glm::translate(glm::mat4(1), glm::vec3(0, 0, -kModelZ))); // render space = Cine mirrored on Z
    }
    const render::Vertex v[4] = {
        {{-kLetterHalf, kLetterHalf, 0}, {0, 0, 1}, {0, 0}, {0, 0}, 0xFFFFFFFFu},
        {{kLetterHalf, kLetterHalf, 0}, {0, 0, 1}, {1, 0}, {1, 0}, 0xFFFFFFFFu},
        {{kLetterHalf, -kLetterHalf, 0}, {0, 0, 1}, {1, 1}, {1, 1}, 0xFFFFFFFFu},
        {{-kLetterHalf, -kLetterHalf, 0}, {0, 0, 1}, {0, 1}, {0, 1}, 0xFFFFFFFFu}};
    const std::uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
    render::MeshDesc md;
    md.vertices = v;
    md.indices = idx;
    md.debugName = "LETTER";
    h->quad_ = ctx.renderer().createMesh(md);
    auto& tc = ctx.textures;
    for (unsigned c = 44; c <= 90; ++c) // 00414650: menu\Font\HotRod01\0%u.tga for ','..';' and '?'..'Z'
        if (c <= 59 || c >= 63) h->font_[c] = tc.file(std::format("menu/Font/HotRod01/0{}.tga", c));
    for (int d = 0; d < 10; ++d) h->digit_[static_cast<std::size_t>(d)] = tc.file(std::format("images/{}.tga", d));
    h->period_ = tc.file("images/Period.tga");
    h->ledOn_ = tc.file("images/HUD_Boost_LED_ON.tga");
    h->ledOff_ = tc.file("images/HUD_Boost_LED_OFF.tga");
    h->restart(false);
    error.clear();
    return h;
}

void Hud::restart(bool replay)
{
    replay_ = replay;
    for (auto& m : m_) m->setHidden(true);
    if (!replay) { // 00427f10
        for (int i : {Needle, Fade, PlayerBox, OppBox, Cluster, Countdown}) m_[static_cast<std::size_t>(i)]->setHidden(false);
    } else { // 00428030
        m_[Replay]->setHidden(false);
        m_[CountdownR]->setHidden(false);
    }
    for (auto& m : m_) m->setTime(0);
    fade_ = fadePrev_ = 0;
    needlePrev_ = needleCur_ = treePrev_ = treeCur_ = 0;
    bannerT_ = 0;
    bannerLatched_ = false;
    lightsLatched_ = 0;
}

void Hud::setEscape(bool shown) { m_[Escape]->setHidden(!shown); }

bool Hud::bannerVisible(int which) const
{
    static constexpr int k[4] = {Win, Lose, Qualified, Disqualified};
    return !m_[static_cast<std::size_t>(k[which & 3])]->hidden();
}

void Hud::update(const RaceSession& s, double dt)
{
    // Countdown tree 00427820 with e = 180 - 30 * countdown.
    const double e = 180.0 - 30.0 * s.clock().countdown();
    const int tree = replay_ ? CountdownR : Countdown, l1 = replay_ ? L1R : L1;
    auto& t = *m_[static_cast<std::size_t>(tree)];
    treePrev_ = treeCur_;
    if (e < 0) treeCur_ = 0;
    else if (e < 27) treeCur_ = e * 0.5556;
    else if (e < 151) treeCur_ = 15;
    else if (e < 180) treeCur_ = (e - 151) * 0.5556 + 30;
    t.setTime(treeCur_);
    t.setHidden(e >= 180);
    static constexpr double kLight[4] = {27, 58, 89, 120};
    for (; lightsLatched_ < 4 && e >= kLight[lightsLatched_]; ++lightsLatched_)
        m_[static_cast<std::size_t>(l1 + lightsLatched_)]->setHidden(false);
    const bool red = s.state() == 4 && e >= 27;
    m_[static_cast<std::size_t>(l1 + 4)]->setHidden(!red);
    if (e >= 151)
        for (int i = 0; i < 5; ++i) m_[static_cast<std::size_t>(l1 + i)]->setHidden(true);

    needlePrev_ = needleCur_;
    needleCur_ = s.needle();
    m_[Needle]->setTime(needleCur_);

    // Loading fade 00427e50: +dt*30 per frame, hidden at the animation end (60).
    if (!m_[Fade]->hidden()) {
        fadePrev_ = fade_;
        fade_ += dt * 30.0;
        m_[Fade]->setTime(fade_);
        if (fade_ >= 60.0) m_[Fade]->setHidden(true);
    }

    if (replay_) return;
    // Jump start / lane DQ shows HUD_Disqualified at once (race.md §5, §7).
    if ((s.state() == 4 || s.state() == 3) && !bannerLatched_) m_[Disqualified]->setHidden(s.state() != 4);
    // Results banners 00427c00 (race over, not test track / multiplayer).
    const RaceType type = s.setup().type;
    if (s.over() && type != RaceType::TestTrack && type != RaceType::Multiplayer && !bannerLatched_) {
        int show = -1;
        if (s.state() == 1) show = type == RaceType::DragQualify ? Qualified : Win;
        else if (s.postTimer() <= 2.0 && s.state() == 2) show = Lose;
        else if (s.postTimer() <= 2.0 && (s.state() == 3 || s.state() == 4)) show = Disqualified;
        if (show >= 0) {
            if (show == Lose) {
                m_[Win]->setHidden(true);
                m_[Qualified]->setHidden(true);
            }
            if (show == Win || show == Qualified) m_[Lose]->setHidden(true);
            m_[static_cast<std::size_t>(show)]->setHidden(false);
            bannerLatched_ = true;
            bannerT_ = 1.5;
        }
    } else if (bannerT_ > 0.0) {
        bannerT_ -= dt;
        if (bannerT_ <= 0.0)
            for (int i : {Win, Qualified, Lose, Disqualified}) m_[static_cast<std::size_t>(i)]->setHidden(true);
    }
}

void Hud::glyph(render::TextureHandle t, float x, float y, float z) { letters_.push_back({t, {x, y, z}}); }

void Hud::print(float col, float row, std::string_view text) // 00413da0
{
    for (char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (c == ' ') {
            col += 1.0f;
            continue;
        }
        if (c == '\r' || c == '\n' || c >= font_.size() || !font_[c]) continue;
        glyph(font_[c], (col - 20.0f) * 0.31f, (row - 10.0f) * -0.43f, 13.5f);
        col += 1.0f;
    }
}

void Hud::digits(float col, float row, std::string_view text) // 00414010
{
    for (char ch : text) {
        const int d = ch - '0';
        const render::TextureHandle t = ch == '.' ? period_ : (d >= 0 && d < 10 ? digit_[static_cast<std::size_t>(d)] : 0);
        if (t) glyph(t, (col - 20.0f) * 0.31f + 4.0f, (row - 10.0f) * -0.43f - 4.25f, 9.0f);
        col += 1.0f;
    }
}

void Hud::draw(render::IRenderer& r, const render::Rect& rect, const RaceSession& s, double alpha, int wideWidth)
{
    // Frames between sim ticks: the tick values interpolated (the tree jumps from its hold frame 15 to 30 at e = 151;
    // such jumps are not blended).
    const auto mix = [alpha](double p, double q) { return p + (q - p) * alpha; };
    needleDrawn_ = mix(needlePrev_, needleCur_);
    m_[Needle]->setTime(needleDrawn_);
    if (std::abs(treeCur_ - treePrev_) < 1.0) m_[replay_ ? CountdownR : Countdown]->setTime(mix(treePrev_, treeCur_));
    fadeDrawn_ = m_[Fade]->hidden() ? -1.0 : mix(fadePrev_, fade_);
    if (fadeDrawn_ >= 0) m_[Fade]->setTime(fadeDrawn_);
    letters_.clear();
    if (!replay_) { // Hud_Update (0x426dc0) text
        const bool opp = s.hasOpponent();
        print(44.05f, -7.45f, "YOUR CAR");
        if (opp) print(-11.15f, -7.45f, "OPPONENT");
        const bool live = s.started() && !s.over();
        const double et = s.clock().et();
        auto timeText = [&](float stored, bool running) {
            if (stored > 0.0f) return std::format("{:4.2f}", stored);
            if (running) return std::format("{:4.2f}", et);
            return std::string("0.00");
        };
        digits(24.0f, -10.5f, timeText(s.playerET(), live && !s.player().finished()));
        if (opp) digits(-13.8f, -10.5f, timeText(s.oppET(), live && !s.oppFinished()));
        digits(16.4f, 12.0f, std::format("{:05.1f}", s.speedo()));
        const int g = s.player().gear() + 1; // 00414470: images\N.tga, N > 5 -> 0
        const std::string gs(1, static_cast<char>('0' + (g >= 0 && g <= 5 ? g : 0)));
        digits(29.45f, 5.2f, gs);
        if (s.player().setup().hasNitro) { // 00427b60 boost LEDs
            const int lit = static_cast<int>((std::max((2.0 - s.nitroBurn()) * 49.95, 0.01) + 4.0) * 0.1);
            for (int i = 0; i < 10; ++i)
                glyph(i < lit ? ledOn_ : ledOff_, (6.15f + static_cast<float>(i) - 20.0f) * 0.31f + 4.0f,
                      (15.5f - 10.0f) * -0.43f - 4.25f, 11.5f);
        }
    }

    scene::Camera cam;
    cam.world = glm::translate(glm::mat4(1), glm::vec3(0, 0, -kCameraZ));
    cam.fovY = glm::radians(60.0f);
    cam.nearZ = 0.1f;
    cam.farZ = 1000.0f;
    render::SceneParams sp;
    sp.view = cam.view();
    // display.hudLayout "wide": the viewport spans the window width at the 4:3 rect's height (same pixel size), and the
    // left group (opponent box) and the right group (your-car box, cluster, speed/gear/boost) are shifted in clip
    // space by the extra width to the window edges; the centre group (tree, banners, dialogs) stays.
    const bool wide = wideWidth > rect.w;
    const render::Rect vp = wide ? render::Rect{0, rect.y, wideWidth, rect.h} : rect;
    const glm::mat4 proj = cam.projection(wide ? static_cast<float>(vp.w) / static_cast<float>(vp.h) : 4.0f / 3.0f);
    const float shift = wide ? static_cast<float>(wideWidth - rect.w) / static_cast<float>(wideWidth) : 0.0f;
    auto side = [](int model) { return model == OppBox ? -1 : model == Cluster || model == Needle || model == PlayerBox ? 1 : 0; };
    sp.cameraPosition = cam.position();
    sp.ambient = glm::vec3(1);
    sp.sun.color = glm::vec3(0);
    sp.shadows = false;
    scene::DrawContext dc;
    dc.renderer = &r;
    dc.view = sp.view;
    dc.eye = sp.cameraPosition;
    dc.anisotropic = false; // overlay: never anisotropic (renderer.anisotropy is a 3D-world enhancement)
    auto pass = [&](std::initializer_list<int> models, bool letters) {
        r.setViewport(vp); // clears depth: every HUD node draws without the z-buffer of the world
        for (int g = wide ? -1 : 0; g <= (wide ? 1 : 0); ++g) {
            sp.projection = glm::translate(glm::mat4(1), glm::vec3(static_cast<float>(g) * shift, 0, 0)) * proj;
            r.setScene(sp);
            for (int i : models)
                if (!wide || side(i) == g) m_[static_cast<std::size_t>(i)]->draw(dc);
            if (!letters) continue;
            for (const Letter& l : letters_) {
                if (wide && (l.pos.x < -2.0f ? -1 : 1) != g) continue; // OPPONENT + its time left, the rest right
                render::DrawItem it;
                it.mesh = quad_;
                it.model = glm::translate(glm::mat4(1), glm::vec3(l.pos.x, l.pos.y, -l.pos.z));
                it.sortDepth = l.pos.z - kCameraZ;
                auto& m = it.material;
                m.baseTexture = l.tex;
                m.blend = render::BlendMode::AlphaBlend;
                m.cull = render::CullMode::None;
                m.depthTest = m.depthWrite = false;
                m.lit = m.fog = false;
                m.anisotropic = false;
                r.draw(it);
            }
        }
    };
    // The cluster first: the reference frames show the tach needle over it (sorting the blended quads by depth
    // put the cluster on top and hid the needle).
    pass({Cluster}, false);
    pass({Needle, PlayerBox, OppBox, Countdown, L1, L2, L3, L4, L5, CountdownR, L1R, L2R, L3R, L4R, L5R, Win,
          Qualified, Lose, Replay},
         false);
    pass({Disqualified}, true);
    pass({Escape, Fade}, false);
}

} // namespace hr::race
