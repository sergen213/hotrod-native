// Auto Shopper newspaper pages 0x12 cars, 0x13 parts, 0x14 events, 0x15 Hot Rod tour (docs/re/screens/shopper.md).
// Prices, purchases and registration go through game::Career (lotPrice, buyLotCar, usedPartPrice, buyUsedPart,
// eventTable, registerEvent).
#include <cctype>
#include <format>

#include "core/log.h"
#include "career_ui/hub_internal.h"

namespace hr::career_ui {

namespace {

constexpr int kPopupX = 212, kPopupY = 194; // 0xd4, 0xc2

game::Career* careerOf(MenuSystem& m) { return m.services().career; }

std::uint32_t currentWeek(MenuSystem& m)
{
    auto* c = careerOf(m);
    return c ? game::calendarOf(c->profile().hours).week : 0;
}

// ---------------------------------------------------------------------------------------------------- 0x12 cars

constexpr int kPicRid[6] = {3, 4, 5, 12, 13, 14};
constexpr int kDescRid[6] = {6, 7, 8, 15, 16, 17};
constexpr int kPriceRid[6] = {9, 10, 11, 18, 19, 20};
constexpr std::uint8_t kCarKey[6] = {0xf4, 0xf0, 0xec, 0xe8, 0xe4, 0xe0};

bool inOk(int x, int y) { return x >= 538 && x <= 604 && y >= 266 && y <= 298; } // name popup OK button

class ShopperCars final : public Screen {
public:
    explicit ShopperCars(MenuSystem& m)
        : Screen(m, sid::ShopperCars, "menu\\shopper_cars\\shopper_cars_background.jpg",
                 "menu\\shopper_cars\\shopper_cars_hit.tga", "menu\\shopper_cars\\shopper_cars_ref.tga")
    {
    }

    void enter() override // 0044df80
    {
        load();
        yousure_ = nomoney_ = naming_ = false;
        addStatic("menu\\shopper_cars\\shopper_cars_autodeals_roll.jpg", 0);
        addStatic("menu\\shopper_cars\\shopper_cars_sold.tga", 0, 0, 0, true);
        addStatic("menu\\shopper_cars\\shopper_cars_selected.tga", 0, 0, 0, true);
        addStatic("menu\\shopper_cars\\shopper_cars_namecar_popup.JPG", 0);
        addStatic("menu\\generic\\popup_paper_ok_roll.JPG", 0);
        addPopup("menu\\shopper_cars\\shopper_cars_nomoney_popup.JPG", &nomoney_, 0, kPopupX, kPopupY);
        addPopup("menu\\shopper_cars\\shopper_cars_yousure_popup.JPG", &yousure_, 1, kPopupX, kPopupY);
        for (int i = 1; i <= 17; ++i) addStatic(std::format("menu\\shopper_cars\\shopper_cars_desc_{:02}.jpg", i), 0);
        models_ = 0;
        if (auto* c = careerOf(menu_))
            for (const auto& g : c->data().cars) {
                addStatic(g.pic, 0);
                ++models_;
            }
        addRollover("menu\\shopper_cars\\shopper_cars_autoparts_roll.jpg", 1, 0xfc000000);
        addRollover("menu\\shopper_cars\\shopper_cars_events_roll.jpg", 2, 0xf8000000);
        addRollover("menu\\shopper_cars\\shopper_cars_viewcar_roll.jpg", 0x15, 0xd8000000);
        addRollover("menu\\shopper_cars\\shopper_cars_back_roll.jpg", 0x17, 0xdc000000);
    }

