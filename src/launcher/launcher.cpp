#include "launcher/launcher.h"

#include <algorithm>
#include <cstring>
#include <format>

#include <SDL3/SDL.h>

#include "core/log.h"
#include "core/paths.h"
#include "install/game_import.h"
#include "input/input_system.h"
#include "platform/platform.h"
#include "render/canvas.h"

namespace hr::launcher {

namespace fs = std::filesystem;
namespace hlog = core::log;
using render::Rect;

namespace {

constexpr int kW = ui::kCanvasW, kH = ui::kCanvasH;
constexpr const char* kBackground = "menu/main/main_background.jpg";

const glm::vec4 kText{0.86f, 0.86f, 0.86f, 1.0f}, kValue{1.0f, 0.83f, 0.35f, 1.0f}, kHeader{1.0f, 0.55f, 0.12f, 1.0f},
    kOk{0.45f, 0.92f, 0.45f, 1.0f}, kErr{1.0f, 0.38f, 0.32f, 1.0f}, kDim{0.55f, 0.55f, 0.55f, 1.0f},
    kPanel{0.0f, 0.0f, 0.0f, 0.45f}, kHot{1.0f, 0.55f, 0.1f, 0.30f}, kButton{0.55f, 0.16f, 0.05f, 0.85f},
    kButtonHot{0.85f, 0.32f, 0.08f, 0.95f};

bool inside(const Rect& r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

std::string home(std::string p)
{
    const char* h = std::getenv("HOME");
    if (h && *h && p.starts_with(h)) p = "~" + p.substr(std::string_view(h).size());
    return p;
}

} // namespace

Launcher::Launcher(Model& model) : model_(model) { mountGameData(); }

Launcher::~Launcher() { detach(); }

void Launcher::attach(render::IRenderer* r)
{
    renderer_ = r;
    if (painter_) painter_->attach(r);
    if (r) {
        const auto& caps = r->capabilities();
        model_.setDeviceInfo(std::string(render::backendName(r->backend())), caps.deviceName, caps.maxAnisotropy);
    }
}

void Launcher::detach()
{
    if (painter_) painter_->detach();
    renderer_ = nullptr;
}

// Own VFS for the menu art/font: re-mounted whenever the game folder changes.
void Launcher::mountGameData()
{
    if (painter_) painter_->detach();
    painter_.reset();
    large_.reset();
    small_.reset();
    vfs_ = std::make_unique<core::Vfs>();
    std::string err;
    if (model_.gameDirOk() && model_.gameDir()) {
        if (!core::mountGameVfs(*vfs_, *model_.gameDir(), {}, err)) {
            hlog::warn("launcher: game data not mounted: {}", err);
            vfs_ = std::make_unique<core::Vfs>();
        } else {
            // The menu font is dark glyphs with alpha; white copies are tinted per use.
            const auto load = [&](double scale, const char* key) -> std::optional<GameFont> {
                auto f = formats::font::loadFont2D(*vfs_, formats::font::kMenuFontDir, scale, err);
                if (!f) return std::nullopt;
                for (auto& g : f->glyphs)
                    if (g)
                        for (std::size_t i = 0; i + 3 < g->image.rgba.size(); i += 4)
                            g->image.rgba[i] = g->image.rgba[i + 1] = g->image.rgba[i + 2] = 255;
                return GameFont{std::move(*f), key};
            };
            large_ = load(formats::font::kMenuScaleLarge, "lfont_l");
            small_ = load(formats::font::kMenuScaleSmall, "lfont_s");
            if (!large_ || !small_) {
                hlog::warn("launcher: menu font unavailable ({}); built-in font used", err);
                large_.reset();
                small_.reset();
            }
        }
    }
    painter_ = std::make_unique<ui::Painter>(*vfs_);
    painter_->attach(renderer_);
}

// ---- text -------------------------------------------------------------------------------------------------------

bool Launcher::gameFontCan(std::string_view s) const
{
    if (!large_) return false;
    return std::ranges::all_of(s, [&](char c) {
        const auto u = static_cast<unsigned char>(c);
        return u == ' ' || large_->font.glyph(u) != nullptr;
    });
}

// SDL's built-in 8x8 debug font rendered once per string with a software renderer.
const core::Image& Launcher::builtinText(const std::string& s, int scale)
{
    const std::string key = std::format("{}|{}", scale, s);
    if (auto it = builtin_.find(key); it != builtin_.end()) return it->second;
    core::Image img;
    const int w = std::max(1, static_cast<int>(s.size()) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * scale);
    const int h = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * scale;
    img.width = static_cast<std::uint32_t>(w);
    img.height = static_cast<std::uint32_t>(h);
    img.rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
    if (SDL_Surface* surf = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32)) {
        if (SDL_Renderer* r = SDL_CreateSoftwareRenderer(surf)) {
            SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
            SDL_RenderClear(r);
            SDL_SetRenderScale(r, static_cast<float>(scale), static_cast<float>(scale));
            SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
            SDL_RenderDebugText(r, 0, 0, s.c_str());
            SDL_FlushRenderer(r);
            SDL_DestroyRenderer(r);
            for (int y = 0; y < h; ++y)
                std::memcpy(img.rgba.data() + static_cast<std::size_t>(y) * w * 4,
                            static_cast<const std::uint8_t*>(surf->pixels) + static_cast<std::size_t>(y) * surf->pitch,
                            static_cast<std::size_t>(w) * 4);
        }
        SDL_DestroySurface(surf);
    }
    return builtin_.emplace(key, std::move(img)).first->second;
}

int Launcher::textHeight(Size sz) const
{
    if (large_) {
        const auto* a = (sz == Size::Large ? large_ : small_)->font.glyph('A');
        return a ? a->height : 12;
    }
    return sz == Size::Large ? 14 : 9;
}

int Launcher::textWidth(std::string_view s, Size sz) const
{
    if (gameFontCan(s)) return formats::font::textWidth((sz == Size::Large ? large_ : small_)->font, s);
    return static_cast<int>(s.size()) * (sz == Size::Large ? 14 : 9);
}

void Launcher::text(std::string_view s, int x, int y, Size sz, glm::vec4 color)
{
    if (s.empty()) return;
    if (gameFontCan(s)) {
        const auto& f = *(sz == Size::Large ? large_ : small_);
        for (const auto& g : formats::font::layoutText(f.font, s, x, y)) {
            const auto* t = painter_->texture(f.key + std::to_string(g.code), f.font.glyph(g.code)->image);
            painter_->drawScaled(t, static_cast<float>(g.x), static_cast<float>(g.y), static_cast<float>(g.width),
                                 static_cast<float>(g.height), true, color);
        }
        return;
    }
    // Built-in font: rendered at 2x, shown at 14 px (large) or 9 px (small) per glyph.
    const std::string str(s);
    const auto* t = painter_->texture("ltext:" + str, builtinText(str, 2));
    const float px = sz == Size::Large ? 14.0f : 9.0f;
    painter_->drawScaled(t, static_cast<float>(x), static_cast<float>(y), px * static_cast<float>(s.size()), px, true,
                         color);
}

void Launcher::textFit(std::string s, int x, int y, int maxW, Size sz, glm::vec4 color, bool cutLeft)
{
    if (textWidth(s, sz) > maxW) {
        if (cutLeft) {
            while (s.size() > 1 && textWidth("..." + s, sz) > maxW) s.erase(0, 1);
            s = "..." + s;
        } else {
            while (s.size() > 1 && textWidth(s + "...", sz) > maxW) s.pop_back();
            s += "...";
        }
    }
    text(s, x, y, sz, color);
}

void Launcher::textCentered(std::string_view s, const Rect& r, Size sz, glm::vec4 color)
{
    text(s, r.x + (r.w - textWidth(s, sz)) / 2, r.y + (r.h - textHeight(sz)) / 2, sz, color);
}

// ---- layout -----------------------------------------------------------------------------------------------------

void Launcher::buildLayout()
{
    items_.clear();
    const auto row = [&](Field f, int x, int y, int w, int h = 26) {
        Item it{f, {x, y, w, h}, {}, {}};
        const int vx = x + 160;
        it.minus = {vx, y + 2, h - 4, h - 4};
        it.plus = {x + w - h, y + 2, h - 4, h - 4};
        items_.push_back(it);
    };
    const auto button = [&](Field f, Rect r) { items_.push_back({f, r, {}, {}}); };
    items_.push_back({Field::GameDir, {20, 56, 512, 26}, {}, {}});
    button(Field::ImportCd, {540, 56, 156, 26});
    button(Field::Browse, {704, 56, 76, 26});
    int y = 136;
    for (Field f : {Field::Renderer, Field::Resolution, Field::WindowMode, Field::Vsync, Field::FpsLimit,
                    Field::Anisotropy, Field::Msaa, Field::TextureDetail, Field::FogDistance, Field::UiFilter,
                    Field::HudLayout, Field::Shadows, Field::TimeOfDay, Field::PauseOnFocusLoss, Field::ConfineMouse}) {
        row(f, 20, y, 370, 24);
        y += 25;
    }
    y = 136;
    for (Field f : {Field::MasterVolume, Field::MusicVolume, Field::EffectsVolume, Field::VoiceVolume,
                    Field::AudioDevice}) {
        row(f, 410, y, 370);
        y += 30;
    }
    row(Field::Controller, 410, 316, 370);
    button(Field::ConfigureControls, {410, 346, 370, 26});
    button(Field::ImportSaves, {530, 452, 130, 26});
    button(Field::OpenSaves, {668, 452, 112, 26});
    items_.push_back({Field::SkipLauncher, {20, 540, 370, 26}, {}, {}});
    button(Field::Launch, {440, 528, 160, 48});
    button(Field::Quit, {620, 528, 160, 48});
}

std::optional<Field> Launcher::selected() const
{
    if (selected_ < 0 || selected_ >= static_cast<int>(items_.size())) return std::nullopt;
    return items_[static_cast<std::size_t>(selected_)].field;
}

// ---- input ------------------------------------------------------------------------------------------------------

void Launcher::hover(int x, int y)
{
    if (items_.empty()) buildLayout();
    hot_ = -1;
    for (std::size_t i = 0; i < items_.size(); ++i)
        if (inside(items_[i].rect, x, y)) hot_ = static_cast<int>(i);
}

bool Launcher::click(int x, int y, bool right)
{
    if (items_.empty()) buildLayout();
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const Item& it = items_[i];
        if (!inside(it.rect, x, y)) continue;
        selected_ = static_cast<int>(i);
        if (isButton(it.field) || it.field == Field::GameDir) activate(it.field == Field::GameDir ? Field::Browse : it.field);
        else model_.cycle(it.field, right || inside(it.minus, x, y) ? -1 : 1);
        return true;
    }
    return false;
}

