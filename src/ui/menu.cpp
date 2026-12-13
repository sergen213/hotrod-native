#include "ui/menu.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <format>

#include <SDL3/SDL.h>

#include "audio/game_sounds.h"
#include "core/log.h"
#include "core/settings.h"
#include "core/vfs.h"
#include "game/career.h"
#include "input/input_system.h"
#include "render/canvas.h"
#include "save/settings_cfg.h"
#include "ui/registry.h"
#if HR_HAVE_MEDIA
#include "media/video.h"
#endif

namespace hr::ui {

namespace hlog = core::log;
namespace mm = formats::menumap;

// ---------------------------------------------------------------------------------------------------------------
// Screen table (ui.md §1)

namespace {

struct ScreenInfo {
    int id;
    std::string_view name;
    std::string_view backdrop;
};

constexpr ScreenInfo kScreens[] = {
    {0x00, "main", "menu\\main\\main_background.jpg"},
    {0x01, "options", "menu\\options\\options_background.jpg"},
    {0x02, "controls", "menu\\controller\\controls_background.jpg"},
    {0x03, "display", "menu\\display\\display_background.jpg"},
    {0x04, "sound", "menu\\sound\\sound_background.jpg"},
    {0x05, "stats", "menu\\Stats\\stats_background.jpg"},
    {0x06, "quickstats", "menu\\quick stats\\quickstats_background.jpg"},
    {0x07, "credits", "menu\\credits\\credits_background.jpg"},
    {0x09, "map", "menu\\map\\map_background.jpg"},
    {0x0a, "profile", "menu\\profile\\profile_background.jpg"},
    {0x0b, "racers", "menu\\racers\\racers_background.jpg"},
    {0x0c, "garage", "menu\\garage\\garage_background.jpg"},
    {0x0d, "lastminute", "menu\\lastminute\\lastmin_background.jpg"},
    {0x0e, "dragstrip", "menu\\dragstrip\\dragstrip_background.jpg"},
    {0x0f, "calendar", "menu\\calendar\\calendar_background.jpg"},
    {0x10, "paintshop", "menu\\paintshop\\paint_background.jpg"},
    {0x11, "partstore", "menu\\partstore\\parts_background.jpg"},
    {0x12, "shopper_cars", "menu\\shopper_cars\\shopper_cars_background.jpg"},
    {0x13, "shopper_parts", "menu\\shopper_parts\\shopper_parts_background.jpg"},
    {0x14, "shopper_events", "menu\\shopper_events\\shopper_events_background.jpg"},
    {0x15, "shopper_hr", "menu\\shopper_hr\\shopper_hr_background.jpg"},
    {0x16, "multiset_host", "menu\\multiset\\multiset_background.jpg"},
    {0x17, "multiset_internet", "menu\\multiset\\multiset_background.jpg"},
    {0x18, "multiset_network", "menu\\multiset\\multiset_background.jpg"},
    {0x19, "multilobby", "menu\\multiplayer lobby\\multilobby_background.jpg"},
    {0x1d, "career", "menu\\career\\career_background.jpg"},
    {0x1e, "magazine", ""},
    {0x1f, "hiscores", "menu\\hiscores\\best_times_background.jpg"},
    {0x20, "splash", "menu\\splash\\splash.jpg"},
    {0x40, "video", "menu\\display\\display_background.jpg"}, // port: Options > Video > More (every graphics setting)
    {0x41, "lighting", "menu\\display\\display_background.jpg"}, // port: Video > More (shadows, time of day)
    {0x42, "calibration", "menu\\controller\\controls_background.jpg"},
};

const ScreenInfo* info(int id)
{
    for (const auto& s : kScreens)
        if (s.id == id) return &s;
    return nullptr;
}

constexpr int kCursorW = 32, kCursorH = 32;
constexpr const char* kCursor = "menu\\cursor.tga";
constexpr float kPadCursorSpeed = 600.0f; // canvas px/s at full stick deflection (original: 2*lX per frame, UNKNOWN scale)

std::string lower(std::string_view s)
{
    std::string r(s);
    for (auto& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

// Placeholder for screens owned by modules that have not registered them yet.
class NotYetAvailable final : public Screen {
public:
    NotYetAvailable(MenuSystem& m, int id, int back)
        : Screen(m, id, std::string(screenBackdrop(id)), {}, {}), back_(back)
    {
    }
    void enter() override
    {
        load();
        hlog::error("ui: screen 0x{:02x} ({}) is NOT YET AVAILABLE (no module registered it); Esc/click returns",
                    id(), screenName(id()));
    }
    void click(std::uint32_t) override {}
    void update() override
    {
        if (menu_.keyboard().consume(dik::Escape) || menu_.leftClicked()) {
            menu_.clearLeftClick();
            menu_.switchTo(back_);
        }
    }
    void frame(std::uint32_t) override
    {
        const std::string text = std::format("{} - NOT YET AVAILABLE", screenName(id()));
        const int w = textWidth(0, text);
        menu_.painter().fill(static_cast<float>(400 - w / 2 - 12), 280, static_cast<float>(w + 24), 40,
                             {1, 1, 1, 0.85f});
        print(0, 400 - w / 2, 290, text);
    }

private:
    int back_;
};

} // namespace

std::string_view screenName(int id)
{
    const auto* s = info(id);
    return s ? s->name : std::string_view{};
}

std::string_view screenBackdrop(int id)
{
    const auto* s = info(id);
    return s ? s->backdrop : std::string_view{};
}

std::optional<int> screenFromName(std::string_view s)
{
    const std::string l = lower(s);
    for (const auto& i : kScreens)
        if (i.name == l) return i.id;
    int v = 0;
    const bool hex = l.starts_with("0x");
    const char* b = l.data() + (hex ? 2 : 0);
    auto [p, ec] = std::from_chars(b, l.data() + l.size(), v, hex ? 16 : 10);
    if (ec == std::errc{} && p == l.data() + l.size()) return v;
    return std::nullopt;
}

// ---------------------------------------------------------------------------------------------------------------
// Screen

Screen::Screen(MenuSystem& menu, int id, std::string backdrop, std::string hitTga, std::string refTga)
    : menu_(menu), id_(id), backdrop_(std::move(backdrop)), hitTga_(std::move(hitTga)), refTga_(std::move(refTga))
{
}

void Screen::load()
{
    auto read = [&](const std::string& tga, mm::Kind kind, std::vector<mm::Rect>& out) {
        out.clear();
        if (tga.empty() || !menu_.services().vfs) return;
        const std::string path = mm::companionPath(tga, kind);
        auto bytes = menu_.services().vfs->read(path);
        std::string err;
        if (!bytes) {
            hlog::error("ui: {} not found", path);
            return;
        }
        if (auto r = mm::parse(*bytes, err)) out = std::move(*r);
        else hlog::error("ui: {}: {}", path, err);
    };
    read(refTga_, mm::Kind::Ref, refs_);
    read(hitTga_, mm::Kind::Hit, hits_);
    elements_.clear();
    popups_.clear();
    lastHover_ = 0;
}

int Screen::addRollover(std::string image, int rid, std::uint32_t pickKey, int optVar, int optDir, bool blend)
{
    if (pickKey == 0 || elementByKey(pickKey) >= 0)
        hlog::error("ui: screen 0x{:02x}: rollover {} needs a unique non-zero pick key", id_, image);
    elements_.push_back({rid, pickKey, optVar, 0, optDir, blend, std::move(image)});
    return static_cast<int>(elements_.size()) - 1;
}

int Screen::addStatic(std::string image, int rid, int optVar, int optValue, bool blend)
{
    elements_.push_back({rid, 0, optVar, optValue, 0, blend, std::move(image)});
    return static_cast<int>(elements_.size()) - 1;
}

int Screen::addPopup(std::string image, bool* visible, int kind, int x, int y)
{
    const bool paper = image.find("shopper_") != std::string::npos; // string s_ShopperPrefix 0x48a0bc
    const int idx = addStatic(std::move(image), 0);
    popups_.push_back({visible, kind, paper, idx, x, y});
    return idx;
}

const mm::Rect& Screen::ref(int rid) const
{
    static const mm::Rect none{};
    if (rid < 0 || static_cast<std::size_t>(rid) >= refs_.size()) {
        hlog::error("ui: screen 0x{:02x}: rid {} >= numRefs {}", id_, rid, refs_.size()); // assert in cpMenu::drawElement (0x430050)
        return none;
    }
    return refs_[static_cast<std::size_t>(rid)];
}

std::uint32_t Screen::pickKeyAt(int x, int y) const { return mm::pickKey(mm::hitTest(hits_, x, y)); }

int Screen::elementByKey(std::uint32_t key) const
{
    if (key == 0) return -1;
    for (std::size_t i = 0; i < elements_.size(); ++i)
        if (elements_[i].pickKey == key) return static_cast<int>(i);
    return -1;
}

std::optional<std::pair<int, int>> Screen::buttonCentre(int rid) const
{
    for (const auto& e : elements_) {
        if (e.pickKey == 0 || e.rid != rid || static_cast<std::size_t>(rid) >= refs_.size()) continue;
        // Click where the HIT map returns this element's key (REF and HIT rects usually coincide).
        for (const auto& h : hits_)
            if (mm::pickKey(h.value) == e.pickKey) {
                const int x = static_cast<int>((h.x0 + h.x1) / 2), y = static_cast<int>((h.y0 + h.y1) / 2);
                if (pickKeyAt(x, y) == e.pickKey) return std::pair{x, y};
            }
    }
    return std::nullopt;
}

void Screen::drawImage(std::string_view path, int x, int y, bool blend)
{
    auto& p = menu_.painter();
    p.draw(p.texture(path), static_cast<float>(x), static_cast<float>(y), blend);
}

void Screen::drawElementAt(int index, int x, int y)
{
    if (index < 0 || static_cast<std::size_t>(index) >= elements_.size()) return;
    const auto& e = elements_[static_cast<std::size_t>(index)];
    drawImage(e.image, x, y, e.blend);
}

void Screen::drawElement(int index)
{
    if (index < 0 || static_cast<std::size_t>(index) >= elements_.size()) return;
    const auto& r = ref(elements_[static_cast<std::size_t>(index)].rid);
    drawElementAt(index, static_cast<int>(r.x0), static_cast<int>(r.y0));
}

void Screen::print(int font, int x, int y, std::string_view text)
{
    menu_.noteText(text);
    menu_.font(font).draw(menu_.painter(), text, x, y);
}

void Screen::print(int font, int x, int y, std::string_view text, glm::vec4 color)
{
    menu_.noteText(text);
    menu_.font(font).draw(menu_.painter(), text, x, y, color);
}

int Screen::textWidth(int font, std::string_view text) const { return menu_.font(font).width(text); }

void Screen::hover(std::uint32_t key, int dx, int dy)
{
    const int idx = elementByKey(key);
    if (idx < 0) return;
    if (key != lastHover_) {
        menu_.playSound(3); // MouseOver.WAV (restart)
        lastHover_ = key;
    }
    const auto& r = ref(elements_[static_cast<std::size_t>(idx)].rid);
    drawElementAt(idx, static_cast<int>(r.x0) + dx, static_cast<int>(r.y0) + dy);
}

void Screen::drawStatics()
{
    auto& o = menu_.options();
    for (std::size_t i = 0; i < elements_.size(); ++i) {
        const auto& e = elements_[i];
        if (e.pickKey == 0 && e.optVar != 0 && static_cast<int>(o.get(e.optVar)) == e.optValue)
            drawElement(static_cast<int>(i));
    }
}

bool Screen::genericClick(std::uint32_t key)
{
    const int idx = elementByKey(key);
    if (idx < 0) return false;
    const auto& e = elements_[static_cast<std::size_t>(idx)];
    if (e.optVar == 0) return false;
    auto& o = menu_.options();
    const std::uint32_t n = o.opt[static_cast<std::size_t>(e.optVar)].numChoices;
    if (n == 0) return true;
    const std::uint32_t v = o.get(e.optVar);
    o.set(e.optVar, e.optDir == 0 ? (v + 1) % n : (v == 0 ? n - 1 : v - 1)); // cpGameOptions::cycle (0x4166a0)
    return true;
}

void Screen::drawPopup()
{
    for (const auto& p : popups_)
        if (*p.visible) {
            drawImage(elements_[static_cast<std::size_t>(p.element)].image, p.x, p.y, false);
            return;
        }
}

bool Screen::popupBlocking()
{
    for (const auto& p : popups_) {
        if (!*p.visible) continue;
        if (p.kind == 0) return true;
        const int dx = menu_.mouseX() - p.x, dy = menu_.mouseY() - p.y;
        if (dx >= 76 && dx <= 144 && dy >= 71 && dy <= 104)
            drawImage(p.paper ? "menu\\generic\\popup_paper_yes_roll.JPG" : "menu\\generic\\popup_yes_roll.JPG",
                      p.x + 76, p.y + 71, false);
        else if (dx >= 246 && dx <= 314 && dy >= 70 && dy <= 104)
            drawImage(p.paper ? "menu\\generic\\popup_paper_no_roll.JPG" : "menu\\generic\\popup_no_roll.JPG",
                      p.x + 246, p.y + 70, false);
        return true;
    }
    return false;
}

PopupResult Screen::popupInput()
{
    PopupResult r;
    auto& kb = menu_.keyboard();
    for (std::size_t i = 0; i < popups_.size(); ++i) {
        auto& p = popups_[i];
        if (!*p.visible) continue;
        r.index = static_cast<int>(i) + 1;
        if (p.kind == 0) {
            bool done = kb.consume(dik::Escape);
            for (int k = 0; !done && k < 256; ++k)
                if (kb.pending(k)) {
                    kb.consume(k);
                    done = true;
                }
            if (!done && menu_.leftClicked()) {
                menu_.clearLeftClick();
                done = true;
            }
            if (done) {
                *p.visible = false;
                r.yes = r.answered = true;
                return r;
            }
            continue; // not answered: Menu_PollPopupAnswer (0x431190) goes on with the next visible popup
        }
        if (menu_.leftClicked()) {
            menu_.clearLeftClick();
            const int dx = menu_.mouseX() - p.x, dy = menu_.mouseY() - p.y;
            if (dx >= 0x4c && dx <= 0x90 && dy >= 0x47 && dy <= 0x68) kb.inject(dik::Y);
            else if (dx > 0xf5 && dx < 0x13b && dy > 0x45 && dy < 0x69) kb.inject(dik::N);
        }
        if (kb.consume(dik::Y)) {
            *p.visible = false;
            r.yes = r.answered = true;
            return r;
        }
        if (kb.consume(dik::N)) {
            *p.visible = false;
            r.answered = true;
            return r;
        }
    }
    return r;
}

// ---------------------------------------------------------------------------------------------------------------
// MenuSystem

MenuSystem::MenuSystem(Services services) : services_(std::move(services)), painter_(*services_.vfs) {}

MenuSystem::~MenuSystem()
{
#if HR_HAVE_MEDIA
    if (title_ && painter_.renderer()) title_->release(*painter_.renderer());
#endif
    title_.reset();
}

save::GameOptions& MenuSystem::options() { return *services_.options; }

bool MenuSystem::registered(int id) const { return findScreenFactory(id) != nullptr; }

Screen* MenuSystem::screen(int id)
{
    if (auto it = screens_.find(id); it != screens_.end()) return it->second.get();
    const ScreenFactory* f = findScreenFactory(id);
    if (!f) return nullptr;
    auto s = (*f)(*this);
    if (!s) return nullptr;
    return screens_.emplace(id, std::move(s)).first->second.get();
}

bool MenuSystem::build(std::string& error)
{
    if (!large_.load(*services_.vfs, formats::font::kMenuScaleLarge, error)) return false;
    if (!small_.load(*services_.vfs, formats::font::kMenuScaleSmall, error)) return false;
    initialising_ = true; // g_MenuPreloading (0x4a0a9c)
    for (int id : registeredScreens())
        if (auto* s = screen(id)) {
            currentScreen_ = s;
            current_ = id;
            s->enter();
            s->leave();
        }
    initialising_ = false;
    currentScreen_ = nullptr;
    moveCursor(400, 200);
    switchTo(screen_id::Main);
    return true;
}

void MenuSystem::openOverRace()
{
    overRace_ = true;
    switchTo(screen_id::Options);
}

void MenuSystem::switchTo(int id)
{
    if (currentScreen_) currentScreen_->leave();
    // Input keeps ticking during races. A held while quitting must not click the results screen.
    if (const auto* in = services_.input) {
        padAccept_ = in->state().down(input::Action::MenuAccept);
        padBack_ = in->state().down(input::Action::MenuBack);
        padClickHeld_ = false;
    }
    if (overRace_ && id == screen_id::Main) { // back to the paused race (the main menu is not entered)
        overRace_ = false;
        if (services_.sounds) services_.sounds->stopMenuAmbience();
        return;
    }
    Screen* s = screen(id);
    if (!s) {
        if (std::find(missing_.begin(), missing_.end(), id) == missing_.end()) missing_.push_back(id);
        auto it = screens_.find(0x1000 + id);
        if (it == screens_.end())
            it = screens_.emplace(0x1000 + id, std::make_unique<NotYetAvailable>(*this, id, current_)).first;
        s = it->second.get();
    }
    current_ = id;
    currentScreen_ = s;
    s->enter();
}

void MenuSystem::moveCursor(int x, int y)
{
    mouseX_ = std::clamp(x, 0, 799 - kCursorW);
    mouseY_ = std::clamp(y, 0, 599 - kCursorH / 2);
    padX_ = static_cast<float>(mouseX_);
    padY_ = static_cast<float>(mouseY_);
}

void MenuSystem::handleEvent(const SDL_Event& e)
{
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
        if (!e.key.repeat) keyboard_.press(dikFromScancode(e.key.scancode));
        break;
    case SDL_EVENT_KEY_UP: keyboard_.release(dikFromScancode(e.key.scancode)); break;
    case SDL_EVENT_MOUSE_MOTION: {
        mouseDX_ += static_cast<int>(e.motion.xrel);
        mouseDY_ += static_cast<int>(e.motion.yrel);
        if (cursorFrozen_) break;
        int w = 0, h = 0;
        if (SDL_Window* win = SDL_GetWindowFromID(e.motion.windowID)) SDL_GetWindowSize(win, &w, &h);
        if (w <= 0 || h <= 0) break;
        const auto r = render::fitCanvas({kCanvasW, kCanvasH}, w, h);
        if (r.w <= 0 || r.h <= 0) break;
        moveCursor(static_cast<int>((e.motion.x - static_cast<float>(r.x)) * kCanvasW / static_cast<float>(r.w)),
                   static_cast<int>((e.motion.y - static_cast<float>(r.y)) * kCanvasH / static_cast<float>(r.h)));
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (e.button.button == SDL_BUTTON_LEFT) leftHeld_ = true;
        if (e.button.button == SDL_BUTTON_RIGHT) rightHeld_ = true;
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP: // click = release edge (+0x50 / +0x58)
        if (e.button.button == SDL_BUTTON_LEFT && leftHeld_) leftClick_ = true, leftHeld_ = false;
        if (e.button.button == SDL_BUTTON_RIGHT && rightHeld_) rightClick_ = true, rightHeld_ = false;
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_BUTTON_UP: joyButtonEdge_ = true; break; // title skip (startup.md §3)
    case SDL_EVENT_WINDOW_FOCUS_LOST: keyboard_.clear(); leftHeld_ = rightHeld_ = false; break;
    default: break;
    }
    if (currentScreen_ && !titleActive_) currentScreen_->onEvent(e);
}

void MenuSystem::updateMenuInput()
{
    auto* in = services_.input;
    if (!in) return;
    using input::Action;
    const auto& st = in->state();
    // Gamepad/arrow cursor (option 2 == 2 drives the cursor with the stick in the original, input.md §4).
    const float dx = st.value(Action::MenuRight) - st.value(Action::MenuLeft);
    const float dy = st.value(Action::MenuDown) - st.value(Action::MenuUp);
    if ((dx != 0.0f || dy != 0.0f) && !cursorFrozen_) {
        padX_ += dx * kPadCursorSpeed * static_cast<float>(dt_);
        padY_ += dy * kPadCursorSpeed * static_cast<float>(dt_);
        const float px = padX_, py = padY_;
        moveCursor(static_cast<int>(px), static_cast<int>(py));
        padX_ = std::clamp(px, 0.0f, static_cast<float>(799 - kCursorW));
        padY_ = std::clamp(py, 0.0f, static_cast<float>(599 - kCursorH / 2));
    }
    const bool accept = st.down(Action::MenuAccept), back = st.down(Action::MenuBack);
    const bool pressAccept = accept && !padAccept_ && !keyboard_.held(dik::Enter);
    const bool pressBack = back && !padBack_;
    padAccept_ = accept;
    padBack_ = back;
    if (!accept) padClickHeld_ = false;
    if (!pressAccept && !pressBack) return;
    if (currentScreen_->exitPrompt()) {
        keyboard_.inject(pressBack ? dik::N : dik::Y);
        return;
    }
    if (pressAccept) leftClick_ = padClickHeld_ = true;
    if (pressBack) keyboard_.inject(dik::Escape);
}

bool MenuSystem::claimVoiceTip(int index)
{
    if (initialising_) return false;
    auto& flags = services_.career ? services_.career->profile().voiceTipPlayed : voiceTips_;
    auto& f = flags.at(static_cast<std::size_t>(index));
    if (f) return false;
    f = 1;
    return true;
}

void MenuSystem::playSound(int id)
{
    if (services_.sounds) services_.sounds->play(static_cast<audio::GameSound>(id));
}
void MenuSystem::playSoundIfIdle(int id)
{
    if (services_.sounds) services_.sounds->playIfIdle(static_cast<audio::GameSound>(id));
}
void MenuSystem::stopSound(int id)
{
    if (services_.sounds) services_.sounds->stop(static_cast<audio::GameSound>(id));
}
bool MenuSystem::soundPlaying(int id) const
{
    return services_.sounds && services_.sounds->isPlaying(static_cast<audio::GameSound>(id));
}
void MenuSystem::setAmbienceVolume(float v)
{
    if (services_.sounds) services_.sounds->setMenuAmbienceReduced(v < 1.0f);
}

void MenuSystem::requestQuit()
{
    if (services_.quit) services_.quit();
}

void MenuSystem::saveOptions()
{
    if (services_.saveDir.empty() || !services_.options) return;
    std::error_code ec;
    std::filesystem::create_directories(services_.saveDir, ec);
    if (!services_.options->save(services_.saveDir / "SETTINGS.CFG"))
        hlog::error("ui: cannot write {}", (services_.saveDir / "SETTINGS.CFG").string());
}

void MenuSystem::saveSettings()
{
    if (services_.settingsPath.empty() || !services_.settings) return;
    std::string err;
    if (!core::saveSettings(services_.settingsPath, *services_.settings, err)) hlog::error("ui: settings: {}", err);
}

void MenuSystem::runTitle()
{
    // cpMenuSystem::playTitleVideo (0x456e40) (startup.md §3).
    const bool skip = keyboard_.consume(dik::Space) || keyboard_.consume(dik::Escape) ||
                      keyboard_.consume(dik::Enter) || joyButtonEdge_ || leftClick_;
    joyButtonEdge_ = false;
    leftClick_ = false;
    auto* r = painter_.renderer();
    auto finish = [&] {
        stopSound(15);
        if (options().get(opt::MenuAmbienceOff) == 0) setAmbienceVolume(1.0f);
#if HR_HAVE_MEDIA
        if (title_ && r) title_->release(*r);
#endif
        title_.reset();
    };
    if (skip) {
        ++titleCounter_;
        finish();
    }
    if (titleCounter_ > 3) {
        finish();
        titleActive_ = false;
        return;
    }
    if (!title_) {
        playSoundIfIdle(15); // Title.ogg
        setAmbienceVolume(0.1f);
        std::string err = "built without FFmpeg (hr_media)";
        bool ok = false;
#if HR_HAVE_MEDIA
        title_ = std::make_unique<media::VideoPlayer>();
        ok = title_->open(*services_.vfs, "videos\\title.avi", err);
#endif
        if (!ok) {
            hlog::warn("title video unavailable ({}): showing the splash screen", err);
            finish();
            ++titleCounter_;
            titleActive_ = false;
            switchTo(screen_id::Splash);
            return;
        }
    }
#if HR_HAVE_MEDIA
    if (!r || !r->beginFrame({0, 0, 0, 1})) return;
    const bool running = title_->update(dt_, *r);
    painter_.begin(winW_, winH_);
    if (title_->texture()) {
        render::Sprite s;
        s.texture = title_->texture();
        s.size = {kCanvasW, kCanvasH}; // scaling of the original player UNKNOWN: fills the 800x600 screen
        s.blend = render::BlendMode::Opaque;
        r->sprite(s);
    }
    r->endFrame();
    if (!running) {
        finish();
        ++titleCounter_;
    }
#endif
}

void MenuSystem::drawScreenPass(std::uint32_t& key)
{
    Screen* s = currentScreen_;
    painter_.fill(0, 0, kCanvasW, kCanvasH, {1, 1, 1, 1}); // clear to white
    if (!s->backdrop().empty()) painter_.draw(painter_.texture(s->backdrop()), 0, 0, false);
    key = s->pickKeyAt(mouseX_, mouseY_);
    s->drawStatics();
    s->hover(key, 0, 0);
    s->frame(key);
}

void MenuSystem::frame(double dt, int winW, int winH)
{
    dt_ = dt > 0.1 ? 0.1 : dt; // cpMenuSystem::run (0x457140) clamps the frame delta to 0.1 s
    time_ += dt_;
    winW_ = winW;
    winH_ = winH;
    if (services_.sounds) services_.sounds->setVoiceTipsEnabled(options().get(opt::VoiceTipsOff) == 0);
    if (titleActive_) {
        runTitle();
        if (titleActive_) return;
    }
    if (!currentScreen_) return;
    if (services_.sounds) services_.sounds->startMenuAmbience(); // add_sound when not playing
    updateMenuInput();
    currentScreen_->update(); // may restart the renderer (display screen)
    auto* r = painter_.renderer();
    if (!r || !r->beginFrame({0, 0, 0, 1})) {
        leftClick_ = rightClick_ = false;
        return;
    }
    painter_.begin(winW, winH);
    frameText_.clear();
    std::uint32_t key = 0;
    Screen* before = currentScreen_;
    drawScreenPass(key);
    if (currentScreen_ != before) drawScreenPass(key); // screen changed during the calls: redo with the new one
    if (gamma_ > 1.0f) painter_.fill(0, 0, kCanvasW, kCanvasH, {1, 1, 1, (gamma_ - 1.0f) * 0.3f});
    else if (gamma_ < 1.0f) painter_.fill(0, 0, kCanvasW, kCanvasH, {0, 0, 0, (1.0f - gamma_) * 0.6f});
    if (!cursorHidden_) painter_.draw(painter_.texture(kCursor), static_cast<float>(mouseX_),
                                      static_cast<float>(mouseY_), true);
    currentScreen_->postCursor(key);
    if (leftClick_ && key != 0) {
        playSoundIfIdle(1); // ButtonClick.WAV
        currentScreen_->click(key);
    }
    currentScreen_->render3D();
    r->endFrame();
    currentScreen_->afterFlip();
    leftClick_ = rightClick_ = false;
    mouseDX_ = mouseDY_ = 0;
    if (raceRequested_) {
        raceRequested_ = false;
        if (services_.startRace) {
            if (services_.sounds) services_.sounds->stopMenuAmbience(); // cpMenuSystem::leaveMenus (0x457430)
            saveOptions();                                               // Race_LoadRace (0x46d380) saves SETTINGS.CFG
            if (!services_.startRace()) hlog::error("ui: race start failed");
        } else {
            hlog::error("ui: race requested but the race module is NOT YET AVAILABLE");
        }
    }
}

} // namespace hr::ui