    void drawStatics() override // 0044d3f0
    {
        drawElement(0);
        auto* c = careerOf(menu_);
        if (c) {
            const auto& p = c->profile();
            for (int i = 0; i < 6; ++i) {
                const auto& car = p.lot[static_cast<std::size_t>(i)];
                const int model = c->data().findCar(car.iniStr()); // Car_GetModelIndex (0x4080f0)
                if (model >= 0 && model < models_) at(24 + model, kPicRid[i]);
                if (p.lotSold[static_cast<std::size_t>(i)]) at(1, kPicRid[i]);
                if (i == sel_) at(2, kPicRid[i]);
                at(7 + p.lotImage[static_cast<std::size_t>(i)] % 17, kDescRid[i]);
                const auto& r = ref(kPriceRid[i]);
                print(0, static_cast<int>(r.x0), static_cast<int>(r.y0), std::format("${}", game::lotPrice(c->data(), car)));
            }
            const auto& r = ref(22);
            print(0, static_cast<int>(r.x0) + 4, static_cast<int>(r.y0) + 4, std::format("${}", p.money));
        }
        if (naming_) {
            drawElementAt(3, kPopupX, kPopupY);
            print(0, 238, 274, name_);
        }
        drawPopup();
        Screen::drawStatics();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 0044d800
    {
        if (popupBlocking()) return;
        if (naming_) {
            if (inOk(menu_.mouseX(), menu_.mouseY())) drawElementAt(4, 538, 266);
            return;
        }
        Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 0044d9f0
    {
        if (yousure_ || nomoney_ || naming_) return;
        auto* c = careerOf(menu_);
        for (int i = 0; i < 6; ++i)
            if (key >> 24 == kCarKey[i]) {
                if (i != sel_) {
                    sel_ = i;
                } else if (c && c->profile().lotSold[static_cast<std::size_t>(i)]) {
                    sel_ = -1;
                } else if (c) {
                    const int price = game::lotPrice(c->data(), c->profile().lot[static_cast<std::size_t>(i)]);
                    if (price > c->profile().money) nomoney_ = true;
                    else yousure_ = true;
                }
                return;
            }
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 1: menu_.switchTo(sid::ShopperParts); break;
        case 2: menu_.switchTo(currentWeek(menu_) % 48 == 20 ? sid::ShopperHotRod : sid::ShopperEvents); break;
        case 0x15: viewCar(); break;
        case 0x17: menu_.switchTo(sid::Garage); break;
        default: break;
        }
    }

    void update() override // 0044e150
    {
        auto& kb = menu_.keyboard();
        const auto pr = popupInput();
        if (nomoney_ || (pr.answered && pr.index == 1)) sel_ = -1;
        if (pr.answered && pr.index == 2) {
            if (pr.yes) {
                naming_ = true;
                name_.clear();
            } else {
                sel_ = -1;
            }
        }
        if (pr.index) return;
        if (!naming_) {
            if (kb.consume(ui::dik::Escape)) menu_.switchTo(sid::Garage);
            return;
        }
        char ch = 0;
        for (int d = 0; d < 256; ++d) {
            const char k = ui::dikChar(d);
            if (!k || !kb.pending(d)) continue;
            kb.consume(d);
            if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) ch = k;
            break;
        }
        if (!ch && kb.consume(ui::dik::Space)) ch = ' ';
        if (ch && name_.size() < 20) {
            const bool shift = kb.held(ui::dik::LShift) || kb.held(ui::dik::RShift);
            name_ += static_cast<char>(shift ? std::toupper(ch) : std::tolower(ch));
        }
        if (kb.consume(ui::dik::Backspace) && !name_.empty()) name_.pop_back();
        bool done = false;
        if (menu_.leftClicked() && inOk(menu_.mouseX(), menu_.mouseY())) {
            menu_.clearLeftClick();
            done = true;
        }
        if (kb.consume(ui::dik::Escape) || kb.consume(ui::dik::Enter)) done = true;
        if (!done) return;
        if (auto* c = careerOf(menu_)) {
            const auto st = c->buyLotCar(sel_, name_); // empty -> "Default Car Name"
            if (st != game::Status::Ok) core::log::warn("shopper: buy car {}: {}", sel_, game::statusName(st));
        }
        sel_ = -1;
        naming_ = false;
    }

private:
    void at(int element, int rid) { drawElementAt(element, static_cast<int>(ref(rid).x0), static_cast<int>(ref(rid).y0)); }