void Launcher::key(SDL_Keycode k)
{
    if (items_.empty()) buildLayout();
    const int n = static_cast<int>(items_.size());
    switch (k) {
    case SDLK_DOWN:
    case SDLK_TAB: selected_ = (selected_ + 1) % n; break;
    case SDLK_UP: selected_ = selected_ <= 0 ? n - 1 : selected_ - 1; break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
        if (auto f = selected(); f && !isButton(*f) && *f != Field::GameDir) model_.cycle(*f, k == SDLK_LEFT ? -1 : 1);
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (auto f = selected()) {
            if (isButton(*f)) activate(*f);
            else if (*f == Field::GameDir) activate(Field::Browse);
            else model_.cycle(*f, 1);
        } else {
            activate(Field::Launch);
        }
        break;
    case SDLK_ESCAPE: activate(Field::Quit); break;
    default: break;
    }
}

void Launcher::navigate(const input::InputState& pad)
{
    if (dialog_ || import_ || result_ != Result::None) return;
    using enum input::Action;
    if (pad.pressed(MenuBack)) key(SDLK_ESCAPE);
    else if (pad.pressed(MenuAccept)) key(SDLK_RETURN);
    else if (pad.pressed(MenuUp)) key(SDLK_UP);
    else if (pad.pressed(MenuDown)) key(SDLK_DOWN);
    else if (pad.pressed(MenuLeft)) key(SDLK_LEFT);
    else if (pad.pressed(MenuRight)) key(SDLK_RIGHT);
}

