// Display 0x03 (screens/display.md).
// Port: the resolution field lists 800x600, 1024x768 and the desktop's display modes (the original offered the four
// 16/32-bit 800x600/1024x768 modes); clicking the field itself cycles window mode and renderer. Changes go to
// settings.json; the restart popup's YES applies them by restarting the window/renderer instead of quitting.
#include <algorithm>
#include <format>

#include "core/log.h"
#include "core/settings.h"
#include "platform/platform.h"
#include "save/settings_cfg.h"
#include "ui/screens/screens.h"

namespace hr::ui {

namespace {

constexpr std::uint32_t kFieldKey = 0x01000000; // port hotspot over REF[13] (no grey this dark is used by HIT maps)

constexpr std::string_view kModes[] = {"windowed", "fullscreen", "borderless"};
constexpr std::string_view kModeShort[] = {"Win", "Full", "Bord"};
constexpr std::string_view kRenderers[] = {"auto", "vulkan", "opengl"};
constexpr std::string_view kRendererShort[] = {"Auto", "VK", "GL"};

template <std::size_t N> int indexOf(const std::string_view (&a)[N], std::string_view v)
{
    for (std::size_t i = 0; i < N; ++i)
        if (a[i] == v) return static_cast<int>(i);
    return 0;
}

class DisplayScreen final : public Screen {
public:
    explicit DisplayScreen(MenuSystem& m)
        : Screen(m, screen_id::Display, "menu\\display\\display_background.jpg", "menu\\display\\display_hit.tga",
                 "menu\\display\\display_ref.tga")
    {
    }