    void viewCar() // rid 0x15: AUTOSALES level, race type 4
    {
        auto* c = careerOf(menu_);
        if (!c || sel_ < 0 || c->profile().lotSold[static_cast<std::size_t>(sel_)]) return;
#if HR_CAREER_UI_HAVE_RACE
        if (menu_.services().vfs)
            race::setPendingRace(race::showroomSetup(*c, *menu_.services().vfs, c->profile().lot[static_cast<std::size_t>(sel_)]));
#endif
        hub().track = 0;
        menu_.requestRace();
    }

    int sel_ = -1; // +0x384: not reset on enter
    int models_ = 0;
    std::string name_; // +0x388 (20 chars)
    bool yousure_ = false, nomoney_ = false, naming_ = false; // +0x3a4, +0x3a8, +0x3ac
};

// ---------------------------------------------------------------------------------------------------- 0x13 parts

class ShopperParts final : public Screen {
public:
    explicit ShopperParts(MenuSystem& m)
        : Screen(m, sid::ShopperParts, "menu\\shopper_parts\\shopper_parts_background.jpg",
                 "menu\\shopper_parts\\shopper_parts_hit.tga", "menu\\shopper_parts\\shopper_parts_ref.tga")
    {
    }

    void enter() override // 0044f3e0
    {
        load();
        nomoney_ = yousure_ = false;
        addStatic("menu\\shopper_parts\\shopper_parts_autoparts_roll.jpg", 1);
        addStatic("menu\\generic\\voicetip.jpg", 3);
        addStatic("menu\\generic\\garage_select.tga", 2, 0, 0, true);
        addPopup("menu\\shopper_parts\\shopper_parts_popup_nomoney.JPG", &nomoney_, 0, kPopupX, kPopupY);
        addPopup("menu\\shopper_parts\\shopper_parts_popup_yousure.JPG", &yousure_, 1, kPopupX, kPopupY);
        parts_ = 0;
        if (auto* c = careerOf(menu_))
            for (const auto& p : c->profile().usedParts) {
                const auto* pd = p.info(c->data());
                if (!pd || pd->graphic.empty() || parts_ >= game::kUsedParts) break; // list stops at an empty string
                addStatic(pd->graphic, 0);
                ++parts_;
            }
        addRollover("menu\\generic\\voicetip_roll.jpg", 3, 0xb4000000);
        addRollover("menu\\shopper_parts\\shopper_parts_autodeals_roll.jpg", 0, 0xff000000);
        addRollover("menu\\shopper_parts\\shopper_parts_events_roll.jpg", 2, 0xf8000000);
        addRollover("menu\\shopper_parts\\shopper_parts_back_roll.jpg", 0x23, 0xb8000000);
        if (menu_.claimVoiceTip(19)) { // g_VoiceTipPlayed_Shopper (0x4a0dd8)
            menu_.playSound(snd::ShopperTip);
        }
    }

    void drawStatics() override // 0044e820
    {
        drawElement(0);
        drawElement(1);
        for (int i = 0; i < parts_; ++i) at(5 + i, 4 + 2 * i);
        if (sel_ >= 0) at(2, 4 + 2 * sel_);
        Screen::drawStatics();
    }

