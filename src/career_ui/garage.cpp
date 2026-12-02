// Garage 0x0c (docs/re/screens/garage.md): shelf, installed-part grid with drag & drop install/uninstall, part
// stats, car stats, sell part / sell car, car select and the rotating 3D car.
#include <array>
#include <format>
#include <map>

#include <glm/gtc/matrix_transform.hpp>

#include "career_ui/garage_internal.h"
#include "core/vfs.h"
#include "race/race_mode.h"
#include "race/setup.h"

namespace hr::career_ui {

namespace {

namespace sid = ui::screen_id;

constexpr std::array<int, 14> kShelfRid = {7, 8, 9, 10, 11, 12, 13, 18, 19, 20, 21, 22, 23, 24}; // k_GarageShelfRids (0x48bb4c)
constexpr std::array<std::uint8_t, 14> kShelfKey = {0xf4, 0xf0, 0xec, 0xe8, 0xe4, 0xe0, 0xdc,
                                                    0xd4, 0xd0, 0xcc, 0xc8, 0xc4, 0xc0, 0xbc};
constexpr std::array<int, 7> kStatRid = {4, 6, 14, 15, 17, 25, 26};
constexpr int kSelect = 0, kNoDurable = 1, kBroken = 2, kVoice = 6; // element indices (icons follow from 10 = +0x3e0)
constexpr int kDropLine = 246; // REF[27].y0

class GarageScreen final : public ui::Screen {
public:
    explicit GarageScreen(ui::MenuSystem& m)
        : Screen(m, sid::Garage, "menu\\garage\\garage_background.jpg", "menu\\garage\\garage_hit.tga",
                 "menu\\garage\\garage_ref.tga"),
          stage_(m)
    {
    }

    void enter() override // 0043df80
    {
        load();
        sel_ = -1;
        page_ = 0;
        dragging_ = false;
        sellPart_ = sellCar_ = onBlocks_ = false;
        cooldown_ = 0;
        auto* c = career();
        if (c && !menu_.initialising()) c->enterGarage(); // Career_CollectPartIcons (0x461e60) side effect
        addStatic("menu\\garage\\garage_select.tga", 2, 0, 0, true);
        addStatic("menu\\garage\\garage_no_durable.tga", 2, 0, 0, true);
        addStatic("menu\\garage\\garage_broken.tga", 2, 0, 0, true);
        addStatic("menu\\garage\\garage_body_block.jpg", 27);
        addStatic("menu\\garage\\garage_chassis_block.jpg", 27);
        addStatic("menu\\garage\\garage_engine_block.jpg", 27);
        addStatic("menu\\generic\\voicetip.jpg", 2);
        addPopup("menu\\garage\\garage_sellparts_popup.jpg", &sellPart_, 1, 212, 194);
        addPopup("menu\\garage\\garage_sellcar_popup.jpg", &sellCar_, 1, 212, 194);
        addPopup("menu\\garage\\garage_onblocks_popup.jpg", &onBlocks_, 0, 212, 194);
        icons_.clear();
        if (c) { // Career_CollectPartIcons (0x461e60): unique icons of the shelf, then of the current car's installed parts
            auto addIcon = [&](const game::Part& p) {
                const auto* pd = p.info(c->data());
                if (!pd || icons_.contains(pd->graphic)) return;
                icons_[pd->graphic] = addStatic("images\\" + pd->graphic, 0);
            };
            for (const auto& p : c->profile().shelf) addIcon(p);
            if (const auto* car = c->profile().currentCar())
                for (const auto& p : car->parts) addIcon(p);
        }
        addRollover("menu\\garage\\garage_sellparts_roll.JPG", 0, 0xfc000000);
        addRollover("menu\\generic\\voicetip_roll.JPG", 2, 0xff000000);
        addRollover("menu\\garage\\garage_shelf_uparrow_roll.JPG", 5, 0xd8000000);
        addRollover("menu\\garage\\garage_shelf_downarrow_roll.JPG", 16, 0xb8000000);
        addRollover("menu\\garage\\garage_sellcar_roll.JPG", 28, 0xf8000000);
        addRollover("menu\\garage\\garage_parts_store_roll.JPG", 29, 0x94000000);
        addRollover("menu\\garage\\garage_carselect_leftarrow_roll.JPG", 30, 0x90000000);
        addRollover("menu\\garage\\garage_carselect_rightarrow_roll.JPG", 31, 0x8c000000);
        addRollover("menu\\garage\\garage_paintshop_roll.JPG", 38, 0x74000000);
        addRollover("menu\\garage\\garage_shopper_roll.JPG", 40, 0x70000000);
        addRollover("menu\\garage\\garage_calendar_roll.JPG", 46, 0x44000000);
        addRollover("menu\\garage\\garage_race_roll.JPG", 62, 0x38000000);
        addRollover("menu\\garage\\garage_profiles_roll.JPG", 63, 0x48000000);
        addRollover("menu\\garage\\garage_viewcar_roll.JPG", 64, 0x40000000);
        addRollover("menu\\garage\\garage_testrack_roll.JPG", 65, 0x3c000000);
        const auto* car = c ? c->profile().currentCar() : nullptr;
        shownClock_ = c ? c->profile().hours : 0;
        shownHours_ = car ? car->hoursWorked : 0;
        if (menu_.initialising()) return;
        stage_.unload();
        if (car) stage_.load(*c, *car);
        if (menu_.claimVoiceTip(12)) { // g_VoiceTipPlayed_Garage (0x4a0dbc)
            menu_.playSound(gsnd::GarageTip);
        }
    }

