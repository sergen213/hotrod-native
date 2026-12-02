// Calendar 0x0f (docs/re/screens/calendar.md).
#include <algorithm>
#include <format>

#include "career_ui/hub_internal.h"

namespace hr::career_ui {

namespace {

constexpr int kSatRid[4] = {13, 23, 34, 45};
constexpr int kWeekRid[4] = {15, 24, 35, 46};
constexpr int kCells[28] = {7, 8, 9, 10, 11, 12, 13, 17, 18, 19, 20, 21, 22, 23,
                            28, 29, 30, 31, 32, 33, 34, 39, 40, 41, 42, 43, 44, 45};
constexpr std::uint8_t kRowKey[4] = {0xfc, 0xf8, 0xf4, 0xf0};
// Calendar_Frame (0x433880) type strings (with the trailing period, unlike the career screen).
constexpr const char* kType[5] = {"20-22 sec.", "15-20 sec.", "12-15 sec.", "sub 12 sec.", "sub 10 sec."};

class CalendarScreen final : public Screen {
public:
    explicit CalendarScreen(MenuSystem& m)
        : Screen(m, sid::Calendar, "menu\\calendar\\calendar_background.jpg", "menu\\calendar\\calendar_hit.tga",
                 "menu\\calendar\\calendar_ref.tga")
    {
    }

    void enter() override // 00434b20
    {
        load();
        month_ = 0;
        yousure_ = badcar_ = false;
        for (const char* p : {"calendar_x.TGA", "calendar_e_active_event.JPG", "calendar_e_inactive_event.JPG",
                              "calendar_e_roll.JPG", "calendar_hr_active.jpg", "calendar_hr_inactive.jpg",
                              "calendar_hr_roll.jpg"})
            addStatic(std::string("menu\\calendar\\") + p, 0, 0, 0, p[9] == 'x');
        for (int i = 1; i <= 12; ++i) addStatic(std::format("menu\\calendar\\calendar_car_{:02}.jpg", i), 3);
        addStatic("menu\\generic\\voicetip.jpg", 0);
        addStatic("menu\\generic\\voicetip.jpg", 38);
        addPopup("menu\\calendar\\calendar_badcar_popup.jpg", &badcar_, 0, 212, 194);
        addPopup("menu\\calendar\\calendar_yousure_popup.jpg", &yousure_, 1, 212, 194);
        addRollover("menu\\calendar\\calendar_leftarrow_roll.JPG", 25, 0xec000000);
        addRollover("menu\\calendar\\calendar_rightarrow_roll.JPG", 27, 0xe8000000);
        addRollover("menu\\generic\\voicetip_roll.JPG", 0, 0xff000000);
        addRollover("menu\\generic\\voicetip_roll.JPG", 38, 0xdc000000);
        addRollover("menu\\calendar\\calendar_currentmonth_roll.JPG", 47, 0xd8000000);
        addRollover("menu\\calendar\\calendar_nextmonth_roll.JPG", 48, 0xd4000000);
        addRollover("menu\\calendar\\calendar_register_roll.jpg", 37, 0xe4000000);
        addRollover("menu\\calendar\\calendar_skip_roll.jpg", 36, 0xe0000000);
        addRollover("menu\\calendar\\calendar_garage_roll.jpg", 49, 0xd0000000);
        addRollover("menu\\calendar\\calendar_shopper_roll.jpg", 50, 0xcc000000);
        addRollover("menu\\calendar\\calendar_awards_roll.jpg", 51, 0xc8000000);
        refresh();
        if (auto* c = career()) {
            const auto& ev = c->profile().events;
            for (std::size_t i = 0; i < ev.size() && i < 4; ++i) // only the first 4 records (i*0x1c <= 0x6f)
                if (ev[i].week == week_) row_ = static_cast<int>(i);
        }
        if (menu_.claimVoiceTip(15)) { // g_VoiceTipPlayed_Calendar (0x4a0dc8)
            menu_.playSound(snd::RacingEventsTip);
        }
    }

