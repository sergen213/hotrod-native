#include "race/race_mode.h"

#include <algorithm>
#include <format>
#include <utility>

#include <SDL3/SDL_events.h>

#include "audio/engine_sound.h"
#include "audio/game_sounds.h"
#include "audio/sound_system.h"
#include "core/image.h"
#include "core/log.h"
#include "game/data.h"
#include "input/classic.h"
#include "input/input_system.h"
#include "net/race_link.h"
#include "race/hud.h"
#include "race/view.h"
#include "ui/loading.h"
#include "ui/menu.h"
#include "ui/painter.h"
#include "ui/text.h"

namespace hr::race {

namespace {

std::optional<RaceSetup> gPending;
LastRace gLast;
RaceMode* gActive = nullptr;

render::Rect fit4x3(int w, int h)
{
    if (w * 3 > h * 4) {
        const int cw = h * 4 / 3;
        return {(w - cw) / 2, 0, cw, h};
    }
    const int ch = w * 3 / 4;
    return {0, (h - ch) / 2, w, ch};
}

} // namespace

void setPendingRace(RaceSetup s) { gPending = std::move(s); }
std::optional<RaceSetup> takePendingRace() { return std::exchange(gPending, std::nullopt); }
bool hasPendingRace() { return gPending.has_value(); }
const LastRace& lastRace() { return gLast; }
RaceMode* activeRace() { return gActive; }
void setLastRace(const LastRace& r) { gLast = r; }

struct RaceMode::Steering {
    input::ClassicSteering classic;
};

RaceMode::~RaceMode()
{
    if (gActive == this) gActive = nullptr;
    engine_.reset();
    remoteEngine_.reset();
    hud_.reset();
    view_.reset();
    ctx_.reset();
}

std::unique_ptr<RaceMode> RaceMode::create(const RaceServices& svc, const RaceSetup& setupIn, int winW, int winH,
                                           std::string& error)
{
    if (!svc.vfs || !svc.renderer || !svc.input) {
        error = "race needs game data, a renderer and input";
        return nullptr;
    }
    std::unique_ptr<RaceMode> m(new RaceMode);
    m->svc_ = svc;
    std::optional<ui::Painter> own;
    ui::Painter* painter = svc.painter;
    if (!painter) {
        painter = &own.emplace(*svc.vfs);
        painter->attach(svc.renderer);
    }
    ui::LoadingScreen loading(*painter);
    loading.draw(10, winW, winH); // Race_LoadRace (0x46d380)
    RaceSetup setup = setupIn;
    if (setup.carStats.accel[0][0] == 0.0f) setup.carStats = loadCarStats(*svc.vfs);
    const bool wear = setup.type == RaceType::Street || setup.type == RaceType::DragQualify ||
                      setup.type == RaceType::DragStage;
    if (wear && svc.career && !setup.heartbeat)
        setup.heartbeat = [c = svc.career](double now) {
            game::Car* car = c->profile().currentCar();
            return car && c->heartbeat(*car, now);
        };
    m->ctx_ = std::make_unique<scene::SceneContext>(*svc.renderer, *svc.vfs);
    m->view_ = RaceView::create(*m->ctx_, setup, error);
    if (!m->view_) return nullptr;
    m->view_->setTextureDetailLow(svc.textureDetailLow);
    m->view_->setFogScale(svc.fogScale);
    m->view_->setLighting(svc.sunShadows, svc.timeOfDay);
    loading.draw(75, winW, winH);
    m->hud_ = Hud::create(*m->ctx_, error);
    if (!m->hud_) return nullptr;
    loading.draw(90, winW, winH);
    m->session_ = std::make_unique<RaceSession>(setup, m->view_->trackFacts());
    if (svc.sound) {
        std::string errs;
        m->engine_ = std::make_unique<audio::EngineSound>(*svc.sound, setup.player.mods.hp, setup.burnoutPick, &errs);
        if (setup.net && setup.opponent)
            m->remoteEngine_ = std::make_unique<audio::EngineSound>(*svc.sound, setup.opponent->mods.hp, 0, &errs);
        if (!errs.empty()) core::log::warn("race: engine sounds: {}", errs);
    }
    m->steering_ = std::make_unique<Steering>();
    loading.draw(100, winW, winH);
    if (own) own->detach();
    svc.input->clearInjections();
    gActive = m.get();
    return m;
}

void RaceMode::answerPause(bool exitRace)
{
    paused_ = false;
    hud_->setEscape(false);
    if (exitRace) { // 00427740: leave the race
        quit_ = true;
        leave();
    }
}

void RaceMode::handleEvent(const SDL_Event& e)
{
    if (!paused_ || e.type != SDL_EVENT_KEY_DOWN || e.key.repeat) return;
    if (e.key.scancode == SDL_SCANCODE_Y) answerPause(true);
    else if (e.key.scancode == SDL_SCANCODE_N) answerPause(false);
    else if (e.key.scancode == SDL_SCANCODE_O) optionsRequested_ = true; // Options over the paused race
}

void RaceMode::applySettings(bool textureDetailLow, float fogScale, bool hudWide, bool sunShadows,
                             std::string_view timeOfDay)
{
    svc_.textureDetailLow = textureDetailLow;
    svc_.fogScale = fogScale;
    svc_.hudWide = hudWide; // read by every render()
    svc_.sunShadows = sunShadows;
    svc_.timeOfDay = timeOfDay;
    view_->setTextureDetailLow(textureDetailLow);
    view_->setFogScale(fogScale);
    view_->setLighting(sunShadows, timeOfDay);
}

void RaceMode::simTick()
{
    using input::Action;
    const input::InputState& st = svc_.input->tick();
    ++ticks_;
    if (cover_ > 1) --cover_; // the original counted rendered frames (60 Hz); sim ticks keep that pace at any frame rate
    const double dt = physics::kSimDt;
    const RaceType type = session_->setup().type;
    if (st.pressed(Action::ScreenShot)) shotRequested_ = true; // Race_HandleMiscKeys: cpScreenShot::takeScreenShot (0x467900)
    if (st.pressed(Action::Escape) && type != RaceType::Multiplayer) { // Race_HandleMiscKeys (0x420dc0) (option 0x21)
        paused_ = !paused_;
        hud_->setEscape(paused_);
    } else if (paused_) {
        // A is also throttle and B shifts up: require a fresh press after the dialog opens, and consume that tick.
        if (st.pressed(Action::MenuBack)) answerPause(false);
        else if (st.pressed(Action::MenuAccept) && !svc_.input->keyDown(SDL_SCANCODE_RETURN)) answerPause(true);
        return;
    }
    if (type == RaceType::Showroom) { // Showroom_Update (0x41dce0): no race, only the car on the lot; Esc leaves
        paused_ = false;
        if (st.pressed(Action::Escape)) done_ = true;
        // The turntable spins at 5.5 deg/s (k_TurntableSpinRate 0x478808) in the direction of the last stick deflection; a deflection
        // spins at -clamp(lX, -40, 40) times that (DirectInput lX range +-1000). The port feeds the steer axis.
        spin_ = spin_ > 0 ? 1.0 : spin_ < 0 ? -1.0 : spin_;
        if (const double x = st.steer(); x != 0) spin_ = -std::clamp(x * 1000.0, -40.0, 40.0);
        orbit_ += spin_ * dt * 5.5;
        if (orbit_ >= 360.0) orbit_ -= 360.0;
        else if (orbit_ < 0) orbit_ += 360.0;
        // Stick Y tilts the camera: polar _DAT_004896d8 += 2 * lY * dt, clamped to [40, 80] deg (k_CamPolarMinDeg 0x478818, k_CamPolarMaxDeg 0x4796e8).
        // The port's stick Y is the analog MenuDown - MenuUp pair (lY positive = down), scaled to the lY range.
        polar_ += 2.0 * (st.value(Action::MenuDown) - st.value(Action::MenuUp)) * 1000.0 * dt;
        polar_ = std::clamp(polar_, 40.0, 80.0);
        view_->setOrbit(orbit_, polar_);
        view_->tick(*session_, dt);
        return;
    }
    if (paused_ || done_) return;
    const bool replay = session_->replay();
    if (!replay && st.pressed(Action::SwitchCam)) view_->switchCamera();
    auto* gs = svc_.gameSounds;
    if (replay && st.pressed(Action::SloMotion)) { // Race_ToggleBulletTime (0x424aa0)
        if (bullet_ <= 0.0) {
            bullet_ = 6.0;
            if (gs) gs->play(audio::GameSound::BulletTimeEnter);
        } else if (bullet_ > 1.0) {
            bullet_ = 1.0;
            if (gs) gs->play(audio::GameSound::BulletTimeExit);
        }
    }

    TickInput in;
    auto& k = in.keys;
    k.accel = st.down(Action::Accelerate);
    k.amount = input::classicThrottle(st, svc_.sensitivity);
    if (k.accel && k.amount <= 0.0) k.amount = 1.0;
    k.brake = st.down(Action::Brake);
    k.shiftUp = st.pressed(Action::ShiftUp);
    k.shiftDown = st.pressed(Action::ShiftDown);
    k.nitro = st.pressed(Action::Boost);
    if (const auto steer = steering_->classic.update(st, dt)) {
        k.left = *steer > 0.0;
        k.right = *steer < 0.0;
    }
    in.skip = replay ? st.pressed(Action::Skip) : st.down(Action::Skip);

    session_->tick(in, dt);
    hud_->update(*session_, dt);
    net::RaceLink* link = session_->net();
    const std::uint32_t remoteEv = link ? link->takeRemoteEvents() : 0;
    view_->tick(*session_, dt, remoteEv);
    if (remoteEngine_ && link && link->hasRemote()) { // the remote car's engine (cpJeepNet)
        using C = audio::CarSound;
        const auto& r = link->remote();
        remoteEngine_->update(r.tach >= 0 ? r.tach * 100.0f : r.rpm, r.gear,
                              (r.flags & net::CarState::Throttle) != 0);
        if (remoteEv & (physics::EvShiftUp | physics::EvShiftDown)) remoteEngine_->play(C::GearShift);
        if (remoteEv & physics::EvNitroOn) remoteEngine_->playIfIdle(C::Nitro);
        if (remoteEv & physics::EvLaunch) remoteEngine_->launch();
    }

    const std::uint32_t snd = session_->sounds();
    if (gs) {
        using G = audio::GameSound;
        static constexpr std::pair<std::uint32_t, G> kMap[] = {
            {SndRevs, G::Revs}, {SndStart3, G::Start3}, {SndStart2, G::Start2}, {SndStart1, G::Start1},
            {SndGo, G::StartGo}, {SndWin, G::WinRace}, {SndLose, G::LoseRace}, {SndEngineDamage, G::EngineDamage}};
        for (const auto& [bit, id] : kMap)
            if (snd & bit) gs->playIfIdle(id);
    }
    if (engine_) {
        using C = audio::CarSound;
        const auto& p = session_->player();
        engine_->update(static_cast<float>(p.tachPercent(session_->started())), p.gear(), k.accel && !p.finished());
        if (snd & SndShift) engine_->play(C::GearShift);
        if (snd & SndNitro) engine_->playIfIdle(C::Nitro);
        if (snd & SndLaunch) engine_->launch();
        if (snd & SndCrash) engine_->play(C::Crash);
        if (snd & SndBrakeSoft) engine_->play(C::BrakeSoft);
        if (snd & SndBrakeMedium) engine_->play(C::BrakeMedium);
        if (snd & SndBrakeHard) engine_->play(C::BrakeHard);
    }
    // Race_ResultEvent (0x4229d0) ev 1, type 7: winning the Hot Rod Tour final (curStage 3, qualified, stages 1-2 won, week % 48 == 20)
    // arms the magazine-cover sequence (cover counter cpHarleyGame +0xc = 10). The cheat flag g_CheatFlag (0x4bcf94) has no port counterpart.
    if (!coverChecked_ && session_->setup().type == RaceType::DragStage && session_->state() == 1) {
        coverChecked_ = true;
        const auto* c = svc_.career;
        if (c && c->dragStage() == 3 && c->dragWon()[0] && c->dragWon()[1] && c->dragWon()[2] && c->tourWeek()) cover_ = 10;
    }
    if (session_->leaveRequested()) leave();
}

void RaceMode::leave() // Race_ProcessResults (0x423160)
{
    if (!applied_ && session_->setup().type != RaceType::Showroom) {
        applied_ = true;
        result_ = session_->result();
        gLast = {session_->setup().type, session_->state(), result_, true};
        if (svc_.career) svc_.career->applyRaceResult(result_);
        // Race_ResultEvent (0x4229d0) ev 1 (player crossed the line): every mode but the quick race enters the best times.
        if (svc_.recordHiScore && session_->setup().type != RaceType::QuickRace && session_->player().finished() &&
            result_.playerET > 0.0)
            svc_.recordHiScore(result_.playerET);
    }
    if (!quit_ && session_->replayWanted()) { // cpHarleyCam::toggleReplay (0x41b140) + Race_RestartForReplay (0x4230d0)
        session_->startReplay();
        view_->restart(true);
        hud_->restart(true);
        if (engine_) engine_->stop(audio::CarSound::Burnout);
        return;
    }
    done_ = true;
}

void RaceMode::render(int w, int h, double alpha)
{
    auto& r = *svc_.renderer;
    alpha_ = alpha;
    if (svc_.sound) {
        svc_.sound->setListener(view_->listenerPos(), view_->listenerRight());
        if (engine_) engine_->setPosition(view_->carPosCine(0));
        if (remoteEngine_) remoteEngine_->setPosition(view_->carPosCine(1));
    }
    if (!r.beginFrame(view_->clearColor())) return;
    view_->draw(r, {0, 0, w, h}, *session_, alpha);
    if (session_->setup().type != RaceType::Showroom && cover_ == 0) {
        const render::Rect hr = fit4x3(w, h);
        hud_->draw(r, hr, *session_, alpha, svc_.hudWide ? w : 0);
        // The loading picture fading out at race start is 4:3 like the loading screen before it: outside that rect the
        // world would show through at once on wider/taller windows, so the bars fade with it (black, like the
        // loading screen's own pillarbox).
        if (const double a = hud_->fadeOpacity(); a > 0 && (hr.w < w || hr.h < h)) {
            r.setCanvas(glm::vec2(w, h), {0, 0, w, h});
            render::Sprite bar;
            bar.color = {0, 0, 0, static_cast<float>(a)};
            const auto put = [&](int x, int y, int bw, int bh) {
                bar.pos = glm::vec2(x, y);
                bar.size = glm::vec2(bw, bh);
                if (bw > 0 && bh > 0) r.sprite(bar);
            };
            put(0, 0, hr.x, h);
            put(hr.x + hr.w, 0, w - hr.x - hr.w, h);
            put(0, 0, w, hr.y);
            put(0, hr.y + hr.h, w, h - hr.y - hr.h);
        }
    }
    if (paused_ && session_->setup().type != RaceType::Showroom) drawOptionsHint(w, h);
    r.endFrame();
    if (cover_ == 1) {
        cover_ = 0;
        takeCover();
    }
}

// A strip under HUD_ESCAPE ("EXIT TO MENU? Press Y or N", canvas (320.9,161)-(481.2,241.1)) in its red and lettering.
void RaceMode::drawOptionsHint(int w, int h)
{
    if (!svc_.painter) return;
    if (!hintFont_) {
        hintFont_ = std::make_unique<ui::MenuFont>();
        std::string err;
        if (!hintFont_->load(*svc_.vfs, 0.42, err)) core::log::error("race: hint font: {}", err);
    }
    auto& p = *svc_.painter;
    p.begin(w, h); // the 800x600 canvas fitted like the 4:3 HUD
    constexpr std::string_view kPad = "A: Yes    B: No", kOptions = "Press O for Options";
    p.fill(321, 245, 160, 44, {1.0f, 0.0f, 0.0f, 1.0f});
    hintFont_->draw(p, kPad, 401 - hintFont_->width(kPad) / 2, 249, {1, 1, 1, 1});
    hintFont_->draw(p, kOptions, 401 - hintFont_->width(kOptions) / 2, 269, {1, 1, 1, 1});
}

void RaceMode::takeCover()
{
    auto* c = svc_.career;
    if (!c || c->profile().covers >= 10) return;
    std::vector<std::uint8_t> shot;
    int sw = 0, sh = 0;
    if (!svc_.renderer->readback(shot, sw, sh) || sw <= 0 || sh <= 0) {
        core::log::error("race: cover screenshot failed");
        return;
    }
    auto& p = c->profile();
    // Magazine_ComposeCoverImage (0x467a40): iluScale(800, 600), then ilOverlayImage(template, 0, 0) and ilSaveImage.
    // The original window was always 4:3; wider/taller windows give the centred 4:3 part (never a squashed cover).
    const int cw = std::min(sw, sh * 4 / 3), ch = std::min(sh, sw * 3 / 4), ox = (sw - cw) / 2, oy = (sh - ch) / 2;
    core::Image img{800, 600, std::vector<std::uint8_t>(800u * 600u * 4u)};
    for (std::uint32_t y = 0; y < img.height; ++y)
        for (std::uint32_t x = 0; x < img.width; ++x) {
            const auto sx = static_cast<std::size_t>(ox) + x * static_cast<std::uint32_t>(cw) / img.width;
            const auto sy = static_cast<std::size_t>(oy) + y * static_cast<std::uint32_t>(ch) / img.height;
            std::copy_n(&shot[(sy * static_cast<std::size_t>(sw) + sx) * 4], 4, &img.rgba[(y * img.width + x) * 4]);
        }
    const std::string tpl = std::format("menu\\magazine\\magazine_{:02}.tga", p.covers + 1);
    std::string err;
    const auto bytes = svc_.vfs->read(tpl);
    const auto over = bytes ? core::decodeImage(*bytes, tpl, err) : std::nullopt;
    if (!over) core::log::error("race: cover template {}: {}", tpl, bytes ? err : std::string("missing"));
    else
        for (std::uint32_t y = 0; y < std::min(img.height, over->height); ++y)
            for (std::uint32_t x = 0; x < std::min(img.width, over->width); ++x) {
                const std::uint8_t* s = &over->rgba[(y * over->width + x) * 4];
                std::uint8_t* d = &img.rgba[(y * img.width + x) * 4];
                for (int k = 0; k < 3; ++k) d[k] = static_cast<std::uint8_t>((s[k] * s[3] + d[k] * (255 - s[3])) / 255);
                d[3] = 255;
            }
    std::string dir = game::getStr(p.coversDir);
    std::ranges::replace(dir, '\\', '/');
    const auto path = svc_.saveDir / dir / std::format("COVER{}.JPG", p.covers);
    if (!core::writeJpg(path, img, 90, err)) core::log::error("race: cover: {}", err);
    c->awardCover(); // covers += 1 (the original counts the cover even when the file write fails)
    if (svc_.saveProfile && !svc_.saveProfile()) core::log::error("race: profile save after the cover failed");
    core::log::info("race: magazine cover {} -> {}", p.covers, path.string());
}

bool RaceMode::step(int w, int h)
{
    if (!done_) simTick();
    render(w, h, 1.0);
    return !done_;
}

bool RaceMode::frame(double realDt, int w, int h)
{
    double dt = std::min(realDt, 0.1); // [0x477dc8]
    if (bullet_ > 0.0) { // Race_UpdateBulletTime (0x424b20) (replay bullet time)
        bullet_ -= dt;
        const double div = bullet_ > 5.0 ? std::max((1.0 - (bullet_ - 5.0) * 0.5) * 3.0, 1.0)
                         : bullet_ > 1.0 ? 3.0
                                         : std::max(bullet_ * 1.5, 1.0);
        if (svc_.gameSounds) {
            if (bullet_ > 1.0 && bullet_ <= 5.0) svc_.gameSounds->playIfIdle(audio::GameSound::BulletTimeInside);
            else if (bullet_ <= 1.0 && bullet_ > 0.0) svc_.gameSounds->playIfIdle(audio::GameSound::BulletTimeExit);
        }
        dt /= div;
    }
    acc_ += dt;
    for (int n = 0; acc_ >= physics::kSimDt - 1e-9 && n < 8 && !done_; ++n) {
        acc_ -= physics::kSimDt;
        simTick();
    }
    acc_ = std::clamp(acc_, 0.0, physics::kSimDt);
    if (done_) return false;
    render(w, h, acc_ / physics::kSimDt);
    return true;
}

int RaceMode::nextScreen() const
{
    switch (session_->setup().type) {
    case RaceType::QuickRace: return ui::screen_id::QuickStats;
    case RaceType::Street: return ui::screen_id::Stats;
    case RaceType::Showroom: // garage VIEW CAR uses SHOWROOM.LVL, the shopper lot AUTOSALES.LVL
        return game::equalsNoCase(session_->setup().level, "SHOWROOM.LVL") ? ui::screen_id::Garage
                                                                            : ui::screen_id::ShopperCars;
    case RaceType::Multiplayer: return ui::screen_id::MultiLobby;
    case RaceType::DragQualify: return ui::screen_id::Dragstrip;
    case RaceType::DragStage: { // Race_ProcessResults (0x423160): all four won in the tour week -> magazine cover
        const auto* c = svc_.career;
        if (c && c->dragDone() && std::ranges::all_of(c->dragWon(), [](int w) { return w != 0; }) && c->tourWeek())
            return ui::screen_id::Magazine;
        return ui::screen_id::Dragstrip;
    }
    case RaceType::TestTrack: return ui::screen_id::Garage;
    default: return ui::screen_id::Main;
    }
}

} // namespace hr::race