    void leave() override { stage_.unload(); }

    void drawStatics() override // 0043ad40
    {
        if (tab_ < 0 || tab_ > 2) {
            tab_ = 0;
            sel_ = -1;
        }
        drawAt(tab_ == 0 ? 5 : tab_ == 1 ? 3 : 4, 27);
        auto* c = career();
        if (!c) return;
        if (!popupOpen()) dragDrop();
        const auto& shelf = c->profile().shelf;
        for (int i = 0; i < 14; ++i) {
            const auto k = static_cast<std::size_t>(page_ * 14 + i);
            if (k >= shelf.size()) break;
            if (dragging_ && sel_ == i) continue;
            drawPart(shelf[k], ref(kShelfRid[static_cast<std::size_t>(i)]).x0, ref(kShelfRid[static_cast<std::size_t>(i)]).y0, true);
        }
        if (const auto* car = c->profile().currentCar()) {
            const auto& slots = c->data().slots;
            for (std::size_t s = 0; s < slots.size(); ++s) {
                if (static_cast<int>(slots[s].category) != tab_) continue;
                const int k = car->findSlotPart(c->data(), static_cast<int>(s));
                if (k < 0 || (dragging_ && sel_ == static_cast<int>(s) + 14)) continue;
                drawPart(car->parts[static_cast<std::size_t>(k)], ref(slots[s].ui4).x0, ref(slots[s].ui4).y0, blink_ > 0.5);
            }
        }
        if (sel_ != -1) {
            const int rid = sel_ < 14 ? kShelfRid[static_cast<std::size_t>(sel_)] : c->data().slots[static_cast<std::size_t>(sel_ - 14)].ui4;
            drawAt(kSelect, rid);
        }
        if (dragging_)
            if (const auto* p = selectedPart())
                drawPart(*p, static_cast<std::uint32_t>(menu_.mouseX() - grabX_), static_cast<std::uint32_t>(menu_.mouseY() - grabY_), true);
        drawAt(kVoice, 2);
        Screen::drawStatics();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 0043d330
    {
        if (popupOpen() || dragging_) return;
        Screen::hover(key, dx, dy);
    }

    void frame(std::uint32_t) override // 0043c130
    {
        auto* c = career();
        const double dt = menu_.frameDt();
        if (c && menu_.rightClicked() && !popupOpen()) // Garage_OnRightClickDescription (0x43ee40)
            if (const int s = installedSlotAt(menu_.mouseX(), menu_.mouseY()); s >= 0) {
                sel_ = s + 14;
                desc_ = true;
            }
        blink_ += dt;
        if (blink_ > 1.0) blink_ = 0;
        cooldown_ = dragging_ ? 0.2 : std::max(0.0, cooldown_ - dt);
        tick_ += dt;
        const auto* car = c ? c->profile().currentCar() : nullptr;
        if (tick_ > 0.3) {
            tick_ = 0;
            if (c && shownClock_ < c->profile().hours) {
                ++shownClock_;
                menu_.playSound(gsnd::KeyHit);
            }
            if (car && shownHours_ < car->hoursWorked) ++shownHours_;
        }
        if (c && car) {
            const auto ro = carReadout(*c, *car);
            print(2, rx(37) + 4, ry(37) + 4, car->nameStr());
            print(0, rx(51), ry(51), car->bestET <= 90.0 ? std::format("{:4.2f}", car->bestET) : "--.--");
            print(0, rx(52), ry(52), std::format("{}hp", ro.hp));
            print(0, rx(57), ry(57), game::handlingLabel(ro.traction));
            print(0, rx(58), ry(58), std::format("{}", c->profile().totalRespect(c->data())));
            print(0, rx(59), ry(59), std::format("${}", game::carValue(c->data(), *car)));
            print(0, rx(61), ry(61), std::format("{:4.2f}mph", car->bestMPH));
        }
        print(0, rx(60), ry(60), std::format("{}", shownHours_));
        const auto cal = game::calendarOf(shownClock_);
        print(0, rx(1), ry(1), std::format("Week {} Day {} Hour {}", cal.week + 1, cal.day + 1, cal.hour + 1));
        print(0, rx(3) + 4, ry(3) + 4, std::format("${}", c ? c->profile().money : 0));
        if (c && sel_ != -1) partStats(*c);
        stage_.clearViewport(ref(39));
        drawPopup();
        popupBlocking(); // hovered Yes/No roll
    }

    void click(std::uint32_t key) override // 0043d360
    {
        if (popupOpen() || dragging_ || cooldown_ > 0) return;
        if (genericClick(key)) return;
        auto* c = career();
        if (!c) return;
        if (const int s = installedSlotByKey(key); s >= 0) {
            sel_ = s + 14;
            desc_ = false;
            return;
        }
        switch (key >> 24) {
        case 0xb4: tab_ = 1, sel_ = -1; return;
        case 0xb0: tab_ = 2, sel_ = -1; return;
        case 0xac: tab_ = 0, sel_ = -1; return;
        default: break;
        }
        if (const int s = shelfSlotByKey(key); s >= 0) {
            sel_ = s;
            return;
        }
        const int idx = elementByKey(key);
        if (idx < 0) return;
        const auto* car = c->profile().currentCar();
        const bool mp = menu_.services().gameMode == 3;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 0: sellPartAsk(); break;
        case 2: menu_.playSound(gsnd::GarageTip); break;
        case 5:
            if (page_ > 0) --page_;
            break;
        case 16:
            if ((page_ + 1) * 14 < static_cast<int>(c->profile().shelf.size())) ++page_;
            break;
        case 28:
            if (car) sellCar_ = true;
            break;
        case 29: go(sid::PartStore); break;
        case 30:
            c->prevCar();
            if (c->profile().cars.size() >= 2) menu_.switchTo(sid::Garage);
            break;
        case 31:
            c->nextCar();
            if (c->profile().cars.size() >= 2) menu_.switchTo(sid::Garage);
            break;
        case 38:
            menu_.stopSound(gsnd::GarageTip);
            if (!car) break;
            stage_.unload();
            menu_.switchTo(sid::PaintShop);
            break;
        case 40: go(sid::ShopperCars); break;
        case 46: go(sid::Calendar); break;
        case 62:
            menu_.stopSound(gsnd::GarageTip);
            if (mp) {
                menu_.switchTo(sid::MultiLobby);
            } else if (car && c->raceable(*car)) {
                menu_.switchTo(sid::Map);
            } else if (car) {
                onBlocks_ = true;
            }
            break;
        case 63: go(sid::Profile); break;
        case 64: // VIEW CAR: SHOWROOM.LVL, mode 4, leave the menus
            menu_.stopSound(gsnd::GarageTip);
            if (mp || !car || !menu_.services().vfs) break;
            {
                auto s = race::showroomSetup(*c, *menu_.services().vfs, *car);
                s.level = "SHOWROOM.LVL";
                race::setPendingRace(std::move(s));
            }
            menu_.services().gameMode = 4;
            menu_.requestRace();
            break;
        case 65: // TEST TRACK: TRACK_TEST_00.LVL, mode 1, via the last-minute tweaks
            menu_.stopSound(gsnd::GarageTip);
            if (mp || !car) break;
            if (!c->raceable(*car)) {
                onBlocks_ = true;
                break;
            }
            if (const auto* vfs = menu_.services().vfs) {
                race::RaceSetup s;
                s.type = game::RaceType::TestTrack;
                s.location = 0;
                s.level = "TRACK_TEST_00.LVL";
                s.player = race::carSpec(*c, *car);
                s.carStats = race::loadCarStats(*vfs);
                race::setPendingRace(std::move(s));
            }
            menu_.services().gameMode = 1;
            menu_.switchTo(sid::LastMinute);
            break;
        default: break;
        }
    }