void Launcher::activate(Field f)
{
    messageError_ = false;
    switch (f) {
    case Field::Browse:
    case Field::ImportCd:
    case Field::ImportSaves: {
        if (dialog_ || import_) return;
        dialog_ = std::make_shared<Dialog>();
        dialogFor_ = f;
        const SDL_DialogFileCallback done = [](void* user, const char* const* list, int) {
            std::unique_ptr<std::shared_ptr<Dialog>> d(static_cast<std::shared_ptr<Dialog>*>(user));
            std::lock_guard g((*d)->mutex);
            (*d)->result = list && list[0] ? std::string(list[0]) : std::string();
        };
        if (f == Field::ImportCd) {
            // Both cases: the downloaded image is "....ISO" and some portals match patterns case-sensitively.
            static const SDL_DialogFileFilter filters[] = {{"CD image (.iso, .zip)", "iso;zip;ISO;ZIP"}};
            SDL_ShowOpenFileDialog(done, new std::shared_ptr<Dialog>(dialog_), window_, filters, 1,
                                   SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS), false);
            message_ = "Choose the CD image (.iso, or the .zip holding it)...";
            break;
        }
        std::string start = model_.gameDir() ? model_.gameDir()->string() : std::string();
        if (const char* h = SDL_GetUserFolder(SDL_FOLDER_HOME); start.empty() && h) start = h;
        SDL_ShowOpenFolderDialog(done, new std::shared_ptr<Dialog>(dialog_), window_,
                                 start.empty() ? nullptr : start.c_str(), false);
        message_ = f == Field::Browse ? "Choose the game folder (contains resource.rod)..."
                                      : "Choose the original install folder or Wine prefix with your saves...";
        break;
    }
    case Field::OpenSaves: {
        std::error_code ec;
        fs::create_directories(model_.paths().saveDir, ec);
        const std::string url = "file://" + model_.paths().saveDir.string();
        if (!SDL_OpenURL(url.c_str())) {
            message_ = std::string("Cannot open the folder: ") + SDL_GetError();
            messageError_ = true;
        }
        break;
    }
    case Field::ConfigureControls:
    case Field::Launch:
        if (!model_.gameDirOk()) {
            message_ = "Choose a valid game folder first";
            messageError_ = true;
            return;
        }
        result_ = f == Field::Launch ? Result::Launch : Result::ConfigureControls;
        break;
    case Field::Quit: result_ = Result::Quit; break;
    default: break;
    }
}

