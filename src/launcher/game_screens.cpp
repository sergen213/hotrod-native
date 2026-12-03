#include "launcher/game_screens.h"

#include <array>
#include <format>
#include <optional>
#include <span>

#include "core/image.h"
#include "core/log.h"
#include "core/vfs.h"
#include "core/settings.h"
#include "launcher/model.h"
#include "platform/platform.h"
#include "save/settings_cfg.h"
#include "ui/menu.h"
#include "ui/registry.h"
#include "ui/text.h"

namespace hr::launcher {

namespace {

using ui::Screen;
namespace opt = ui::opt;
namespace dik = ui::dik;

constexpr glm::vec4 kWhite{1, 1, 1, 1}, kShadow{0, 0, 0, 0.8f};
constexpr glm::vec4 kRed{237 / 255.0f, 28 / 255.0f, 34 / 255.0f, 1}; // the Back button's red (display_back_roll.jpg)
constexpr const char* kBackground = "menu\\display\\display_background.jpg";

// Shared by both pages: the launcher model on the running game's settings/options, live apply, native-look text.
class SettingsScreen : public Screen {
protected:
    using Screen::Screen;

    Model& model()
    {
        if (!model_) {
            auto& s = menu_.services();
            model_.emplace(*s.settings, Paths{s.settingsPath, s.saveDir, s.inputConfigPath}, *s.options);
        }
        return *model_;
    }
    // Facts of the running renderer/display: anisotropy choices up to the device maximum, display modes.
    void refreshDevice()
    {
        auto& m = model();
        if (const auto* r = menu_.painter().renderer())
            m.setDeviceInfo(std::string(render::backendName(r->backend())), r->capabilities().deviceName,
                            r->capabilities().maxAnisotropy);
        std::vector<std::pair<int, int>> modes = {{800, 600}, {1024, 768}};
        for (const auto& d : platform::displayModes(m.settings().display.display))
            if (d.width >= 640 && d.height >= 480) modes.emplace_back(d.width, d.height);
        m.setResolutions(std::move(modes));
    }
    // Model change (persisted by the model) -> applied live after this frame.
    void change(Field f, std::string_view id) { applyIf(model().set(f, id), f); }
    void cycle(Field f, int dir) { applyIf(model().cycle(f, dir), f); }
    void applyIf(bool changed, Field f)
    {
        if (!changed) return;
        if (f == Field::Msaa) syncAntiAlias();
        if (f == Field::Resolution) syncResolutionOption();
        std::string err;
        if (menu_.services().applyVideo && !menu_.services().applyVideo(err)) core::log::error("video: {}", err);
    }
    // Option 0xb (Display's anti-alias box) mirrors renderer.msaa; blur (0xc) needs it (display.md §4).
    void syncAntiAlias()
    {
        auto& o = menu_.options();
        o.set(opt::AntiAlias, model().settings().renderer.msaa > 1 ? 1 : 0);
        if (!o.get(opt::AntiAlias)) o.set(opt::Blur, 0);
        menu_.saveOptions();
    }
    // Option 5 keeps the original index (2 = 800x600x32, 3 = 1024x768x32) when the mode is one of them.
    void syncResolutionOption()
    {
        const auto& d = model().settings().display;
        if (d.width == 800 && d.height == 600) menu_.options().set(opt::Resolution, 2);
        if (d.width == 1024 && d.height == 768) menu_.options().set(opt::Resolution, 3);
        menu_.saveOptions();
    }
    // The menu font (menu/Font/HotRod01) at the sizes of the art's own lettering: button text like "Back", notes like
    // the resolution note. Loaded once per screen.
    const ui::MenuFont& big() { return sized(big_, 0.95); }
    const ui::MenuFont& note() { return sized(note_, 0.42); }
    const ui::MenuFont& sized(ui::MenuFont& f, double scale)
    {
        std::string err;
        if (!f.loaded() && menu_.services().vfs && !f.load(*menu_.services().vfs, scale, err)) core::log::error("ui: font: {}", err);
        return f;
    }
    void text(const ui::MenuFont& f, int x, int y, std::string_view t, glm::vec4 c)
    {
        menu_.noteText(t);
        f.draw(menu_.painter(), t, x, y, c);
    }
    // White italic lettering with the drop shadow of the art's own labels.
    void label(const ui::MenuFont& f, int x, int y, std::string_view t)
    {
        text(f, x + 2, y + 2, t, kShadow);
        text(f, x, y, t, kWhite);
    }
    void labelCentred(const ui::MenuFont& f, int cx, int y, std::string_view t) { label(f, cx - f.width(t) / 2, y, t); }
    // Keyboard-only play: the arrows (and a pad's stick/d-pad) move the menu pointer like everywhere in the menus;
    // Enter clicks what it points at (a pad's A already does, input.md §4).
    void enterClicks()
    {
        if (menu_.keyboard().consume(dik::Enter) || menu_.keyboard().consume(dik::KpEnter)) menu_.injectClick();
    }
    // Hover sound for port hotspots (the framework plays it for registered elements only).
    void hoverSound(std::uint32_t key)
    {
        if (key != lastHover_ && key != 0) menu_.playSound(3); // MouseOver.WAV
        lastHover_ = key;
    }
    // A red button like the art's Back: shadowed text when idle, flat white text under the cursor.
    void button(const formats::menumap::Rect& r, std::string_view text, bool hot)
    {
        auto& p = menu_.painter();
        const float x = static_cast<float>(r.x0), y = static_cast<float>(r.y0), w = static_cast<float>(r.width()),
                    h = static_cast<float>(r.height());
        p.fill(x + 4, y + 4, w, h, {0, 0, 0, 0.55f});
        p.fill(x, y, w, h, kRed);
        const auto& f = big();
        const int tx = static_cast<int>(r.x0) + (static_cast<int>(r.width()) - f.width(text)) / 2, ty = static_cast<int>(r.y0) + 9;
        if (hot) this->text(f, tx, ty, text, kWhite);
        else label(f, tx, ty, text);
    }
    static constexpr formats::menumap::Rect rect(int x0, int y0, int x1, int y1, std::uint32_t key)
    {
        return {static_cast<std::uint32_t>(x0), static_cast<std::uint32_t>(y0), static_cast<std::uint32_t>(x1),
                static_cast<std::uint32_t>(y1), key >> 8};
    }

