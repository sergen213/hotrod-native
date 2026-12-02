// Street racing map 0x09 (docs/re/screens/map.md). Locations unlock with the respect tier (profile +0x158).
#include "career_ui/hub_internal.h"

namespace hr::career_ui {

namespace {

// pick-key byte -> location#, element order of the first five statics.
int locationOfKey(std::uint32_t key)
{
    switch (key >> 24) {
    case 0xf8: return 0;
    case 0xf0: return 1;
    case 0xf4: return 2;
    case 0xfc: return 3;
    case 0xff: return 4;
    default: return -1;
    }
}

class MapScreen final : public Screen {
public:
    explicit MapScreen(MenuSystem& m)
        : Screen(m, sid::Map, "menu\\map\\map_background.jpg", "menu\\map\\map_hit.tga", "menu\\map\\map_ref.tga")
    {
    }

    void enter() override // 00441c10
    {
        load();
        auto* c = menu_.services().career;
        unlocked_ = c ? c->selectableLocations() : 1;
        raceDay_ = c && c->isRaceDay();
        addStatic("menu\\map\\map_countryroad.jpg", 0);
        addStatic("menu\\map\\map_officepark.jpg", 5);
        addStatic("menu\\map\\map_mainstreet.jpg", 8);
        addStatic("menu\\map\\map_river.jpg", 1);
        addStatic("menu\\map\\map_lake.jpg", 3);
        addStatic("menu\\map\\map_dragstrip.jpg", 7);
        addStatic("menu\\map\\map_raceday.jpg", 4);
        addStatic("menu\\generic\\voicetip.jpg", 2);
        addRollover("menu\\generic\\voicetip_roll.jpg", 2, 0xe4000000);
        addRollover("menu\\map\\map_countryroad_roll.jpg", 0, 0xf8000000);
        addRollover("menu\\map\\map_officepark_roll.jpg", 5, 0xf0000000);
        addRollover("menu\\map\\map_mainstreet_roll.jpg", 8, 0xf4000000);
        addRollover("menu\\map\\map_river_roll.jpg", 1, 0xfc000000);
        addRollover("menu\\map\\map_lake_roll.jpg", 3, 0xff000000);
        addRollover("menu\\map\\map_dragstrip_roll.jpg", 7, 0xec000000);
        addRollover("menu\\map\\map_back_roll.jpg", 9, 0xe8000000);
        if (menu_.claimVoiceTip(9)) { // g_VoiceTipPlayed_RaceMap (0x4a0db0)
            menu_.playSound(snd::StartingRaceTip);
        }
    }

    void drawStatics() override // 004411b0
    {
        drawElement(7);
        for (int i = 0; i < unlocked_ && i < 5; ++i) drawElement(i);
        drawElement(5);
        if (raceDay_) drawElement(6);
        Screen::drawStatics();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 00441400
    {
        const int loc = locationOfKey(key);
        if (loc >= unlocked_) return;
        Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 004416a0
    {
        if (genericClick(key)) return;
        if (locationOfKey(key) >= unlocked_) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (const int rid = elements()[static_cast<std::size_t>(idx)].rid) {
        case 0: case 5: case 8: case 1: case 3: {
            hub().track = rid == 0 ? 0 : rid == 5 ? 1 : rid == 8 ? 2 : rid == 1 ? 3 : 4;
            menu_.stopSound(snd::StartingRaceTip);
            menu_.switchTo(sid::Racers);
            break;
        }
        case 2: menu_.playSound(snd::StartingRaceTip); break;
        case 7: dragStrip(); break;
        case 9: back(); break;
        default: break;
        }
    }

    void update() override // 00441b90
    {
        auto& kb = menu_.keyboard();
        if (kb.consume(ui::dik::Escape)) {
            back();
        } else if (kb.consume(ui::dik::Enter)) {
            // Map_DebugStartRace (0x441bf0): leftover debug shortcut, sets g_RaceStartRequested (0x4a0354) without configuring a track [INFERENCE].
            menu_.stopSound(snd::StartingRaceTip);
            menu_.requestRace();
        }
    }

private:
    void back()
    {
        menu_.stopSound(snd::StartingRaceTip);
        menu_.switchTo(sid::Garage);
    }

    void dragStrip()
    {
        if (!raceDay_) {
            menu_.switchTo(sid::Calendar);
            return;
        }
        menu_.stopSound(snd::StartingRaceTip);
        hub().track = 5;
        auto* c = menu_.services().career;
        if (!c) return;
        const int k = c->eventIndexForWeek(game::calendarOf(c->profile().hours).week);
        if (k < 0) return;
        const auto& e = c->profile().events[static_cast<std::size_t>(k)];
        if (!e.registered) {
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
        if (e.title != 0 || (car && car->gloss > 1)) startDragEvent(menu_, static_cast<int>(e.bracket));
    }

    int unlocked_ = 1;     // +0x384
    bool raceDay_ = false; // +0x388
};

} // namespace

std::unique_ptr<Screen> makeMap(MenuSystem& m) { return std::make_unique<MapScreen>(m); }

} // namespace hr::career_ui