    void update() override // 0043e4c0
    {
        const auto pr = popupInput();
        auto* c = career();
        if (pr.answered) {
            if (pr.yes && c && pr.index == 1) { // Garage_SellShelfPart (0x43ed20) YES
                const int k = page_ * 14 + sel_;
                if (sel_ >= 0 && sel_ < 14) c->sellShelfPart(k);
                sel_ = -1;
            } else if (pr.yes && c && pr.index == 2) { // Career_SellCurrentCar (0x460c40)
                c->sellCurrentCar();
                menu_.switchTo(sid::Garage);
            }
            return;
        }
        if (pr.index != 3 && menu_.keyboard().consume(ui::dik::Escape)) { // Yes/No popups do not swallow Esc
            stage_.unload();
            menu_.stopSound(gsnd::GarageTip); // Garage_OnBack (0x43e560)
            menu_.switchTo(menu_.services().gameMode == 3 ? sid::MultiLobby : sid::Profile);
        }
    }

    void render3D() override // 0043eef0
    {
        if (!stage_.loaded()) return;
        stage_.rotation = glm::rotate(glm::mat4(1.0f), static_cast<float>(menu_.frameDt()), glm::vec3(0, 1, 0)) * stage_.rotation;
        // Garage apitrace: VIEWPORT X605 Y419 363x272 of the 1024x768 back buffer (= 800x600 canvas * 0.78125).
        constexpr float k = static_cast<float>(ui::kCanvasW) / 1024.0f;
        stage_.render(605.0f * k, 419.0f * k, 363.0f * k, 272.0f * k);
    }

private:
    game::Career* career() { return menu_.services().career; }
    int rx(int rid) const { return static_cast<int>(ref(rid).x0); }
    int ry(int rid) const { return static_cast<int>(ref(rid).y0); }
    void drawAt(int element, int rid) { drawElementAt(element, rx(rid), ry(rid)); }
    bool popupOpen() const { return sellPart_ || sellCar_ || onBlocks_; }
    void go(int screen)
    {
        menu_.stopSound(gsnd::GarageTip);
        menu_.switchTo(screen);
    }

