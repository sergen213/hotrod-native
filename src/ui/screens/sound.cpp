// Sound 0x04 (screens/sound.md). The levels drive the mixer through services.applyAudio (Sound FX -> Sfx/Voice,
// "CD Audio" -> Music, audio.md §6).
#include <format>

#include "core/log.h"
#include "save/settings_cfg.h"
#include "ui/screens/screens.h"

namespace hr::ui {

namespace {

std::uint16_t g_sfx = 0, g_cd = 0; // g_SoundSfxLevel (0x48e614) / g_SoundCdLevel (0x48e616) working copies

class SoundScreen final : public Screen {
public:
    explicit SoundScreen(MenuSystem& m)
        : Screen(m, screen_id::Sound, "menu\\sound\\sound_background.jpg", "menu\\sound\\sound_hit.tga",
                 "menu\\sound\\sound_ref.tga")
    {
    }

    void enter() override // 00451fb0
    {
        load();
        for (int k = 0; k < 10; ++k) addStatic(std::format("menu\\sound\\sound_lbar{}.jpg", k + 1), 2 + k);
        addStatic("menu\\sound\\sound_check1_roll.jpg", 0x18);
        for (int k = 0; k < 10; ++k) addStatic(std::format("menu\\sound\\sound_rbar{}.jpg", k + 1), 0xe + k);
        addStatic("menu\\sound\\sound_check2_roll.jpg", 0x19);
        addRollover("menu\\display\\display_advanced_select.TGA", 0x1a, 0x28000000, 0, 0, true);
        addRollover("menu\\display\\display_advanced_select.TGA", 0x1b, 0x20000000, 0, 0, true);
        addRollover("menu\\sound\\sound_leftminus_roll.jpg", 0, 0xff000000);
        addRollover("menu\\sound\\sound_leftplus_roll.jpg", 1, 0xa8000000);
        addRollover("menu\\sound\\sound_rightminus_roll.jpg", 0xc, 0xa0000000);
        addRollover("menu\\sound\\sound_rightplus_roll.jpg", 0xd, 0x48000000);
        addRollover("menu\\sound\\sound_back_roll.jpg", 0x1c, 0x30000000);
        auto& o = menu_.options();
        g_sfx = static_cast<std::uint16_t>(o.get(opt::SoundLevel));
        g_cd = static_cast<std::uint16_t>(o.get(opt::CdLevel));
        if (!menu_.initialising()) apply();
    }

    void drawStatics() override // 004517a0
    {
        auto& o = menu_.options();
        for (std::uint32_t i = 0; i <= o.get(opt::CdLevel) && i < 10; ++i) drawElement(11 + static_cast<int>(i));
        for (std::uint32_t i = 0; i <= o.get(opt::SoundLevel) && i < 10; ++i) drawElement(static_cast<int>(i));
        if (o.get(opt::SoundOn) == 0) drawElement(10);
        if (o.get(opt::CdOn) == 0) drawElement(21);
        if (o.get(opt::MenuAmbienceOff) != 0) drawElement(22);
        if (o.get(opt::VoiceTipsOff) != 0) drawElement(23);
        Screen::drawStatics();
    }

    void click(std::uint32_t key) override // 00451a80
    {
        core::log::debug("value: 0x{:x}", key);
        if (genericClick(key)) return;
        auto& o = menu_.options();
        const int i = elementByKey(key);
        const int rid = i >= 0 ? elements()[static_cast<std::size_t>(i)].rid : -1;
        if (rid == 0x1a) {
            o.set(opt::MenuAmbienceOff, o.get(opt::MenuAmbienceOff) ? 0 : 1);
            menu_.setAmbienceVolume(o.get(opt::MenuAmbienceOff) == 0 ? 1.0f : 0.1f);
            return;
        }
        if (rid == 0x1b) {
            o.set(opt::VoiceTipsOff, o.get(opt::VoiceTipsOff) ? 0 : 1);
            return;
        }
        if (rid == 0x1c) {
            menu_.switchTo(screen_id::Options);
            return;
        }
        constexpr std::uint8_t kSfxBars[] = {0xf8, 0xf0, 0xe8, 0xe0, 0xd8, 0xd0, 0xc8, 0xc0, 0xb8, 0xb0};
        constexpr std::uint8_t kCdBars[] = {0x98, 0x90, 0x88, 0x80, 0x78, 0x70, 0x68, 0x60, 0x58, 0x50};
        const std::uint8_t k = static_cast<std::uint8_t>(key >> 24);
        for (std::uint16_t b = 0; b < 10; ++b) {
            if (k == kSfxBars[b]) g_sfx = b;
            if (k == kCdBars[b]) g_cd = b;
        }
        switch (k) {
        case 0xff: if (g_sfx != 0) --g_sfx; break;
        case 0xa8: if (++g_sfx > 9) g_sfx = 9; break;
        case 0xa0: if (g_cd != 0) --g_cd; break;
        case 0x48: if (++g_cd > 9) g_cd = 9; break;
        case 0x40:
            o.set(opt::SoundOn, o.get(opt::SoundOn) ? 0 : 1);
            if (o.get(opt::SoundOn)) o.set(opt::SoundLevel, g_sfx);
            break;
        case 0x38:
            o.set(opt::CdOn, o.get(opt::CdOn) ? 0 : 1);
            if (o.get(opt::CdOn)) o.set(opt::CdLevel, g_cd);
            break;
        default: break;
        }
        // While a channel is off only the working copy changes; it is committed when switched back on.
        if (o.get(opt::SoundOn) != 0 && g_sfx != o.get(opt::SoundLevel)) o.set(opt::SoundLevel, g_sfx);
        if (o.get(opt::CdOn) != 0 && g_cd != o.get(opt::CdLevel)) o.set(opt::CdLevel, g_cd);
        apply();
    }

    void update() override // 00438810
    {
        if (menu_.keyboard().consume(dik::Escape)) menu_.switchTo(screen_id::Options);
    }

private:
    void apply()
    {
        if (menu_.services().applyAudio) menu_.services().applyAudio();
    }
};

} // namespace

std::unique_ptr<Screen> makeSoundScreen(MenuSystem& m) { return std::make_unique<SoundScreen>(m); }

} // namespace hr::ui