    void frame(std::uint32_t) override // 0044eae0
    {
        if (auto* c = careerOf(menu_)) {
            const auto& p = c->profile();
            for (int i = 0; i < parts_; ++i) {
                const auto* pd = p.usedParts[static_cast<std::size_t>(i)].info(c->data());
                const auto& r = ref(5 + 2 * i);
                const int x = static_cast<int>(r.x0) + 4, y = static_cast<int>(r.y0);
                print(1, x, y, pd->name); // (x0+4, y0): decomp 0x44eb85; the doc's (4,4) is wrong
                print(1, x, y + 12, p.usedSold[static_cast<std::size_t>(i)] ? std::string("Sold") : std::format("${}", game::usedPartPrice(*pd)));
            }
            const auto& r = ref(34);
            print(0, static_cast<int>(r.x0) + 4, static_cast<int>(r.y0) + 4, std::format("${}", p.money));
        }
        drawPopup();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 0044eab0
    {
        if (!popupBlocking()) Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 0044ed90
    {
        if (nomoney_ || yousure_) return;
        auto* c = careerOf(menu_);
        for (int i = 0; i < parts_; ++i)
            if (key >> 24 == static_cast<std::uint32_t>(0xf4 - 4 * i)) {
                if (i != sel_) {
                    sel_ = i;
                } else if (c && c->profile().usedSold[static_cast<std::size_t>(i)]) {
                    sel_ = -1;
                } else if (c) {
                    const auto* pd = c->profile().usedParts[static_cast<std::size_t>(i)].info(c->data());
                    if (game::usedPartPrice(*pd) > c->profile().money) nomoney_ = true;
                    else yousure_ = true;
                }
                return;
            }
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 0:
            menu_.stopSound(snd::ShopperTip);
            menu_.switchTo(sid::ShopperCars);
            break;
        case 2: menu_.switchTo(currentWeek(menu_) % 52 == 20 ? sid::ShopperHotRod : sid::ShopperEvents); break;
        case 3: menu_.playSound(snd::ShopperTip); break;
        case 0x23: back(); break;
        default: break;
        }
    }

    void update() override // 0044f740
    {
        if (nomoney_) sel_ = -1;
        const auto pr = popupInput();
        if (pr.answered) {
            if (pr.index == 2 && pr.yes)
                if (auto* c = careerOf(menu_)) {
                    const auto st = c->buyUsedPart(sel_);
                    if (st != game::Status::Ok) core::log::warn("shopper: buy part {}: {}", sel_, game::statusName(st));
                }
            sel_ = -1;
            return;
        }
        if (pr.index) return;
        if (menu_.keyboard().consume(ui::dik::Escape)) back();
    }

private:
    void at(int element, int rid) { drawElementAt(element, static_cast<int>(ref(rid).x0), static_cast<int>(ref(rid).y0)); }
    void back() // 0044f7f0
    {
        menu_.stopSound(snd::ShopperTip);
        menu_.switchTo(sid::Garage);
    }

    int sel_ = -1, parts_ = 0;
    bool nomoney_ = false, yousure_ = false; // +0x388, +0x38c
};

// ---------------------------------------------------------------------------------------------------- 0x14 events

constexpr int kCheckRid[4] = {8, 10, 12, 14};

class ShopperEvents final : public Screen {
public:
    explicit ShopperEvents(MenuSystem& m)
        : Screen(m, sid::ShopperEvents, "menu\\shopper_events\\shopper_events_background.jpg",
                 "menu\\shopper_events\\shopper_events_hit.tga", "menu\\shopper_events\\shopper_events_ref.tga")
    {
    }