void Launcher::pollDialog()
{
    if (!dialog_) return;
    std::string path;
    {
        std::lock_guard lock(dialog_->mutex);
        if (!dialog_->result) return;
        path = *dialog_->result;
    }
    dialog_.reset();
    const Field forField = dialogFor_;
    if (path.empty()) {
        message_.clear();
        return;
    }
    if (forField == Field::ImportCd) {
        startImport(path, install::defaultImportDir());
    } else if (forField == Field::Browse) {
        const bool ok = setGameDir(path);
        message_ = ok ? "Game folder set: " + home(path) : "Not a usable game folder: " + home(path);
        messageError_ = !ok;
    } else {
        message_ = model_.importSaves(path);
        messageError_ = message_.starts_with("No ");
    }
}

bool Launcher::startImport(const fs::path& source, const fs::path& dest)
{
    if (import_) return false;
    import_ = std::make_shared<Import>();
    import_->dest = dest;
    message_ = "Importing the game files...";
    messageError_ = false;
    importThread_ = std::jthread([job = import_, source, dest] {
        const auto res = install::importGame(source, dest, [&](std::string_view stage, float fraction) {
            std::lock_guard g(job->mutex);
            job->stage = stage;
            job->fraction = fraction;
        });
        std::lock_guard g(job->mutex);
        job->ok = res.ok;
        job->error = res.error;
        job->done = true;
    });
    return true;
}

void Launcher::pollImport()
{
    if (!import_) return;
    std::unique_lock lock(import_->mutex);
    if (!import_->done) {
        if (!import_->stage.empty())
            message_ = std::format("{} {}%", import_->stage, static_cast<int>(import_->fraction * 100.0f));
        return;
    }
    const auto job = std::move(import_);
    lock.unlock();
    importThread_.join();
    if (!job->ok) {
        message_ = "Import failed: " + job->error;
        messageError_ = true;
        hlog::error("launcher: CD import failed: {}", job->error);
        return;
    }
    const bool ok = setGameDir(job->dest);
    message_ = ok ? "Game files imported to " + home(job->dest.string()) : "Imported folder unusable: " + home(job->dest.string());
    messageError_ = !ok;
}

bool Launcher::setGameDir(const fs::path& dir)
{
    const bool ok = model_.setGameDir(dir);
    if (ok) mountGameData();
    return ok;
}