    // Icon + durability overlay (no_durable / broken); `overlay` false hides the overlay (blink phase).
    void drawPart(const game::Part& p, std::uint32_t x, std::uint32_t y, bool overlay)
    {
        const auto* pd = p.info(career()->data());
        if (!pd) return;
        if (auto it = icons_.find(pd->graphic); it != icons_.end())
            drawElementAt(it->second, static_cast<int>(x), static_cast<int>(y));
        if (!overlay) return;
        if (p.cur == 0) drawElementAt(kBroken, static_cast<int>(x), static_cast<int>(y));
        else if (p.cur < 10 && static_cast<double>(p.cur) / pd->dura <= 0.2)
            drawElementAt(kNoDurable, static_cast<int>(x), static_cast<int>(y));
    }

    int installedSlotByKey(std::uint32_t key)
    {
        auto* c = career();
        if (!c || key == 0) return -1;
        const auto& slots = c->data().slots;
        for (std::size_t s = 0; s < slots.size(); ++s)
            if (static_cast<int>(slots[s].category) == tab_ && slots[s].ui6 == key) return static_cast<int>(s);
        return -1;
    }
    int installedSlotAt(int x, int y) { return installedSlotByKey(pickKeyAt(x, y)); }
    static int shelfSlotByKey(std::uint32_t key)
    {
        for (std::size_t i = 0; i < kShelfKey.size(); ++i)
            if (key >> 24 == kShelfKey[i] && (key & 0xffffff) == 0) return static_cast<int>(i);
        return -1;
    }

    const game::Part* selectedPart()
    {
        auto* c = career();
        if (!c || sel_ < 0) return nullptr;
        if (sel_ < 14) {
            const auto k = static_cast<std::size_t>(page_ * 14 + sel_);
            return k < c->profile().shelf.size() ? &c->profile().shelf[k] : nullptr;
        }
        const auto* car = c->profile().currentCar();
        if (!car) return nullptr;
        const int k = car->findSlotPart(c->data(), sel_ - 14);
        return k < 0 ? nullptr : &car->parts[static_cast<std::size_t>(k)];
    }