    void drawStatics() override // 00433360
    {
        drawElement(19);
        drawElement(20);
        drawElement(7 + static_cast<int>(((week_ >> 2) + static_cast<std::uint32_t>(month_)) % 12));
        for (int i = 0; i < 4; ++i)
            if (const auto* e = eventAt(i)) {
                const bool hr = rowWeek(i) % 48 == 20;
                drawAt(hr ? (e->registered ? 4 : 5) : (e->registered ? 1 : 2), kSatRid[i]);
            }
        Screen::drawStatics();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 004341c0
    {
        drawPopup();
        if (popupBlocking()) return;
        if (const int r = rowOfKey(key); r >= 0) {
            if (eventAt(r)) drawAt(rowWeek(r) % 48 == 20 ? 6 : 3, kSatRid[r]);
            drawToday();
            return;
        }
        drawToday();
        Screen::hover(key, dx, dy);
    }

    void frame(std::uint32_t) override // 00433880
    {
        print(0, rx(2) + 4, ry(2) + 6, std::format("{}", day_ + 1));
        print(0, rx(1) + 4, ry(1) + 6, std::format("{}", week_ + 1));
        for (int i = 0; i < 4; ++i) print(0, rx(kWeekRid[i]) + 4, ry(kWeekRid[i]) + 4, std::format("{}", monthStart() + i + 1));
        if (yousure_) return;
        auto* c = career();
        if (!c) return;
        if (const auto* car = c->profile().currentCar()) print(2, rx(26) + 4, ry(26) + 4, car->nameStr());
        const auto* e = eventAt(row_);
        if (!e) return;
        print(0, rx(4) + 4, ry(4) + 4, game::eventTitle(e->title));
        const int left = static_cast<int>(e->week * 36 + 28) - static_cast<int>(c->profile().hours);
        print(0, rx(16) + 4, ry(16) + 4, std::format("{}", std::max(0, left)));
        if (!e->registered) return;
        const int b = static_cast<int>(e->bracket);
        print(0, rx(6) + 4, ry(6) + 4, std::format("{}", game::eventTable(b, 1)));
        print(0, rx(14) + 4, ry(14) + 4, std::format("{}", game::eventTable(b, 0)));
        if (b >= 0 && b <= 4) print(0, rx(5) + 4, ry(5) + 4, kType[b]);
    }

    void click(std::uint32_t key) override // 00434620
    {
        if (yousure_) return;
        if (const int r = rowOfKey(key); r >= 0) {
            row_ = r;
            return;
        }
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        auto* c = career();
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 0:
            menu_.stopSound(snd::SkipTip);
            menu_.playSound(snd::RacingEventsTip);
            break;
        case 25:
            if (c) c->prevCar();
            break;
        case 27:
            if (c) c->nextCar();
            break;
        case 36: {
            stopTips();
            const auto* car = c ? c->profile().currentCar() : nullptr;
            if (car && c->raceable(*car)) yousure_ = true;
            else badcar_ = true;
            break;
        }
        case 37:
            stopTips();
            registerEvent();
            break;
        case 38:
            menu_.stopSound(snd::RacingEventsTip);
            menu_.playSound(snd::SkipTip);
            break;
        case 47: month_ = 0; break;
        case 48: month_ = 1; break;
        case 49:
            stopTips();
            menu_.switchTo(sid::Garage);
            break;
        case 50:
            stopTips();
            menu_.switchTo(week_ % 52 == 20 ? sid::ShopperHotRod : sid::ShopperEvents); // 52 (0x434a28), as coded
            hub().shopperFrom = sid::Calendar;
            break;
        case 51:
            stopTips();
            menu_.switchTo(sid::Career);
            break;
        default: break;
        }
    }