void Launcher::handleEvent(const SDL_Event& e)
{
    const auto toCanvas = [](SDL_WindowID id, float x, float y, int& cx, int& cy) {
        int w = 0, h = 0;
        if (SDL_Window* win = SDL_GetWindowFromID(id)) SDL_GetWindowSize(win, &w, &h);
        const Rect r = render::fitCanvas({kW, kH}, w, h);
        if (r.w <= 0 || r.h <= 0) return false;
        cx = static_cast<int>((x - static_cast<float>(r.x)) * kW / static_cast<float>(r.w));
        cy = static_cast<int>((y - static_cast<float>(r.y)) * kH / static_cast<float>(r.h));
        return true;
    };
    int cx = 0, cy = 0;
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION:
        if (toCanvas(e.motion.windowID, e.motion.x, e.motion.y, cx, cy)) hover(cx, cy);
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if ((e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT) &&
            toCanvas(e.button.windowID, e.button.x, e.button.y, cx, cy))
            click(cx, cy, e.button.button == SDL_BUTTON_RIGHT);
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (hot_ >= 0) {
            const Field f = items_[static_cast<std::size_t>(hot_)].field;
            if (!isButton(f) && f != Field::GameDir) model_.cycle(f, e.wheel.y > 0 ? 1 : -1);
        }
        break;
    case SDL_EVENT_KEY_DOWN: key(e.key.key); break;
    case SDL_EVENT_QUIT: result_ = Result::Quit; break;
    default: break;
    }
}

// ---- drawing ----------------------------------------------------------------------------------------------------

void Launcher::drawRow(const Item& it, bool hot)
{
    painter_->fill(static_cast<float>(it.rect.x), static_cast<float>(it.rect.y), static_cast<float>(it.rect.w),
                   static_cast<float>(it.rect.h), hot ? kHot : kPanel);
    const int ty = it.rect.y + (it.rect.h - textHeight(Size::Small)) / 2;
    text(model_.label(it.field), it.rect.x + 8, ty, Size::Small, kText);
    for (const Rect* r : {&it.minus, &it.plus}) {
        painter_->fill(static_cast<float>(r->x), static_cast<float>(r->y), static_cast<float>(r->w),
                       static_cast<float>(r->h), hot ? kButtonHot : kButton);
        textCentered(r == &it.minus ? "-" : "+", *r, Size::Small, kText);
    }
    const Rect v{it.minus.x + it.minus.w, it.rect.y, it.plus.x - (it.minus.x + it.minus.w), it.rect.h};
    std::string s = model_.valueLabel(it.field);
    if (textWidth(s, Size::Small) > v.w - 8)
        while (s.size() > 1 && textWidth(s + "...", Size::Small) > v.w - 8) s.pop_back();
    if (s != model_.valueLabel(it.field)) s += "...";
    textCentered(s, v, Size::Small, kValue);
}

void Launcher::drawButton(const Item& it, bool hot, bool enabled)
{
    painter_->fill(static_cast<float>(it.rect.x), static_cast<float>(it.rect.y), static_cast<float>(it.rect.w),
                   static_cast<float>(it.rect.h), enabled ? (hot ? kButtonHot : kButton) : glm::vec4(0.2f, 0.2f, 0.2f, 0.8f));
    const bool big = it.field == Field::Launch || it.field == Field::Quit;
    textCentered(model_.label(it.field), it.rect, big ? Size::Large : Size::Small, enabled ? kText : kDim);
}