    std::optional<Model> model_;
    ui::MenuFont big_, note_;
};

// Display 0x03 (screens/display.md). Port changes: resolutions are the display's modes; every change applies at once
// (the restart popup and the "next time you start the game" note are gone); MORE opens the Video page.
class DisplayScreen final : public SettingsScreen {
public:
    explicit DisplayScreen(ui::MenuSystem& m)
        : SettingsScreen(m, ui::screen_id::Display, kBackground, "menu\\display\\display_hit.tga",
                         "menu\\display\\display_ref.tga")
    {
    }

    void enter() override // 00439470
    {
        load();
        for (int k = 0; k < 10; ++k) addStatic(std::format("menu\\display\\display_gammabar{}.JPG", k + 1), k);
        addStatic("menu\\display\\display_advanced_options.jpg", 0x13);
        addPopup("menu\\display\\display_antialias_popup.jpg", &aaPopup_, 0, 0xd4, 0xc2);
        // Element 12 stays registered (indices as in display.md) but is never shown: nothing needs a restart.
        addPopup("menu\\display\\display_restart_popup.jpg", &restartPopup_, 1, 0xd4, 0xc2);
        addRollover("menu\\display\\display_lt_res_arrow_roll.jpg", 0xc, 0xff000000);
        addRollover("menu\\display\\display_rt_res_arrow_roll.jpg", 0xe, 0xfc000000);
        addRollover("menu\\display\\display_lt_gamma_arrow_roll.jpg", 10, 0xf8000000);
        addRollover("menu\\display\\display_rt_gamma_arrow_roll.jpg", 0xb, 0xcc000000);
        addRollover("menu\\display\\display_worlddetail_low_roll.jpg", 0x11, 0xc8000000);
        addRollover("menu\\display\\display_worlddetail_high_roll.jpg", 0x12, 0xc4000000);
        addRollover("menu\\display\\display_texturedetail_low_roll.jpg", 0xf, 0xc0000000);
        addRollover("menu\\display\\display_texturedetail_high_roll.jpg", 0x10, 0xbc000000);
        addRollover("menu\\display\\display_advanced_select.TGA", 0x14, 0xb8000000, 0, 0, true);
        addRollover("menu\\display\\display_advanced_select.TGA", 0x15, 0xb4000000, 0, 0, true);
        addRollover("menu\\display\\display_back_roll.jpg", 0x16, 0xb0000000);
        addHit(kMore);
        auto& o = menu_.options();
        o.define(opt::Resolution, o.get(opt::Resolution), 4);
        o.define(opt::DisplayDevice, o.get(opt::DisplayDevice), 1);
        aaPopup_ = restartPopup_ = false;
        refreshDevice();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 00438c80
    {
        button(kMore, "More", key == kMoreKey && !aaPopup_);
        drawPopup();
        if (popupBlocking()) return;
        if (key == kMoreKey) hoverSound(key);
        else if (key != 0xb8000000 && key != 0xb4000000) Screen::hover(key, dx, dy);
    }

    void drawStatics() override // 00438910
    {
        auto& o = menu_.options();
        for (int i = 0; i <= gamma_ && i < 10; ++i) drawElement(i);
        drawElement(10);
        drawElement(o.get(opt::WorldDetail) == 0 ? 17 : 18);
        drawElement(o.get(opt::TextureDetail) == 0 ? 19 : 20);
        if (o.get(opt::AntiAlias)) drawElement(21);
        if (o.get(opt::Blur)) drawElement(22);
        menu_.setGamma(static_cast<float>(gamma_ + 1) * 0.1f + 0.5f);
        const auto& d = model().settings().display;
        const auto& f = ref(13);
        print(0, static_cast<int>(f.x0) + 0x28, static_cast<int>(f.y0) + 8, std::format("  {}x{}", d.width, d.height));
        // The art's note ("Resolution switches will take place the next time you start the game") is no longer
        // true: covered with the clean car body just below it, and replaced.
        if (const auto* t = notePlate()) menu_.painter().draw(t, kPlateX, kPlateY, false);
        labelCentred(note(), 202, 278, "Changes apply at once.");
        Screen::drawStatics();
    }

    void click(std::uint32_t key) override // 00438cc0
    {
        if (aaPopup_) return;
        if (genericClick(key)) return;
        if (key == kMoreKey) return menu_.switchTo(ui::screen_id::Video);
        auto& o = menu_.options();
        const std::uint8_t k = static_cast<std::uint8_t>(key >> 24);
        if (k <= 0xf4 && k >= 0xd0 && (0xf4 - k) % 4 == 0) { // gamma bars f4..d0
            gamma_ = (0xf4 - k) / 4;
            return;
        }
        const int i = elementByKey(key);
        if (i < 0) return;
        switch (elements()[static_cast<std::size_t>(i)].rid) {
        case 10: if (gamma_ > 0) --gamma_; break;
        case 0xb: if (gamma_ <= 8) ++gamma_; break;
        case 0xc: cycle(Field::Resolution, -1); break;
        case 0xe: cycle(Field::Resolution, 1); break;
        case 0xf: change(Field::TextureDetail, "low"); break;
        case 0x10: change(Field::TextureDetail, "high"); break;
        case 0x11: o.set(opt::WorldDetail, 0); menu_.saveOptions(); break;
        case 0x12: o.set(opt::WorldDetail, 1); menu_.saveOptions(); break;
        case 0x14:
        case 0x15: {
            const int which = elements()[static_cast<std::size_t>(i)].rid == 0x14 ? opt::AntiAlias : opt::Blur;
            o.set(which, o.get(which) ? 0 : 1);
            if (o.get(opt::AntiAlias) == 0 && o.get(opt::Blur) != 0) {
                o.set(opt::AntiAlias, 1);
                aaPopup_ = true;
            }
            change(Field::Msaa, o.get(opt::AntiAlias) ? "4" : "1"); // the box: 4x on, off (Video page: any count)
            menu_.saveOptions();
            break;
        }
        case 0x16: menu_.switchTo(ui::screen_id::Options); break; // Display_OnBack (0x439440): nothing to restart
        default: break;
        }
    }

    void update() override // 004393c0
    {
        const auto pr = popupInput();
        if (pr.answered || aaPopup_) return;
        if (menu_.keyboard().consume(dik::Escape)) return menu_.switchTo(ui::screen_id::Options);
        enterClicks();
    }

private:
    // Clean plate for the art's note: each column blends the car body just above and below it.
    static constexpr int kPlateX = 38, kPlateY = 266, kPlateW = 336, kPlateH = 46;
    const ui::Texture* notePlate()
    {
        auto& p = menu_.painter();
        if (!plate_ && !plateFailed_) {
            std::string err;
            const auto bytes = menu_.services().vfs ? menu_.services().vfs->read(kBackground) : std::nullopt;
            const auto bg = bytes ? core::decodeImage(*bytes, kBackground, err) : std::nullopt;
            plateFailed_ = !bg || bg->width < kPlateX + kPlateW || bg->height < kPlateY + kPlateH + 2;
            if (plateFailed_) return nullptr;
            core::Image img{kPlateW, kPlateH, std::vector<std::uint8_t>(kPlateW * kPlateH * 4)};
            const auto px = [&](int x, int y, int k) { return bg->rgba[(static_cast<std::size_t>(y) * bg->width + x) * 4 + k]; };
            for (int x = 0; x < kPlateW; ++x)
                for (int y = 0; y < kPlateH; ++y)
                    for (int k = 0; k < 4; ++k) {
                        const float t = static_cast<float>(y + 1) / (kPlateH + 1);
                        const float a = px(kPlateX + x, kPlateY - 1, k), b = px(kPlateX + x, kPlateY + kPlateH, k);
                        img.rgba[(static_cast<std::size_t>(y) * kPlateW + x) * 4 + k] = static_cast<std::uint8_t>(a + (b - a) * t);
                    }
            plate_ = std::move(img);
        }
        return plate_ ? p.texture("port_display_note_plate", *plate_) : nullptr;
    }

    std::optional<core::Image> plate_;
    bool plateFailed_ = false;
    static constexpr std::uint32_t kMoreKey = 0x02000000; // port hotspot (no grey this dark is used by HIT maps)
    static constexpr formats::menumap::Rect kMore = rect(678, 504, 783, 557, kMoreKey); // mirrors Back (17,504)-(112,557)
    int gamma_ = 4; // +0x384: ctor only, never saved
    bool aaPopup_ = false, restartPopup_ = false;
};

// Port pages Video 0x40 (every graphics setting of the launcher) and Lighting 0x41 (its More: shadows, time of day):
// two columns of the Display screen's own resolution selector (arrows + field cut from its art), labels in the menu
// font. Back/Esc -> the previous page; More (Video only) -> Lighting.
class VideoScreen final : public SettingsScreen {
public:
    VideoScreen(ui::MenuSystem& m, int id, std::span<const Field> fields, int back, int more)
        : SettingsScreen(m, id, kBackground, {}, "menu\\display\\display_ref.tga"), fields_(fields), back_(back), more_(more)
    {
    }