    void update() override // 00434e50
    {
        const auto pr = popupInput();
        if (pr.answered) {
            if (pr.index == 2 && pr.yes) skip();
            return;
        }
        if (pr.index != 0) return;
        if (menu_.keyboard().consume(ui::dik::Escape)) {
            stopTips();
            menu_.switchTo(sid::Garage);
        }
    }

private:
    game::Career* career() { return menu_.services().career; }
    int rx(int rid) const { return static_cast<int>(ref(rid).x0); }
    int ry(int rid) const { return static_cast<int>(ref(rid).y0); }

    void refresh()
    {
        const auto* c = menu_.services().career;
        const auto cal = game::calendarOf(c ? c->profile().hours : 0);
        week_ = cal.week;
        day_ = cal.day;
    }
    int monthStart() const { return static_cast<int>(((week_ >> 2) % 12 + static_cast<std::uint32_t>(month_)) * 4); } // Calendar_MonthStartWeek (0x435450)
    std::uint32_t rowWeek(int i) const { return week_ / 48 * 48 + static_cast<std::uint32_t>(monthStart() + i); }
    const game::Event* eventAt(int i)
    {
        auto* c = career();
        if (!c || i < 0 || i > 3) return nullptr;
        const int k = c->eventIndexForWeek(rowWeek(i));
        return k < 0 ? nullptr : &c->profile().events[static_cast<std::size_t>(k)];
    }
    static int rowOfKey(std::uint32_t key)
    {
        for (int i = 0; i < 4; ++i)
            if (key >> 24 == kRowKey[i]) return i;
        return -1;
    }
    void drawAt(int element, int rid)
    {
        drawElementAt(element, rx(rid), ry(rid));
    }
    void drawToday()
    {
        if (month_ != 0) return;
        const int cell = static_cast<int>(day_) + (static_cast<int>(week_ % 48) - monthStart()) * 7;
        if (cell >= 0 && cell < 28) drawAt(0, kCells[cell]);
    }
    void stopTips()
    {
        menu_.stopSound(snd::SkipTip);
        menu_.stopSound(snd::RacingEventsTip);
    }

    void registerEvent() // Calendar_RegisterEvent (0x435330)
    {
        auto* c = career();
        if (!c) return;
        const int k = c->eventIndexForWeek(rowWeek(row_));
        if (k < 0) return;
        const auto& e = c->profile().events[static_cast<std::size_t>(k)];
        if (e.registered || c->profile().hours > e.week * 36 + 28) return;
        if (e.title == 0) {
            menu_.switchTo(sid::ShopperHotRod);
        } else {
            menu_.switchTo(sid::ShopperEvents);
            hub().shopperEvent = k;
        }
        hub().shopperFrom = sid::Calendar;
    }

    void skip() // Career_SkipToRaceDay (0x435030) + rest of the YES branch of 00434e50
    {
        auto* c = career();
        if (!c) return;
        c->skipToRaceDay();
        refresh();
        month_ = 0;
        const int k = c->eventIndexForWeek(week_);
        if (k < 0) return;
        const auto& e = c->profile().events[static_cast<std::size_t>(k)];
        if (!e.registered) {
            hub().track = 5;
            if (e.title == 0) {
                menu_.switchTo(sid::ShopperHotRod);
            } else {
                menu_.switchTo(sid::ShopperEvents);
                hub().shopperEvent = k;
            }
            hub().shopperFrom = sid::Map;
            return;
        }
        const auto* car = c->profile().currentCar();
        if (e.title == 0 && car && car->gloss < 2) return;
        startDragEvent(menu_, static_cast<int>(e.bracket));
    }

    std::uint32_t week_ = 0, day_ = 0; // +0x384 / +0x388
    int row_ = 0;                      // +0x390 (ctor 0, not reset on enter)
    int month_ = 0;                    // +0x394
    bool yousure_ = false, badcar_ = false;
};

} // namespace

std::unique_ptr<Screen> makeCalendar(MenuSystem& m) { return std::make_unique<CalendarScreen>(m); }

} // namespace hr::career_ui