    void enter() override // 00450630
    {
        load();
        auto& h = hub();
        h.shopperFrom = -1;
        cls_ = -1;
        nomoney_ = yousure_ = false;
        addStatic("menu\\shopper_events\\shopper_events_events_roll.jpg", 2);
        addStatic("menu\\shopper_events\\shopper_events_check.jpg", 0);
        addStatic("menu\\shopper_events\\shopper_events_stamp.tga", 7, 0, 0, true);
        addStatic("menu\\shopper_events\\shopper_events_noevent.JPG", 4);
        for (int i = 1; i <= 13; ++i) addStatic(std::format("menu\\shopper_events\\shopper_events_event_{:02}.jpg", i), 4);
        addStatic("menu\\shopper_events\\shopper_events_this_weekend.JPG", 3);
        addStatic("menu\\shopper_events\\shopper_events_two_weeks.JPG", 3);
        addStatic("menu\\shopper_events\\shopper_events_three_weeks.JPG", 3);
        addPopup("menu\\shopper_events\\shopper_events_nomoney_popup.JPG", &nomoney_, 0, kPopupX, kPopupY);
        addPopup("menu\\shopper_events\\shopper_events_areyousure_popup.JPG", &yousure_, 1, kPopupX, kPopupY);
        addRollover("menu\\shopper_events\\shopper_events_autodeals_roll.jpg", 0, 0xff000000);
        addRollover("menu\\shopper_events\\shopper_events_autoparts_roll.jpg", 1, 0xfc000000);
        addRollover("menu\\shopper_events\\shopper_events_register_roll.jpg", 0x0f, 0xdc000000);
        addRollover("menu\\shopper_events\\shopper_events_back_roll.jpg", 0x11, 0xe4000000);
        auto* c = careerOf(menu_);
        if (menu_.initialising() || !c) return;
        const auto& ev = c->profile().events;
        const std::uint32_t w = currentWeek(menu_);
        h.shopperEvent = -1;
        for (std::size_t i = 0; i < ev.size(); ++i)
            if (ev[i].week >= w && !ev[i].registered) {
                h.shopperEvent = static_cast<int>(i);
                break;
            }
        if (h.shopperEvent < 0 && !ev.empty()) {
            const auto& last = ev.back();
            h.shopperEvent = last.week < w ? -1 : static_cast<int>(ev.size()) - 1;
            if (h.shopperEvent >= 0 && last.registered) cls_ = static_cast<int>(last.bracket);
        }
        if (const auto* e = event(); e && e->title == 0) menu_.switchTo(sid::ShopperHotRod);
    }

    void drawStatics() override // 0044f8e0
    {
        drawElement(0);
        const auto* e = event();
        if (!e) {
            drawElement(3);
            Screen::drawStatics();
            return;
        }
        if (e->registered) cls_ = static_cast<int>(e->bracket);
        if (cls_ >= 0 && cls_ < 4) drawElementAt(1, x(kCheckRid[cls_]), y(kCheckRid[cls_]));
        if (e->title >= 1 && e->title <= 13) drawElement(e->title + 3);
        if (e->registered) drawElement(2);
        const std::uint32_t w = currentWeek(menu_);
        if (e->week < w) print(0, x(3), y(3), std::format("Week: {}", w));
        else if (e->week - w < 3) drawElement(17 + static_cast<int>(e->week - w));
        Screen::drawStatics();
    }