    void dragDrop() // drawStatics §6a
    {
        auto* c = career();
        const int mx = menu_.mouseX(), my = menu_.mouseY();
        if (menu_.leftHeld() && !dragging_) {
            const std::uint32_t key = pickKeyAt(mx, my);
            if (const int s = installedSlotByKey(key); s >= 0) {
                sel_ = s + 14;
                desc_ = false;
            } else if (const int i = shelfSlotByKey(key); i >= 0) {
                sel_ = i;
                desc_ = false;
            } else {
                return;
            }
            dragging_ = true;
            for (const auto& h : hits()) // cpMenu::findElementByPickKey (0x42feb0): grab offset from the HIT rect's top-left
                if (h.contains(mx, my)) {
                    grabX_ = mx - static_cast<int>(h.x0);
                    grabY_ = my - static_cast<int>(h.y0);
                    break;
                }
            return;
        }
        if (menu_.leftHeld() || !dragging_) return;
        dragging_ = false;
        if (sel_ >= 0 && sel_ < 14) {
            if (my >= kDropLine) install(*c);
            else if (ref(0).contains(mx, my)) sellPartAsk();
        } else if (sel_ >= 14 && my <= kDropLine) {
            if (c->uninstallSlot(sel_ - 14) == game::Status::Ok) {
                menu_.playSoundIfIdle(gsnd::WorkOnIt);
                sel_ = -1;
            }
        }
    }

    void install(game::Career& c) // Garage_InstallOrUninstallPart (0x43e5a0) shelf -> car
    {
        const int k = page_ * 14 + sel_;
        if (k >= static_cast<int>(c.profile().shelf.size()) || !c.profile().currentCar()) return;
        if (const auto* pd = c.profile().shelf[static_cast<std::size_t>(k)].info(c.data()); pd && pd->slot >= 0)
            tab_ = static_cast<int>(c.data().slots[static_cast<std::size_t>(pd->slot)].category);
        if (c.installShelfPart(k) != game::Status::Ok) return;
        menu_.playSoundIfIdle(gsnd::WorkOnIt);
        sel_ = -1;
    }

    void sellPartAsk() // Garage_SellShelfPart (0x43ed20) (ask)
    {
        auto* c = career();
        if (sel_ == -1 || !c) return;
        if (sel_ >= 14) {
            sel_ = -1;
            return;
        }
        if (page_ * 14 + sel_ < static_cast<int>(c->profile().shelf.size())) sellPart_ = true;
    }

    void partStats(game::Career& c) // frame: PART STATS panel
    {
        const auto* p = desc_ ? nullptr : selectedPart();
        if (!desc_ && !p && sel_ >= 14) desc_ = true;
        if (p) {
            const auto* pd = p->info(c.data());
            if (!pd) return;
            auto line = [&](int rid, const std::string& s) { print(0, rx(rid) + 4, ry(rid), s); };
            line(4, pd->name);
            line(6, pd->desc[0]);
            if (!pd->desc[1].empty()) line(14, pd->desc[1]);
            if (!pd->desc[2].empty()) line(15, pd->desc[2]);
            line(17, std::format("InstallTime: {:3.1f} hours", pd->install));
            line(25, std::format("Value: ${}", game::partSellValue(*pd, p->cur)));
            line(26, std::format("Durability: {} of {}", p->cur, pd->dura));
            return;
        }
        if (desc_ && sel_ >= 14) {
            const auto& d = c.data().slots[static_cast<std::size_t>(sel_ - 14)].desc;
            for (std::size_t i = 0; i < d.size() && i < kStatRid.size(); ++i) print(0, rx(kStatRid[i]), ry(kStatRid[i]), d[i]);
        }
    }

    CarStage stage_;
    std::map<std::string, int> icons_; // PART_GRAPHIC -> element (part +0x70 + 0x3e0)
    int tab_ = 0;                      // +0x400 (persists between visits)
    int sel_ = -1;                     // +0x3dc
    int page_ = 0;                     // +0x3e2
    bool desc_ = false;                // +0x430
    bool dragging_ = false;            // +0x414
    int grabX_ = 0, grabY_ = 0;
    bool sellPart_ = false, sellCar_ = false, onBlocks_ = false; // +0x404 / +0x408 / +0x40c
    double blink_ = 0, cooldown_ = 0, tick_ = 0;                // +0x3e8 / +0x418 / +0x3f8
    std::uint32_t shownClock_ = 0, shownHours_ = 0;              // +0x3f0 / +0x3f4
};

} // namespace

std::unique_ptr<ui::Screen> makeGarage(ui::MenuSystem& m) { return std::make_unique<GarageScreen>(m); }

} // namespace hr::career_ui
