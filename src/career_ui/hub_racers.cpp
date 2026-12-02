// Racers "Who's on the Street?" 0x0b (docs/re/screens/racers.md). The six-racer draw, part bet and stakes come from
// game::Career::openRacers / stakeFor / startStreetRace.
#include <format>

#include "core/log.h"
#include "career_ui/hub_internal.h"

namespace hr::career_ui {

namespace {

constexpr const char* kLocation[5] = {"country", "business", "mainstreet", "river", "lakefront"};
constexpr std::uint8_t kSlotKey[6] = {0xf8, 0xf0, 0xff, 0xec, 0xf4, 0xfc};
constexpr int kDikUp = 0xc8, kDikDown = 0xd0;

std::string rollOf(std::string p)
{
    if (p.size() > 4) p.replace(p.size() - 4, 4, "_roll.jpg");
    return p;
}

class RacersScreen final : public Screen {
public:
    explicit RacersScreen(MenuSystem& m)
        : Screen(m, sid::Racers, "menu\\racers\\racers_background.jpg", "menu\\racers\\racers_hit.tga",
                 "menu\\racers\\racers_ref.tga")
    {
    }

    void enter() override // 004548b0
    {
        load();
        sel_ = 0;
        track_ = hub().track;
        slips_ = no_ = yes_ = false;
        for (const char* l : kLocation) addStatic(std::format("menu\\racers\\racer_location_{}.jpg", l), 0);
        for (int i = 1; i <= 10; ++i) addStatic(std::format("menu\\racers\\racers_yes_{:02}.jpg", i), 7);
        for (int i = 1; i <= 10; ++i) addStatic(std::format("menu\\racers\\racers_no_{:02}.jpg", i), 7);
        addPopup("menu\\racers\\racers_slips_popup.jpg", &slips_, 1, 212, 194);
        addStatic("menu\\racers\\racers_part_popup.jpg", 7, 0, 0, true);
        addStatic("menu\\racers\\Checkmark.tga", 0, 0, 0, true);
        addStatic("menu\\generic\\voicetip.jpg", 6);
        auto* c = menu_.services().career;
        draw_.reset();
        if (!menu_.initialising() && c) {
            draw_ = c->openRacers(track_);
            msg_ = draw_->unknown394; // rand()%10 drawn first: the message picture index [INFERENCE]
            const auto& d = c->data();
            for (int i = 0; i < 6; ++i) addStatic(photo(d, i), 8 + i);
            for (int i = 0; i < 6; ++i) addStatic(rollOf(photo(d, i)), 8 + i);
            const auto* pd = draw_->partBet.info(d);
            addStatic(pd ? pd->graphic : std::string(), 16);
        }
        addRollover("menu\\generic\\voicetip_roll.jpg", 6, 0xe0000000);
        addRollover("menu\\racers\\racers_back_roll.jpg", 20, 0xe8000000);
        addRollover("menu\\racers\\racers_race_roll.jpg", 19, 0xe4000000);
        if (menu_.claimVoiceTip(11)) { // g_VoiceTipPlayed_Racers (0x4a0db8)
            menu_.playSound(snd::OpponentTip);
        }
    }