    static constexpr std::array<Field, 12> kVideo = {
        Field::Renderer,   Field::Resolution,  Field::WindowMode, Field::Vsync,     Field::FpsLimit,         Field::Msaa,
        Field::Anisotropy, Field::FogDistance, Field::HudLayout,  Field::UiFilter, Field::PauseOnFocusLoss, Field::ConfineMouse,
    };
    static constexpr std::array<Field, 2> kLighting = {Field::Shadows, Field::TimeOfDay};

    void enter() override
    {
        load();
        refreshDevice();
        for (std::size_t i = 0; i < fields_.size(); ++i) {
            const auto [x, y] = cell(i);
            addHit(rect(x, y, x + kArrowW - 1, y + kH - 1, hot(i, 0)));
            addHit(rect(x + kFieldX, y, x + kFieldX + kFieldW - 1, y + kH - 1, hot(i, 2)));
            addHit(rect(x + kRightX, y, x + kRightX + kArrowW - 1, y + kH - 1, hot(i, 1)));
        }
        addHit(rect(17, 504, 112, 557, kBackKey)); // the art's Back button
        if (more_ >= 0) addHit(kMore);
    }

    void drawStatics() override
    {
        auto& p = menu_.painter();
        const auto* bg = p.texture(kBackground);
        // The Display art's own controls and labels go under an opaque panel in the car body's navy, trimmed top and
        // bottom with the art's chrome-and-gold bar (rows 2..31) like the screen edges.
        p.fill(20, 182, 760, 312, {0.035f, 0.04f, 0.09f, 1.0f});
        p.drawRegion(bg, 320, 2, 460, 30, 20, 176, false, 760, 8); // right of the logo: uniform bar
        p.drawRegion(bg, 320, 2, 460, 30, 20, 492, false, 760, 8);
        auto& m = model();
        for (std::size_t i = 0; i < fields_.size(); ++i) {
            const auto [x, y] = cell(i);
            labelCentred(menu_.font(0), x + kFieldX + kFieldW / 2, y - 18, m.label(fields_[i]));
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            p.drawRegion(bg, 37, 228, 47, 35, fx, fy, false, kArrowW, kH);
            p.drawRegion(bg, 88, 228, 227, 35, fx + kFieldX, fy, false, kFieldW, kH);
            p.drawRegion(bg, 318, 228, 47, 35, fx + kRightX, fy, false, kArrowW, kH);
            const std::string v = m.valueLabel(fields_[i]);
            print(0, x + kFieldX + (kFieldW - textWidth(0, v)) / 2, y + 6, v);
        }
        if (const auto* r = p.renderer()) { // what runs now (a backend that cannot start falls back to the other)
            std::string dev = r->capabilities().deviceName;
            if (const auto k = dev.find(" ("); k != std::string::npos) dev.resize(k);
            labelCentred(note(), 400, 522, std::format("{} - {}", r->backend() == render::Backend::Vulkan ? "Vulkan" : "OpenGL", dev));
        }
    }

