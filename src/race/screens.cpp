// Race result / event screens: Quick stats 0x06 (screens/quickstats.md) and Dragstrip 0x0e (screens/dragstrip.md).
#include <format>

#include "core/log.h"
#include "game/career.h"
#include "race/race_mode.h"
#include "ui/keyboard.h"
#include "ui/registry.h"

namespace hr::race {

namespace {

using ui::screen_id::Dragstrip;
using ui::screen_id::QuickStats;

// 0x06
class QuickStatsScreen final : public ui::Screen {
public:
    explicit QuickStatsScreen(ui::MenuSystem& m)
        : Screen(m, QuickStats, "menu\\quick stats\\quickstats_background.jpg", "menu\\quick stats\\quickstats_hit.tga",
                 "menu\\quick stats\\quickstats_ref.tga")
    {
    }
    void enter() override // 00453a40
    {
        load();
        addStatic("menu\\Stats\\stats_you_lost.jpg", 0);
        addStatic("menu\\Stats\\stats_you_won.jpg", 0);
        addRollover("menu\\quick stats\\quickstats_raceagain_roll.jpg", 6, 0xff000000);
        addRollover("menu\\quick stats\\quickstats_gotomenu_roll.jpg", 7, 0xfc000000);
        const LastRace& l = lastRace(); // 00453b30
        you_ = l.valid ? l.result.playerET : 17.0f;
        opp_ = l.valid ? l.result.oppET : 17.0f;
        won_ = l.valid && l.state == 1;
    }
    void drawStatics() override // 00453750
    {
        drawElement(won_ ? 1 : 0);
        auto time = [](float t) { return t <= 0.0f ? std::string("DNF") : std::format("{:4.2f}", t); };
        auto at = [&](int rid, const std::string& s) {
            print(2, static_cast<int>(ref(rid).x0), static_cast<int>(ref(rid).y0), s);
        };
        at(1, time(you_));
        at(2, time(opp_));
        at(5, std::format("{:4.2f} mph", lastRace().result.topSpeed));
    }
    void click(std::uint32_t key) override // 004539c0
    {
        const int i = elementByKey(key);
        if (i < 0) return;
        const int rid = elements()[static_cast<std::size_t>(i)].rid;
        if (rid == 6) {
            auto& s = menu_.services();
            if (s.quickRace && s.quickRace()) menu_.requestRace();
        } else if (rid == 7) {
            menu_.switchTo(ui::screen_id::Main);
        }
    }
    void update() override // 00453ad0
    {
        auto& kb = menu_.keyboard();
        if (kb.consume(ui::dik::Escape) || kb.consume(ui::dik::Enter) || kb.consume(ui::dik::Space))
            menu_.switchTo(ui::screen_id::Main);
    }

private:
    float you_ = 17.0f, opp_ = 17.0f;
    bool won_ = false;
};

// 0x0e
class DragstripScreen final : public ui::Screen {
public:
    explicit DragstripScreen(ui::MenuSystem& m)
        : Screen(m, Dragstrip, "menu\\dragstrip\\dragstrip_background.jpg", "menu\\dragstrip\\dragstrip_hit.tga",
                 "menu\\dragstrip\\dragstrip_ref.tga")
    {
    }
    void enter() override // 0043a550
    {
        load();
        const std::string d = "menu\\dragstrip\\";
        addStatic(d + "dragstrip_lastminute.JPG", 13);
        addStatic(d + "dragstrip_raceback.JPG", 14);
        addStatic(d + "dragstrip_garageback.JPG", 16);
        addStatic(d + "dragstrip_finalstanding.JPG", 5);
        for (const char* s : {"nextup", "upcoming", "win", "loss"}) addStatic(d + "dragstrip_msg_" + s + ".JPG", 0);
        addStatic(d + "dragstrip_msg_qualified.JPG", 3);
        addStatic(d + "dragstrip_msg_disqualified.JPG", 3);
        for (const char* s : {"firstplace", "secondplace", "thirdplace", "fourthplace", "fifthplace", "lastplace"})
            addStatic(d + "dragstrip_msg_" + s + ".JPG", 17);
        for (const char* s : {"dq", "first", "second", "third", "fourth", "fifth", "sixth"})
            addStatic(d + "dragstrip_number_" + s + ".JPG", 10);
        for (int i = 0; i < 14; ++i) addStatic(std::format("{}dragstrip_event_{:02d}.JPG", d, i), 0);
        addRollover(d + "dragstrip_lastminute_roll.jpg", 13, 0xff000000);
        addRollover(d + "dragstrip_raceback_roll.jpg", 14, 0xfc000000);
        addRollover(d + "dragstrip_garageback_roll.jpg", 16, 0xf8000000);
        winnings_ = 0;
        event_ = -1;
        auto* c = menu_.services().career;
        if (!c) return;
        event_ = c->eventIndexForWeek(game::calendarOf(c->profile().hours).week);
        if (event_ < 0 && !menu_.initialising()) core::log::error("dragstrip: no event this week");
        // Every enter at stage 4 shows the prize (paid once by Career::finishDrag when leaving).
        if (c->dragDone() && event_ >= 0 && c->dragPlace() > 0)
            winnings_ = game::eventTable(static_cast<int>(event().bracket), c->dragPlace());
    }
    void hover(std::uint32_t key, int dx, int dy) override // 0043a1c0
    {
        if (ignored(key)) key = 0;
        Screen::hover(key, dx, dy);
    }
    void drawStatics() override // 004397c0
    {
        auto* c = menu_.services().career;
        if (!c || event_ < 0) return Screen::drawStatics();
        const game::Event& ev = event();
        auto at = [&](int idx, int rid) {
            drawElementAt(idx, static_cast<int>(ref(rid).x0), static_cast<int>(ref(rid).y0));
        };
        auto text = [&](int rid, std::string_view s, int off) {
            print(0, static_cast<int>(ref(rid).x0) + off, static_cast<int>(ref(rid).y0) + off, s);
        };
        at(23 + std::min<int>(ev.title, 13), 0);
        static constexpr const char* kClass[4] = {"20-22 sec.", "15-20 sec.", "12-15 sec.", "sub 12 sec."};
        if (ev.bracket < 4) text(1, kClass[ev.bracket], 4);
        const int stage = c->dragStage();
        text(2, stage == 0 ? std::string("Qualify") : stage >= 4 ? std::string("Done") : std::format("Stage {}", stage), 4);
        const auto& won = c->dragWon();
        const bool qualified = won[0] != 0;
        if (stage != 0) at(qualified ? 8 : 9, 3);
        static constexpr int kStatus[4] = {3, 6, 8, 11};
        if (stage < 4) {
            at(4, kStatus[stage]);
            for (int s = stage + 1; s < 4; ++s) at(5, kStatus[s]);
        }
        if (qualified) {
            if (stage >= 4) at(won[3] ? 6 : 7, 11);
            if (stage >= 3) at(won[2] ? 6 : 7, 8);
            if (stage >= 2) at(won[1] ? 6 : 7, 6);
        }
        static constexpr int kTime[4] = {4, 7, 9, 12};
        const auto& times = c->dragTimes();
        for (int i = 0; i < std::min(stage, 4) && times[static_cast<std::size_t>(i)] != 0.0; ++i)
            if (!qualified) text(kTime[i], std::format("{:4.2f}", times[static_cast<std::size_t>(i)]), 4);
        text(15, std::format("${}", winnings_), 0);
        if (stage >= 4) {
            drawElement(2);
        } else {
            drawElement(0);
            drawElement(1);
        }
        const int p = c->dragPlace();
        if (stage >= 4) at(p < 1 ? 15 : p + 9, 17);
        at(p < 0 ? 16 : p + 16, 10);
        Screen::drawStatics();
    }
    void click(std::uint32_t key) override // 0043a200
    {
        auto* c = menu_.services().career;
        const int i = elementByKey(key);
        if (!c || i < 0 || ignored(key)) return;
        const int rid = elements()[static_cast<std::size_t>(i)].rid;
        const auto* vfs = menu_.services().vfs;
        if ((rid == 13 || rid == 14) && vfs) {
            setPendingRace(dragRaceSetup(*c, *vfs, c->dragBracket()));
            if (rid == 13) menu_.switchTo(ui::screen_id::LastMinute); // returns here (+0x3b0 = 0x0e)
            else menu_.requestRace();
        } else if (rid == 16) {
            backToGarage();
        }
    }
    void update() override // 0043a950
    {
        auto* c = menu_.services().career;
        if (c && c->dragDone() && menu_.keyboard().consume(ui::dik::Escape)) backToGarage();
    }

private:
    const game::Event& event() const
    {
        return menu_.services().career->profile().events[static_cast<std::size_t>(event_)];
    }
    bool ignored(std::uint32_t key) const
    {
        const auto* c = menu_.services().career;
        const bool done = c && c->dragDone();
        return done ? (key == 0xff000000u || key == 0xfc000000u) : key == 0xf8000000u;
    }
    void backToGarage() // 0043a980
    {
        if (auto* c = menu_.services().career) c->finishDrag(event_);
        menu_.switchTo(ui::screen_id::Garage);
    }

    int event_ = -1, winnings_ = 0;
};

} // namespace

void registerScreens()
{
    ui::registerScreen(QuickStats, [](ui::MenuSystem& m) { return std::make_unique<QuickStatsScreen>(m); });
    ui::registerScreen(Dragstrip, [](ui::MenuSystem& m) { return std::make_unique<DragstripScreen>(m); });
}

} // namespace hr::race