    void drawStatics() override // 00453cf0
    {
        drawElement(28);
        drawElement(track_);
        auto* c = menu_.services().career;
        if (draw_ && c) {
            for (int i = 0; i < 6; ++i) {
                if (i == sel_) {
                    drawElement(35 + i);
                    if (i == draw_->partBetSlot) drawElement(41);
                } else {
                    drawElement(29 + i);
                }
                if (c->profile().racerWins[static_cast<std::size_t>(draw_->racerIndex(i))] > 0) {
                    const auto& r = ref(8 + i);
                    drawElementAt(27, static_cast<int>(r.x0), static_cast<int>(r.y0));
                }
            }
            text(*c);
        }
        if (no_) drawElement(15 + msg_);
        else if (yes_) drawElement(draw_ && sel_ == draw_->partBetSlot ? 26 : 5 + msg_);
        Screen::drawStatics();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 00453fd0
    {
        drawPopup();
        if (!popupBlocking() && !no_ && !yes_) Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 00454570
    {
        if (no_ || slips_ || yes_ || !draw_) return;
        for (int i = 0; i < 6; ++i)
            if (key >> 24 == kSlotKey[i]) {
                if (i == sel_) challenge();
                else sel_ = i;
                return;
            }
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 6: menu_.playSound(snd::OpponentTip); break;
        case 19: challenge(); break;
        case 20: back(); break;
        default: break;
        }
    }

    void update() override // 004550c0
    {
        auto& kb = menu_.keyboard();
        const auto pr = popupInput();
        if (pr.answered) {
            if (pr.yes) start(true);
            return;
        }
        if (pr.index) return;
        if (yes_) {
            if (kb.consume(ui::dik::Escape)) {
                yes_ = false;
            } else if (anyKey() || menu_.leftClicked()) {
                no_ = yes_ = false;
                start(false);
            }
            return;
        }
        if (no_) {
            if (kb.consume(ui::dik::Escape)) {
                no_ = false;
                return;
            }
            for (int k = 0; k < 256; ++k)
                if (kb.pending(k)) {
                    kb.consume(k);
                    no_ = false;
                    return;
                }
            if (menu_.leftClicked()) no_ = false;
            return;
        }
        if (kb.consume(ui::dik::Escape)) back();
        else if (kb.consume(kDikUp)) { if (sel_ > 0) --sel_; }
        else if (kb.consume(kDikDown)) { if (sel_ < 5) ++sel_; }
        else if (kb.consume(ui::dik::Enter) && draw_) challenge();
    }

private:
    std::string photo(const game::GameData& d, int slot) const
    {
        const auto i = static_cast<std::size_t>(draw_->racerIndex(slot));
        return i < d.racers.size() ? d.racers[i].photo : std::string();
    }

    bool anyKey() const
    {
        for (int k = 0; k < 256; ++k)
            if (menu_.keyboard().pending(k)) return true;
        return false;
    }

    void text(const game::Career& c) // 00454030
    {
        const auto& p = c.profile();
        const auto cal = game::calendarOf(p.hours);
        auto at = [&](int rid, int dx) { return std::pair{static_cast<int>(ref(rid).x0) + dx, static_cast<int>(ref(rid).y0)}; };
        auto put = [&](int font, int rid, int dx, const std::string& s) {
            auto [x, y] = at(rid, dx);
            print(font, x, y, s);
        };
        put(0, 1, 0, std::format("Week {} Day {} Hour {}", cal.week + 1, cal.day + 1, cal.hour + 1));
        put(2, 4, 4, p.bestET <= 99.0f ? std::format("{:4.2f}", p.bestET) : std::string("--.--"));
        put(2, 5, 4, std::format("{}", p.totalRespect(c.data())));
        put(2, 3, 4, std::format("${}", p.money));
        const int id = draw_->racerIndex(sel_);
        const auto& r = c.data().racers.at(static_cast<std::size_t>(id));
        put(1, 14, 4, r.name);
        put(1, 15, 4, std::format("{:4.2f}", r.time));
        put(1, 17, 4, std::format("{}", r.respect));
        std::string bet = std::format("${}", c.stakeFor(id));
        if (sel_ == draw_->partBetSlot) {
            const auto* pd = draw_->partBet.info(c.data());
            bet = std::format("{} - Part({})", bet, pd ? pd->name : std::string());
        }
        put(1, 18, 4, bet);
    }

    void challenge() // RacersScreen_Challenge (0x456000)
    {
        menu_.stopSound(snd::OpponentTip);
        msg_ = (msg_ + 1) % 10;
        auto* c = menu_.services().career;
        if (!c || !draw_) return;
        const int id = draw_->racerIndex(sel_);
        if (c->profile().money < c->stakeFor(id)) slips_ = true;
        else if (c->profile().totalRespect(c->data()) + 8 < c->data().racers.at(static_cast<std::size_t>(id)).respect) no_ = true;
        else yes_ = true;
    }

    void start(bool pinkSlip)
    {
        if (draw_ && !startStreetRace(menu_, *draw_, sel_, pinkSlip))
            core::log::warn("racers: street race refused (no car?)");
    }

    void back()
    {
        menu_.stopSound(snd::OpponentTip);
        menu_.switchTo(sid::Map);
    }

    std::optional<game::RacersScreen> draw_;
    int sel_ = 0, track_ = 0, msg_ = 0; // +0x384, +0x396, +0x394
    bool slips_ = false, no_ = false, yes_ = false;
};

} // namespace

std::unique_ptr<Screen> makeRacers(MenuSystem& m) { return std::make_unique<RacersScreen>(m); }

} // namespace hr::career_ui
