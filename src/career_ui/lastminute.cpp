// Last minute tweaks 0x0d (docs/re/screens/lastminute.md): tire pressure / fuel mixture / weight adjust sliders
// (car+0x78/+0x80/+0x88), Keep Tweaks, then the race prepared by the caller starts.
#include <algorithm>
#include <array>

#include "career_ui/garage_internal.h"
#include "race/race_mode.h"
#include "race/setup.h"

namespace hr::career_ui {

namespace {

namespace sid = ui::screen_id;

constexpr std::array<int, 3> kSliderRid = {1, 3, 5};
constexpr std::array<std::uint8_t, 3> kSliderKey = {0xfc, 0xec, 0xd8};
constexpr int kRed = 0, kGreen = 1, kKeep = 2, kGrey = 3, kVoice = 4;

class LastMinuteScreen final : public ui::Screen {
public:
    explicit LastMinuteScreen(ui::MenuSystem& m)
        : Screen(m, sid::LastMinute, "menu\\lastminute\\lastmin_background.jpg", "menu\\lastminute\\lastmin_hit.TGA",
                 "menu\\lastminute\\lastmin_ref.TGA")
    {
    }

    void enter() override // 0043ffb0
    {
        load();
        returnTo_ = sid::Racers;
        slider_ = -1;
        addStatic("menu\\lastminute\\lastmin_redslider.jpg", 1);
        addStatic("menu\\lastminute\\lastmin_greenslider.jpg", 1);
        addStatic("menu\\lastminute\\lastmin_keeptweaks.jpg", 2);
        addStatic("menu\\lastminute\\lastmin_greyout.jpg", 4);
        addStatic("menu\\generic\\voicetip.jpg", 0);
        addRollover("menu\\generic\\voicetip_roll.jpg", 0, 0xdc000000);
        addRollover("menu\\lastminute\\lastmin_back_roll.jpg", 6, 0xe4000000);
        addRollover("menu\\lastminute\\lastmin_race_roll.jpg", 7, 0xe0000000);
        if (menu_.initialising()) return;
        auto* c = career();
        auto* car = c ? c->profile().currentCar() : nullptr;
        if (!car || !c->raceable(*car)) {
            menu_.switchTo(sid::Garage);
            return;
        }
        const auto& d = c->data();
        const int slot = d.findSlot("CHASSIS_06");
        const int k = slot >= 0 ? car->findSlotPart(d, slot) : -1;
        shocks_ = k >= 0 && car->parts[static_cast<std::size_t>(k)].idStr() == "C_Shocks_02";
        if (car->keepTweaks) {
            v_ = {car->tweak[0], car->tweak[1], shocks_ ? car->tweak[2] : 0.0};
        } else {
            v_ = {0.0, 0.5, 0.0};
        }
        if (menu_.claimVoiceTip(13)) { // g_VoiceTipPlayed_LastMinute (0x4a0dc0)
            menu_.playSound(gsnd::LastMinuteTip);
        }
    }

    void drawStatics() override // 0043f800
    {
        const auto* car = currentCar();
        if (car && car->keepTweaks) drawAt(kKeep, 2);
        drawAt(kVoice, 0);
        for (int i = 0; i < 2; ++i) drawKnob(i);
        if (!shocks_) drawAt(kGrey, 4);
        else drawKnob(2);
        Screen::drawStatics();
    }