    void hover(std::uint32_t key, int, int) override
    {
        hoverSound(key);
        if (more_ >= 0) button(kMore, "More", key == kMoreKey);
        if (key == kBackKey) drawImage("menu\\display\\display_back_roll.jpg", 17, 504, false);
        for (std::size_t i = 0; i < fields_.size(); ++i) {
            const auto [x, y] = cell(i);
            auto& p = menu_.painter();
            if (key == hot(i, 0))
                p.drawScaled(p.texture("menu\\display\\display_lt_res_arrow_roll.jpg"), static_cast<float>(x), static_cast<float>(y), kArrowW, kH, false);
            if (key == hot(i, 1))
                p.drawScaled(p.texture("menu\\display\\display_rt_res_arrow_roll.jpg"), static_cast<float>(x + kRightX), static_cast<float>(y), kArrowW, kH, false);
        }
    }

    void click(std::uint32_t k) override
    {
        if (k == kBackKey) return menu_.switchTo(back_);
        if (more_ >= 0 && k == kMoreKey) return menu_.switchTo(more_);
        for (std::size_t i = 0; i < fields_.size(); ++i)
            for (int part = 0; part < 3; ++part)
                if (k == hot(i, part)) return cycle(fields_[i], part == 0 ? -1 : 1);
    }

