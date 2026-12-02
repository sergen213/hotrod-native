// Stats 0x05: career street-race result (docs/re/screens/stats.md). The race module applies the result to the career
// (Career::applyRaceResult) before switching here; this screen only derives what to show from the model.
#include <format>

#include "core/log.h"
#include "save/profile_manager.h"
#include "career_ui/hub_internal.h"

namespace hr::career_ui {

namespace {

class StatsScreen final : public Screen {
public:
    explicit StatsScreen(MenuSystem& m)
        : Screen(m, sid::Stats, "menu\\Stats\\stats_background.jpg", "menu\\Stats\\stats_hit.tga",
                 "menu\\Stats\\stats_ref.tga")
    {
    }

    void enter() override // 00452eb0
    {
        load();
        save_ = blown_ = false;
        kind_ = 0;
        addStatic("menu\\Stats\\stats_you_lost.jpg", 0);
        addStatic("menu\\Stats\\stats_you_won.jpg", 0);
        addStatic("menu\\Stats\\stats_you_won_unlock.jpg", 0);
        addStatic("menu\\Stats\\stats_blow_part.JPG", 6);
        addStatic("menu\\Stats\\stats_cargone.JPG", 6);
        addStatic("menu\\Stats\\stats_garage.jpg", 9);
        addPopup("menu\\profile\\profile_save.JPG", &save_, 1, 212, 194);
        addStatic("menu\\Stats\\stats_mainmenu.jpg", 9);
        addStatic("menu\\Stats\\stats_quickrace_popup.jpg", 6);
        addStatic("menu\\Stats\\stats_mainmenu_roll.jpg", 9);
        addRollover("menu\\stats\\stats_save_profile_roll.jpg", 0x0b, 0xf8000000);
        addRollover("menu\\Stats\\stats_race_roll.jpg", 7, 0xff000000);
        addRollover("menu\\Stats\\stats_return_roll.jpg", 0x0a, 0xfc000000);
        addRollover("menu\\Stats\\stats_garage_roll.jpg", 9, 0xf4000000);
        if (!menu_.initialising()) compute();
    }

    void drawStatics() override // 004525f0
    {
        if (kind_ == 4) drawElement(4);
        else if (blown_) drawElement(3);
        drawElement(5);
        if (kind_ == 1) drawElement(1);
        else if (kind_ == 2) drawElement(0);
        else if (kind_ == 3) drawElement(2);
        auto at = [&](int rid, const std::string& s) { print(2, static_cast<int>(ref(rid).x0), static_cast<int>(ref(rid).y0), s); };
        auto time = [](double t) { return t <= 0.0 ? std::string("DNF") : std::format("{:4.2f}", t); };
        at(1, time(you_));
        at(2, time(opp_));
        at(5, std::format("{:4.2f} mph", mph_));
        const int money = cash();
        if (kind_ == 4) at(3, "lost car");
        else if (collision_) at(3, std::format("${} Damage (Cur: ${})", delta_, money));
        else at(3, std::format("${} (Cur: ${})", delta_, money));
        if (auto* c = menu_.services().career) at(4, std::format("+{} (Cur: {})", rep_, c->profile().totalRespect(c->data())));
        if (kind_ != 4 && !blown_) at(8, std::format("{}", rematch_));
        Screen::drawStatics();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 00452be0
    {
        drawPopup();
        if (popupBlocking()) return;
        if (dead(key)) return;
        Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 00452d10
    {
        if (save_ || dead(key)) return;
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 7: rematch(); break;
        case 9: menu_.switchTo(sid::Garage); break;
        case 10: goBack(); break;
        case 11: save_ = true; break;
        default: break;
        }
    }

    void update() override // 00453040
    {
        const auto pr = popupInput();
        if (pr.answered) {
            auto& s = menu_.services();
            if (pr.yes && s.profiles && s.career && !s.profiles->saveCurrent(*s.career)) core::log::error("stats: save failed");
            return;
        }
        if (pr.index) return;
        auto& kb = menu_.keyboard();
        if (kb.consume(ui::dik::Escape) || kb.consume(ui::dik::Enter) || kb.consume(ui::dik::Space)) goBack();
    }

private:
    bool dead(std::uint32_t key) const
    {
        const auto k = key >> 24;
        return (blown_ || kind_ == 4) && (k == 0xff || k == 0xfc || k == 0xf8);
    }

    int cash() const
    {
        auto* c = menu_.services().career;
        return c ? c->profile().money : 0;
    }

    void compute() // 00453130 (result already applied by the model)
    {
        auto* c = menu_.services().career;
        const auto& h = hub();
        if (!c || h.racer < 0) return;
        game::RaceResult r;
#if HR_CAREER_UI_HAVE_RACE
        r = race::lastRace().result;
#endif
        you_ = r.playerET;
        opp_ = r.oppET;
        mph_ = r.topSpeed;
        const auto* car = c->profile().currentCar();
        blown_ = car && !c->raceable(*car);
        delta_ = c->lastStreetDelta();
        collision_ = r.outcome == game::Outcome::Collision;
        rep_ = 0;
        switch (r.outcome) {
        case game::Outcome::Win:
            kind_ = c->profile().respectMilestone > h.milestoneBefore ? 3 : 1;
            if (c->profile().racerWins[static_cast<std::size_t>(h.racer)] == 1) rep_ = 2; // first win vs this racer
            break;
        case game::Outcome::Collision: kind_ = 0; break;
        default: kind_ = h.pinkSlip ? 4 : 2; break; // R 2/5 (and 4/0, which post-race maps to 2)
        }
        rematch_ = c->stakeFor(h.racer);
    }

    void rematch() // rid 7
    {
        auto* c = menu_.services().career;
        auto& h = hub();
        if (!c || !h.racers) return;
        game::RacersScreen rs = *h.racers;
        rs.partBetSlot = -1; // g_PartBetActive (0x4a04f4) was cleared by the result: no part at stake on a rematch
        if (!startStreetRace(menu_, rs, h.racerSel, rematch_ > c->profile().money))
            core::log::warn("stats: rematch refused");
        // shortcut: Last Minute's return id (+0x3b0 = 5) belongs to the Last Minute screen; not set here.
    }

    void goBack() // 004530e0
    {
        hub().pinkSlip = false;
        menu_.switchTo(kind_ == 4 || blown_ ? sid::Garage : sid::Racers);
    }

    bool save_ = false, blown_ = false, collision_ = false; // +0x3a4, +0x3ac
    int kind_ = 0, delta_ = 0, rep_ = 0, rematch_ = 0;       // +0x3a8, +0x384, +0x388, +0x394
    double you_ = 17.0, opp_ = 17.0, mph_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeStats(MenuSystem& m) { return std::make_unique<StatsScreen>(m); }

} // namespace hr::career_ui