    void enter() override // 00439470
    {
        load();
        for (int k = 0; k < 10; ++k) addStatic(std::format("menu\\display\\display_gammabar{}.JPG", k + 1), k);
        addStatic("menu\\display\\display_advanced_options.jpg", 0x13);
        addPopup("menu\\display\\display_antialias_popup.jpg", &aaPopup_, 0, 0xd4, 0xc2);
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
        if (refs().size() > 13) {
            auto r = refs()[13];
            r.value = kFieldKey >> 8;
            addHit(r);
        }
        auto& o = menu_.options();
        o.define(opt::Resolution, o.get(opt::Resolution), 4);
        o.define(opt::DisplayDevice, o.get(opt::DisplayDevice), 1);
        aaPopup_ = restartPopup_ = changed_ = false;
        buildModes();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 00438c80
    {
        drawPopup();
        if (!popupBlocking() && key != 0xb8000000 && key != 0xb4000000) Screen::hover(key, dx, dy);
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
        if (!modes_.empty()) {
            const auto& s = *menu_.services().settings;
            const auto& m = modes_[static_cast<std::size_t>(res_)];
            const auto& f = ref(13);
            print(0, static_cast<int>(f.x0) + 0x28, static_cast<int>(f.y0) + 8,
                  std::format("  {}x{} {} {}", m.first, m.second, kModeShort[indexOf(kModes, s.display.mode)],
                              kRendererShort[indexOf(kRenderers, s.renderer.backend)]));
        }
        Screen::drawStatics();
    }

    void click(std::uint32_t key) override // 00438cc0
    {
        if (aaPopup_ || restartPopup_) return;
        if (genericClick(key)) return;
        auto& o = menu_.options();
        auto& s = *menu_.services().settings;
        const std::uint8_t k = static_cast<std::uint8_t>(key >> 24);
        if (k <= 0xf4 && k >= 0xd0 && (0xf4 - k) % 4 == 0) { // gamma bars f4..d0
            gamma_ = (0xf4 - k) / 4;
            return;
        }
        if (key == kFieldKey) {
            int mi = indexOf(kModes, s.display.mode), ri = indexOf(kRenderers, s.renderer.backend);
            if (++ri == 3) ri = 0, mi = (mi + 1) % 3;
            s.display.mode = kModes[mi];
            s.renderer.backend = kRenderers[ri];
            changed_ = true;
            return;
        }
        const int i = elementByKey(key);
        if (i < 0) return;
        switch (elements()[static_cast<std::size_t>(i)].rid) {
        case 10: if (gamma_ > 0) --gamma_; break;
        case 0xb: if (gamma_ <= 8) ++gamma_; break;
        case 0xc:
            if (res_ != 0) --res_;
            setResolution();
            break;
        case 0xe:
            res_ = (res_ + 1) % static_cast<int>(modes_.size());
            setResolution();
            break;
        case 0xf: o.set(opt::TextureDetail, 0); changed_ = true; break;
        case 0x10: o.set(opt::TextureDetail, 1); changed_ = true; break;
        case 0x11: o.set(opt::WorldDetail, 0); changed_ = true; break;
        case 0x12: o.set(opt::WorldDetail, 1); changed_ = true; break;
        case 0x14:
        case 0x15: {
            const int which = elements()[static_cast<std::size_t>(i)].rid == 0x14 ? opt::AntiAlias : opt::Blur;
            o.set(which, o.get(which) ? 0 : 1);
            if (o.get(opt::AntiAlias) == 0 && o.get(opt::Blur) != 0) {
                o.set(opt::AntiAlias, 1);
                aaPopup_ = true;
            }
            s.renderer.msaa = o.get(opt::AntiAlias) ? 4 : 1;
            changed_ = true;
            break;
        }
        case 0x16: back(); break;
        default: break;
        }
    }

    void update() override // 004393c0
    {
        const auto pr = popupInput();
        if (pr.index == 2 && pr.answered) {
            persist();
            if (pr.yes) { // original: PostMessageA(WM_CLOSE); the port restarts window + renderer instead
                std::string err;
                if (menu_.services().applyVideo && !menu_.services().applyVideo(err))
                    core::log::error("display: {}", err);
            }
            menu_.switchTo(screen_id::Options);
            return;
        }
        if (!pr.answered && menu_.keyboard().consume(dik::Escape)) back();
    }

private:
    void back() // 00439440
    {
        if (!changed_) {
            menu_.switchTo(screen_id::Options);
            return;
        }
        changed_ = false;
        restartPopup_ = true;
    }

    void persist()
    {
        menu_.saveSettings();
        menu_.saveOptions();
    }

    void buildModes()
    {
        const auto& s = *menu_.services().settings;
        modes_ = {{800, 600}, {1024, 768}};
        for (const auto& m : platform::displayModes(s.display.display))
            if (m.width >= 640 && m.height >= 480) modes_.emplace_back(m.width, m.height);
        modes_.emplace_back(s.display.width, s.display.height);
        std::ranges::sort(modes_, [](auto a, auto b) {
            return a.first * a.second != b.first * b.second ? a.first * a.second < b.first * b.second
                                                            : a.first < b.first;
        });
        modes_.erase(std::unique(modes_.begin(), modes_.end()), modes_.end());
        res_ = static_cast<int>(std::find(modes_.begin(), modes_.end(), std::pair{s.display.width, s.display.height}) -
                                modes_.begin());
    }

    void setResolution()
    {
        auto& s = *menu_.services().settings;
        const auto [w, h] = modes_[static_cast<std::size_t>(res_)];
        s.display.width = w;
        s.display.height = h;
        // Option 5 keeps the original index (2 = 800x600x32, 3 = 1024x768x32) when the mode is one of them.
        if (w == 800 && h == 600) menu_.options().set(opt::Resolution, 2);
        if (w == 1024 && h == 768) menu_.options().set(opt::Resolution, 3);
        changed_ = true;
    }

    int gamma_ = 4; // +0x384: ctor only, never saved
    int res_ = 0;   // +0x388
    bool aaPopup_ = false, restartPopup_ = false, changed_ = false;
    std::vector<std::pair<int, int>> modes_;
};

} // namespace

std::unique_ptr<Screen> makeDisplayScreen(MenuSystem& m) { return std::make_unique<DisplayScreen>(m); }

} // namespace hr::ui