    void frame(std::uint32_t key) override // 0043faa0
    {
        if (slider_ < 0 && menu_.leftHeld())
            for (int i = 0; i < 3; ++i)
                if (key >> 24 == kSliderKey[static_cast<std::size_t>(i)] && (i < 2 || shocks_)) {
                    const auto& r = ref(kSliderRid[static_cast<std::size_t>(i)]);
                    slider_ = i;
                    v_[static_cast<std::size_t>(i)] =
                        static_cast<double>(menu_.mouseX() - static_cast<int>(r.x0)) / static_cast<double>(r.x1 - r.x0);
                    menu_.setCursorHidden(true);
                    menu_.setCursorFrozen(true);
                }
        if (slider_ >= 0) {
            auto& v = v_[static_cast<std::size_t>(slider_)];
            v = std::clamp(v + menu_.mouseDX() * 0.005, 0.0, 1.0);
        }
        if (!menu_.leftHeld() && slider_ >= 0) {
            slider_ = -1;
            menu_.setCursorFrozen(false);
            menu_.setCursorHidden(false);
        }
    }

    void click(std::uint32_t key) override // 0043fd90
    {
        if (key >> 24 == 0xf4 && (key & 0xffffff) == 0) {
            if (auto* car = currentCar()) car->keepTweaks = car->keepTweaks ? 0 : 1;
            return;
        }
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 0: menu_.playSound(gsnd::LastMinuteTip); break;
        case 6: back(); break;
        case 7: race(); break;
        default: break;
        }
    }

    void update() override // 00440200
    {
        auto& kb = menu_.keyboard();
        if (kb.consume(ui::dik::Escape)) back();
        else if (kb.consume(ui::dik::Enter)) race();
    }

private:
    game::Career* career() { return menu_.services().career; }
    game::Car* currentCar()
    {
        auto* c = career();
        return c ? c->profile().currentCar() : nullptr;
    }
    void drawAt(int element, int rid) { drawElementAt(element, static_cast<int>(ref(rid).x0), static_cast<int>(ref(rid).y0)); }
    void drawKnob(int i)
    {
        const auto& r = ref(kSliderRid[static_cast<std::size_t>(i)]);
        const int x = static_cast<int>(r.x0) + static_cast<int>(static_cast<double>(r.x1 - r.x0) * v_[static_cast<std::size_t>(i)]);
        drawElementAt(slider_ == i ? kGreen : kRed, x, static_cast<int>(r.y0));
        if (slider_ == i) menu_.moveCursor(x, static_cast<int>(r.y0));
    }

    void back() // 00440240
    {
        menu_.stopSound(gsnd::LastMinuteTip);
        // Enter writes +0x3b0 = 0x0b; only the dragstrip pokes 0x0e after its switch (dragstrip.md rid 13), i.e.
        // exactly when a drag stage is pending.
        int to = returnTo_;
        if (auto p = race::takePendingRace()) {
            if (p->type == game::RaceType::DragQualify || p->type == game::RaceType::DragStage) to = sid::Dragstrip;
            race::setPendingRace(std::move(*p));
        }
        menu_.switchTo(to == 5 ? sid::Racers : to);
    }

    void race() // 00440280
    {
        menu_.stopSound(gsnd::LastMinuteTip);
        auto* c = career();
        auto* car = currentCar();
        if (!c || !car) return;
        for (std::size_t i = 0; i < 3; ++i) car->tweak[i] = v_[i];
        auto p = race::takePendingRace();
        if (!p) return; // the caller prepares the race (garage test track, racers, dragstrip)
        p->player = race::carSpec(*c, *car); // Car_BuildRaceCarRecord (0x408b20) with the new tweaks
        // Career_AdvanceClock (0x4628c0)(career, 2) unless a drag event; street races already got their 2 h in Career::startStreetRace.
        if (p->type == game::RaceType::TestTrack) c->advanceTime(2);
        race::setPendingRace(std::move(*p));
        menu_.requestRace();
    }

    std::array<double, 3> v_{0.0, 0.5, 0.0}; // +0x398 / +0x3a0 / +0x3a8
    bool shocks_ = false;                    // +0x390
    int slider_ = -1;
    int returnTo_ = sid::Racers;             // +0x3b0
};

} // namespace

std::unique_ptr<ui::Screen> makeLastMinute(ui::MenuSystem& m) { return std::make_unique<LastMinuteScreen>(m); }

} // namespace hr::career_ui