    void frame(std::uint32_t) override // 0044fc40
    {
        auto* c = careerOf(menu_);
        if (event() && c) {
            auto put = [&](int rid, int v) { print(0, x(rid) + 4, y(rid) + 4, std::format("${}", v)); };
            put(16, c->profile().money);
            if (cls_ >= 0 && cls_ < 4) {
                put(5, game::eventTable(cls_, 0));
                put(6, 2 * game::eventTable(cls_, 0));
            }
            for (int b = 0; b < 4; ++b) put(7 + 2 * b, game::eventTable(b, 1));
        }
        drawPopup();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 00450210
    {
        if (popupBlocking()) return;
        if (!event() && key >> 24 == 0xdc) return;
        Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 00450250
    {
        if (nomoney_ || yousure_) return;
        const auto* e = event();
        for (int b = 0; b < 4; ++b)
            if (key >> 24 == static_cast<std::uint32_t>(0xf4 - 4 * b) && e && !e->registered) { // no-event read of event[-1] guarded
                cls_ = b;
                return;
            }
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 0: menu_.switchTo(sid::ShopperCars); break;
        case 1: menu_.switchTo(sid::ShopperParts); break;
        case 0x0f:
            if (e && !e->registered && cls_ >= 0) {
                auto* c = careerOf(menu_);
                const auto cal = game::calendarOf(c->profile().hours);
                int fee = game::eventTable(cls_, 0);
                if (e->week == cal.week && cal.day > 5) fee *= 2;
                if (c->profile().money < fee) nomoney_ = true;
                else yousure_ = true;
            }
            break;
        case 0x11: shopperEventsBack(menu_); break;
        default: break;
        }
    }

    void update() override // 004509f0
    {
        const auto pr = popupInput();
        if (pr.answered) {
            if (pr.index == 2 && pr.yes) {
                menu_.playSoundIfIdle(snd::RubberStamp);
                if (auto* c = careerOf(menu_)) {
                    const auto st = c->registerEvent(hub().shopperEvent, cls_);
                    if (st != game::Status::Ok) core::log::warn("shopper: register: {}", game::statusName(st));
                }
            }
            return;
        }
        if (pr.index) return;
        if (menu_.keyboard().consume(ui::dik::Escape)) shopperEventsBack(menu_);
    }

private:
    int x(int rid) const { return static_cast<int>(ref(rid).x0); }
    int y(int rid) const { return static_cast<int>(ref(rid).y0); }
    const game::Event* event()
    {
        auto* c = careerOf(menu_);
        const int i = hub().shopperEvent;
        if (!c || i < 0 || i >= static_cast<int>(c->profile().events.size())) return nullptr;
        return &c->profile().events[static_cast<std::size_t>(i)];
    }

    int cls_ = -1; // +0x384
    bool nomoney_ = false, yousure_ = false; // +0x390, +0x394
};

// ---------------------------------------------------------------------------------------------------- 0x15 Hot Rod tour

class ShopperHotRod final : public Screen {
public:
    explicit ShopperHotRod(MenuSystem& m)
        : Screen(m, sid::ShopperHotRod, "menu\\shopper_hr\\shopper_hr_background.jpg", "menu\\shopper_hr\\shopper_hr_hit.tga",
                 "menu\\shopper_hr\\shopper_hr_ref.tga")
    {
    }

    void enter() override // 00451360
    {
        load();
        auto& h = hub();
        h.shopperFrom = -1;
        nomoney_ = yousure_ = paint_ = false;
        addStatic("menu\\shopper_hr\\shopper_hr_events_roll.jpg", 2);
        addStatic("menu\\shopper_hr\\shopper_hr_check.jpg", 7);
        addStatic("menu\\shopper_hr\\shopper_hr_stamp.tga", 4, 0, 0, true);
        addStatic("menu\\shopper_hr\\shopper_hr_this_weekend.JPG", 3);
        addStatic("menu\\shopper_hr\\shopper_hr_two_weeks.JPG", 3);
        addStatic("menu\\shopper_hr\\shopper_hr_three_weeks.JPG", 3);
        addPopup("menu\\shopper_events\\shopper_events_nomoney_popup.JPG", &nomoney_, 0, kPopupX, kPopupY);
        addPopup("menu\\shopper_events\\shopper_events_areyousure_popup.JPG", &yousure_, 1, kPopupX, kPopupY);
        addPopup("menu\\shopper_hr\\shopper_hr_paintjob_popup.JPG", &paint_, 0, kPopupX, kPopupY);
        addRollover("menu\\shopper_hr\\shopper_hr_autodeals_roll.jpg", 0, 0xff000000);
        addRollover("menu\\shopper_hr\\shopper_hr_autoparts_roll.jpg", 1, 0xfc000000);
        addRollover("menu\\shopper_hr\\shopper_hr_register_roll.jpg", 0x0b, 0xec000000);
        addRollover("menu\\shopper_hr\\shopper_hr_back_roll.jpg", 0x0a, 0xf0000000);
        event_ = -1;
        auto* c = careerOf(menu_);
        if (menu_.initialising() || !c) return;
        const auto& ev = c->profile().events;
        const std::uint32_t w = currentWeek(menu_);
        for (std::size_t i = 0; i < ev.size(); ++i)
            if (ev[i].week >= w && ev[i].title == 0) {
                event_ = static_cast<int>(i);
                break;
            }
        if (event_ < 0) core::log::error("Could not find Hot Rod American Drag event!"); // original asserts
    }

