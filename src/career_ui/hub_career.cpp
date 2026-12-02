// Career / Awards 0x1d (docs/re/screens/career.md) and the magazine cover viewer 0x1e (screens/magazine.md).
#include <algorithm>
#include <format>

#include "core/image.h"
#include "core/log.h"
#include "career_ui/hub_internal.h"

namespace hr::career_ui {

namespace {

constexpr int kRowRid[4] = {2, 6, 10, 15};
constexpr const char* kType[4] = {"20 - 22 sec", "15 - 20 sec", "12 - 15 sec", "sub 12 sec"};
constexpr const char* kPlace[6] = {"1st", "2nd", "3rd", "4th", "5th", "6th"};

class CareerScreen final : public Screen {
public:
    explicit CareerScreen(MenuSystem& m)
        : Screen(m, sid::Career, "menu\\career\\career_background.jpg", "menu\\career\\career_hit.tga",
                 "menu\\career\\career_ref.tga")
    {
    }

    void enter() override // 00459f40
    {
        load();
        scroll_ = 0;
        list_.clear();
        if (auto* c = menu_.services().career) { // Career_CollectPastEvents (0x462170)
            const std::uint32_t week = game::calendarOf(c->profile().hours).week;
            for (const auto& e : c->profile().events) {
                if (e.week > week) break;
                if (e.registered && e.place) list_.push_back(e);
            }
        }
        addStatic("menu\\career\\career_covers.jpg", 20);
        for (int i = 0; i <= 13; ++i) addStatic(std::format("menu\\career\\career_event_{:02}.jpg", i), 0);
        addRollover("menu\\career\\career_scroll_up_roll.JPG", 1, 0xff000000);
        addRollover("menu\\career\\career_scroll_down_roll.JPG", 14, 0xfc000000);
        addRollover("menu\\career\\career_back_roll.jpg", 27, 0xf4000000);
        addRollover("menu\\career\\career_covers_roll.jpg", 20, 0xf8000000);
    }

    void drawStatics() override // 00459680
    {
        if (covers() != 0) drawElement(0);
        const int n = static_cast<int>(list_.size());
        for (int i = scroll_; i < std::min(scroll_ + 4, n); ++i) {
            const auto& e = list_[static_cast<std::size_t>(i)];
            const int b = kRowRid[i - scroll_];
            if (e.title <= 13) drawElementAt(e.title + 1, x(b), y(b));
            if (e.bracket < 4) print(0, x(b + 1), y(b + 1), kType[e.bracket]);
            if (e.place >= 1 && e.place <= 6) print(0, x(b + 2), y(b + 2), kPlace[e.place - 1]); // > 6 unguarded originally
            print(0, x(b + 3), y(b + 3), std::format("${}", game::eventTable(static_cast<int>(e.bracket), e.place)));
        }
        Screen::drawStatics();
    }

    void frame(std::uint32_t) override // 00459b20
    {
        auto* c = menu_.services().career;
        if (!c) return;
        const auto& p = c->profile();
        print(0, x(0) + 4, y(0) + 4, p.name());
        print(0, x(19), y(19), std::format("${}", p.lifetimeEarnings));
        print(0, x(21), y(21), std::format("{}", p.placeCounts[0]));
        print(0, x(22), y(22), std::format("{}", p.placeCounts[1]));
        print(0, x(23), y(23), std::format("{}", p.placeCounts[2]));
        print(0, x(24), y(24), std::format("{} hours", p.hours));
        print(0, x(25), y(25), std::format("{}/{}", p.raceWins, p.raceLosses));
        print(0, x(26), y(26), p.bestET <= 99.0f ? std::format("{:04.2f}", p.bestET) : std::string("--.--"));
    }

    void hover(std::uint32_t key, int dx, int dy) override // 00459650
    {
        if (key >> 24 == 0xf8 && covers() == 0) return;
        Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 00459e20
    {
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 1:
            if (scroll_ != 0) --scroll_;
            break;
        case 14:
            if (scroll_ + 4 < static_cast<int>(list_.size())) ++scroll_;
            break;
        case 20:
            if (covers() != 0) menu_.switchTo(sid::Magazine);
            break;
        case 27: menu_.switchTo(sid::Garage); break;
        default: break;
        }
    }

    void update() override // 0045a020
    {
        if (menu_.keyboard().consume(ui::dik::Escape)) menu_.switchTo(sid::Garage);
    }

private:
    int x(int rid) const { return static_cast<int>(ref(rid).x0); }
    int y(int rid) const { return static_cast<int>(ref(rid).y0); }
    int covers() const
    {
        auto* c = menu_.services().career;
        return c ? c->profile().covers : 0;
    }

    std::vector<game::Event> list_; // +0x384
    int scroll_ = 0;                // +0x394
};

class MagazineScreen final : public Screen {
public:
    explicit MagazineScreen(MenuSystem& m)
        : Screen(m, sid::Magazine, "", "menu\\magazine\\magazine_hit.tga", "menu\\magazine\\magazine_ref.tga")
    {
    }

    void enter() override // 00438620
    {
        load();
        idx_ = 0;
        loadCover();
        addRollover("menu\\magazine\\magazine_leftarrow_roll.jpg", 0, 0xff000000);
        addRollover("menu\\magazine\\magazine_rightarrow_roll.jpg", 1, 0xfc000000);
        addRollover("menu\\magazine\\magazine_back_roll.jpg", 2, 0xfb000000);
    }

    void drawStatics() override // the cover is this screen's backdrop (Magazine_LoadCoverBackdrop (0x438560))
    {
        if (cover_) menu_.painter().draw(cover_, 0, 0, false);
        Screen::drawStatics();
    }

    void click(std::uint32_t key) override // 00438440
    {
        if (genericClick(key)) return;
        const int i = elementByKey(key);
        if (i < 0) return;
        const int n = count();
        switch (elements()[static_cast<std::size_t>(i)].rid) {
        case 0:
            if (--idx_ < 0) idx_ = n - 1;
            loadCover();
            break;
        case 1:
            if (++idx_ == n) idx_ = 0;
            loadCover();
            break;
        case 2: menu_.switchTo(sid::Career); break;
        default: break;
        }
    }

    void update() override // 00438690
    {
        if (menu_.keyboard().consume(ui::dik::Escape)) menu_.switchTo(sid::Career);
    }

private:
    int count() const
    {
        auto* c = menu_.services().career;
        return c ? c->profile().covers : 0;
    }

    void loadCover()
    {
        cover_ = nullptr;
        auto* c = menu_.services().career;
        if (!c || count() == 0 || menu_.initialising()) return;
        std::string rel = std::format("{}\\COVER{}.JPG", game::getStr(c->profile().coversDir), idx_);
        const std::string key = "cover:" + rel;
        std::ranges::replace(rel, '\\', '/');
        const auto path = menu_.services().saveDir / rel;
        std::string err;
        auto img = core::loadImageFile(path, err);
        if (!img) { // the original asserts
            core::log::error("magazine: {}: {}", path.string(), err);
            return;
        }
        cover_ = menu_.painter().texture(key, *img);
    }

    int idx_ = 0; // +0x384
    const ui::Texture* cover_ = nullptr;
};

} // namespace

std::unique_ptr<Screen> makeCareer(MenuSystem& m) { return std::make_unique<CareerScreen>(m); }
std::unique_ptr<Screen> makeMagazine(MenuSystem& m) { return std::make_unique<MagazineScreen>(m); }

} // namespace hr::career_ui