void Launcher::frame(int winW, int winH)
{
    pollDialog();
    pollImport();
    if (items_.empty()) buildLayout();
    if (!renderer_ || !renderer_->beginFrame({0.05f, 0.05f, 0.06f, 1.0f})) return;
    painter_->begin(winW, winH);
    auto& p = *painter_;

    if (const auto* bg = vfs_->exists(kBackground) ? p.texture(kBackground) : nullptr) {
        p.drawScaled(bg, 0, 0, kW, kH, false);
        p.fill(0, 0, kW, kH, {0.0f, 0.0f, 0.0f, 0.70f});
    } else {
        p.fill(0, 0, kW, kH, {0.07f, 0.07f, 0.09f, 1.0f});
        p.fill(0, 0, kW, 44, {0.30f, 0.08f, 0.03f, 1.0f});
    }
    textCentered("HOT ROD: AMERICAN STREET DRAG", {0, 8, kW, 30}, Size::Large, kHeader);

    const auto isHot = [&](std::size_t i) { return static_cast<int>(i) == hot_ || static_cast<int>(i) == selected_; };
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const Item& it = items_[i];
        if (it.field == Field::GameDir) {
            p.fill(static_cast<float>(it.rect.x), static_cast<float>(it.rect.y), static_cast<float>(it.rect.w),
                   static_cast<float>(it.rect.h), isHot(i) ? kHot : kPanel);
            const int ty = it.rect.y + (it.rect.h - textHeight(Size::Small)) / 2;
            text(model_.label(Field::GameDir), it.rect.x + 8, ty, Size::Small, kText);
            const std::string dir = model_.gameDir() ? home(model_.gameDir()->string()) : "(not set)";
            textFit(dir, it.rect.x + 160, ty, it.rect.w - 168, Size::Small, kValue, true);
        } else if (it.field == Field::SkipLauncher) {
            const auto& r = it.rect;
            p.fill(r.x, r.y, r.w, r.h, isHot(i) ? kHot : kPanel);
            p.fill(r.x + 6, r.y + 5, 16, 16, kText);
            p.fill(r.x + 8, r.y + 7, 12, 12, kButton);
            if (model_.settings().skipLauncher) textCentered("X", {r.x + 6, r.y + 5, 16, 16}, Size::Small, kValue);
            text(model_.label(it.field), r.x + 30, r.y + (r.h - textHeight(Size::Small)) / 2, Size::Small, kText);
        } else if (isButton(it.field)) {
            const bool needsGame = it.field == Field::Launch || it.field == Field::ConfigureControls;
            drawButton(it, isHot(i), !needsGame || model_.gameDirOk());
        } else {
            drawRow(it, isHot(i));
        }
    }
    textFit(model_.gameDirSummary(), 24, 88, 752, Size::Small, model_.gameDirOk() ? kOk : kErr);

    text("GRAPHICS", 20, 112, Size::Large, kHeader);
    text("AUDIO", 410, 112, Size::Large, kHeader);
    text("CONTROLS", 410, 292, Size::Large, kHeader);
    text("SAVES", 410, 400, Size::Large, kHeader);
    textFit(model_.deviceLine(), 24, 518, 366, Size::Small, kText);
    const auto& pads = model_.controllers();
    textFit(pads.empty() ? std::string("No joystick, gamepad or wheel connected")
                         : std::format("Connected: {}", pads.front()) +
                               (pads.size() > 1 ? std::format(" (+{})", pads.size() - 1) : std::string()),
            414, 378, 366, Size::Small, kDim);
    textFit(home(model_.paths().saveDir.string()), 414, 428, 366, Size::Small, kText, true);
    if (!message_.empty()) textFit(message_, 414, 488, 366, Size::Small, messageError_ ? kErr : kOk);
    else if (!model_.lastError().empty()) textFit(model_.lastError(), 414, 488, 366, Size::Small, kErr);
    textFit("Arrows / D-pad   Enter / A: select   Esc / B: quit", 20, 572, 410, Size::Small, kDim);
    renderer_->endFrame();
}

// ---- standalone loop --------------------------------------------------------------------------------------------

Result run(Model& model, platform::Window& window, render::IRenderer& renderer)
{
    {
        std::vector<std::pair<int, int>> modes;
        for (const auto& m : platform::displayModes(model.settings().display.display)) modes.emplace_back(m.width, m.height);
        model.setResolutions(std::move(modes));
    }
    input::InputSystem pad;
    pad.openAttachedDevices();
    const auto refreshControllers = [&] {
        std::vector<std::string> pads;
        for (const auto& d : pad.devices())
            if (input::isDrivingController(d)) pads.push_back(d.name);
        model.setControllers(std::move(pads));
    };
    refreshControllers();
    pad.tick(); // a button held at startup must be released before it activates anything
    int n = 0;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        std::vector<std::string> devs;
        if (SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n)) {
            for (int i = 0; i < n; ++i)
                if (const char* name = SDL_GetAudioDeviceName(ids[i])) devs.emplace_back(name);
            SDL_free(ids);
        }
        model.setAudioDevices(std::move(devs));
    }

    Launcher ui(model);
    ui.setWindow(window.handle());
    ui.attach(&renderer);
    window.setTitle("Hot Rod: American Street Drag - Launcher");
    SDL_ShowCursor();
    platform::EventPump pump;
    pump.subscribe([&](const SDL_Event& e) {
        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) renderer.resize(e.window.data1, e.window.data2);
        if (e.type == SDL_EVENT_JOYSTICK_ADDED || e.type == SDL_EVENT_JOYSTICK_REMOVED) {
            pad.handleEvent(e);
            refreshControllers();
        }
        ui.handleEvent(e);
    });
    while (pump.poll() && ui.result() == Result::None) {
        ui.navigate(pad.tick());
        int w = 0, h = 0;
        window.pixelSize(w, h);
        ui.frame(w, h);
        SDL_Delay(8); // a settings screen: no need to spin when vsync is off
    }
    const Result r = ui.result() == Result::None ? Result::Quit : ui.result();
    ui.detach();
    std::string err;
    if (!model.save(err)) hlog::error("launcher: settings not saved: {}", err);
    return r;
}

} // namespace hr::launcher