    void update() override
    {
        if (menu_.keyboard().consume(dik::Escape)) return menu_.switchTo(back_);
        enterClicks();
    }

private:
    // The Display art's resolution selector (REF 0xc/13/0xe: arrows 47x35, field 227x35) at 6/7 size.
    static constexpr int kArrowW = 40, kFieldW = 195, kH = 30, kFieldX = 43, kRightX = 241;
    static constexpr std::uint32_t kBackKey = 0x08000000;
    static constexpr std::uint32_t kMoreKey = 0x02000000; // as the Display screen's More
    static constexpr formats::menumap::Rect kMore = rect(678, 504, 783, 557, kMoreKey);
    std::span<const Field> fields_;
    int back_, more_;
    static std::pair<int, int> cell(std::size_t i) { return {i < 6 ? 68 : 451, 202 + static_cast<int>(i % 6) * 50}; }
    // Port hotspot keys: grey levels 0x10.. (left arrow, right arrow, field of row i).
    static constexpr std::uint32_t hot(std::size_t i, int part) { return static_cast<std::uint32_t>(0x10 + 3 * i + part) << 24; }
};

} // namespace

void registerGameScreens()
{
    ui::registerScreen(ui::screen_id::Display, [](ui::MenuSystem& m) { return std::make_unique<DisplayScreen>(m); });
    ui::registerScreen(ui::screen_id::Video, [](ui::MenuSystem& m) {
        return std::make_unique<VideoScreen>(m, ui::screen_id::Video, VideoScreen::kVideo, ui::screen_id::Display,
                                             ui::screen_id::Lighting);
    });
    ui::registerScreen(ui::screen_id::Lighting, [](ui::MenuSystem& m) {
        return std::make_unique<VideoScreen>(m, ui::screen_id::Lighting, VideoScreen::kLighting, ui::screen_id::Video, -1);
    });
}

} // namespace hr::launcher