    void drawStatics() override // 00450b80
    {
        drawElement(0);
        drawElement(1);
        if (const auto* e = event()) {
            if (e->registered) drawElement(2);
            const std::uint32_t w = currentWeek(menu_);
            if (e->week < w) print(0, static_cast<int>(ref(3).x0), static_cast<int>(ref(3).y0), std::format("Week: {}", w));
            else if (e->week < w + 3) drawElement(3 + static_cast<int>(e->week - w));
        }
        Screen::drawStatics();
    }

    void frame(std::uint32_t) override // 00450e70
    {
        auto* c = careerOf(menu_);
        if (!event() || !c) return;
        auto put = [&](int rid, const std::string& s) {
            print(0, static_cast<int>(ref(rid).x0) + 4, static_cast<int>(ref(rid).y0) + 4, s);
        };
        put(9, std::format("${}", c->profile().money));
        put(4, std::format("${}", game::eventTable(4, 0)));
        put(5, std::format("${}", 2 * game::eventTable(4, 0)));
        if (const auto* car = c->profile().currentCar()) put(8, std::format("{:4.2f}", car->bestET));
        put(6, std::format("${}", game::eventTable(4, 1)));
    }

    void hover(std::uint32_t key, int dx, int dy) override // 00451160: popups first
    {
        drawPopup();
        if (!popupBlocking()) Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 00451190
    {
        if (nomoney_ || yousure_ || paint_) return;
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 0: menu_.switchTo(sid::ShopperCars); break;
        case 1: menu_.switchTo(sid::ShopperParts); break;
        case 0x0a: back(); break;
        case 0x0b: {
            const auto* e = event();
            auto* c = careerOf(menu_);
            if (!e || !c || e->registered) break;
            const auto cal = game::calendarOf(c->profile().hours);
            int fee = game::eventTable(4, 0);
            if (e->week == cal.week && cal.day > 5) fee *= 2;
            const auto* car = c->profile().currentCar();
            if (!car || car->gloss < 2) paint_ = true; // sub-10 s best time on the page is NOT checked
            else if (fee <= c->profile().money) yousure_ = true;
            else nomoney_ = true;
            break;
        }
        default: break;
        }
    }

    void update() override // 004515a0
    {
        const auto pr = popupInput();
        if (pr.answered) {
            if (pr.index == 2 && pr.yes) {
                menu_.playSoundIfIdle(snd::RubberStamp);
                if (auto* c = careerOf(menu_)) {
                    const auto st = c->registerEvent(event_, 4);
                    if (st != game::Status::Ok) core::log::warn("shopper: tour register: {}", game::statusName(st));
                }
            }
            return;
        }
        if (pr.index) return;
        if (menu_.keyboard().consume(ui::dik::Escape)) back();
    }

private:
    // Shopper_EventsBack (0x451660)(this) reads this screen's own +0x388, which enter set to the tour event: a tour registered on
    // race day (calendar skip / map) goes straight to the dragstrip.
    void back()
    {
        hub().shopperEvent = event_;
        shopperEventsBack(menu_);
    }

    const game::Event* event()
    {
        auto* c = careerOf(menu_);
        if (!c || event_ < 0 || event_ >= static_cast<int>(c->profile().events.size())) return nullptr;
        return &c->profile().events[static_cast<std::size_t>(event_)];
    }

    int event_ = -1; // own +0x388 (enter: the next tour event)
    bool nomoney_ = false, yousure_ = false, paint_ = false;
};

} // namespace

std::unique_ptr<Screen> makeShopperCars(MenuSystem& m) { return std::make_unique<ShopperCars>(m); }
std::unique_ptr<Screen> makeShopperParts(MenuSystem& m) { return std::make_unique<ShopperParts>(m); }
std::unique_ptr<Screen> makeShopperEvents(MenuSystem& m) { return std::make_unique<ShopperEvents>(m); }
std::unique_ptr<Screen> makeShopperHotRod(MenuSystem& m) { return std::make_unique<ShopperHotRod>(m); }

} // namespace hr::career_ui
