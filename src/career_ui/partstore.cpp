// Parts store "Parts Palace" 0x11 (docs/re/screens/partstore.md).
#include <array>
#include <format>
#include <vector>

#include "career_ui/garage_internal.h"

namespace hr::career_ui {

namespace {

namespace sid = ui::screen_id;

// Column 0 BODY (category 1), 1 CHASSIS (2), 2 ENGINE (0).
constexpr std::array<std::array<std::uint8_t, 5>, 3> kRowKey = {{{0xff, 0xf4, 0xdc, 0xd0, 0xb8},
                                                                 {0xfc, 0xec, 0xd8, 0xc8, 0xb4},
                                                                 {0xf8, 0xe4, 0xd4, 0xc0, 0xb0}}};
constexpr std::array<std::array<int, 5>, 3> kIconRid = {{{1, 10, 16, 25, 31}, {3, 12, 18, 27, 33}, {5, 14, 20, 29, 35}}};
constexpr std::array<std::array<int, 5>, 3> kTextRid = {{{2, 11, 17, 26, 32}, {4, 13, 19, 28, 34}, {6, 15, 21, 30, 36}}};
constexpr std::array<game::Category, 3> kColumnCat = {game::Category::Body, game::Category::Chassis, game::Category::Engine};
constexpr int kVoice = 0, kSelect = 1, kFirstIcon = 4;

class PartStoreScreen final : public ui::Screen {
public:
    explicit PartStoreScreen(ui::MenuSystem& m)
        : Screen(m, sid::PartStore, "menu\\partstore\\parts_background.jpg", "menu\\partstore\\parts_hit.tga",
                 "menu\\partstore\\parts_ref.tga")
    {
    }

    void enter() override // 0044a090
    {
        load();
        scroll_ = {0, 0, 0};
        noMoney_ = sure_ = false;
        timer_ = 0.3;
        addStatic("menu\\generic\\voicetip.jpg", 0);
        addStatic("menu\\generic\\garage_select.tga", 2, 0, 0, true);
        addPopup("menu\\partstore\\parts_nomoney_popup.JPG", &noMoney_, 0, 212, 194);
        addPopup("menu\\partstore\\parts_areyousure_popup.JPG", &sure_, 1, 212, 194);
        for (auto& l : lists_) l.clear();
        if (const auto* c = career()) {
            const auto& d = c->data();
            for (std::size_t i = 0; i < d.parts.size(); ++i) { // Parts_GetIconPaths (0x45da50): part i -> element 4 + i
                addStatic("images\\" + d.parts[i].graphic, 0);
                const int slot = d.parts[i].slot;
                if (slot < 0) continue;
                for (std::size_t col = 0; col < 3; ++col)
                    if (d.slots[static_cast<std::size_t>(slot)].category == kColumnCat[col]) lists_[col].push_back(static_cast<int>(i));
            }
        }
        addRollover("menu\\partstore\\parts_body_uparrow.jpg", 7, 0xf0000000);
        addRollover("menu\\partstore\\parts_body_dnarrow.jpg", 22, 0xcc000000);
        addRollover("menu\\partstore\\parts_chassis_uparrow.jpg", 8, 0xe8000000);
        addRollover("menu\\partstore\\parts_chassis_dnarrow.jpg", 23, 0xc4000000);
        addRollover("menu\\partstore\\parts_engine_uparrow.jpg", 9, 0xe0000000);
        addRollover("menu\\partstore\\parts_engine_dnarrow.jpg", 24, 0xbc000000);
        addRollover("menu\\partstore\\parts_back_roll.jpg", 37, 0xac000000);
        addRollover("menu\\generic\\voicetip_roll.jpg", 0, 0xa8000000);
        if (menu_.claimVoiceTip(17)) { // g_VoiceTipPlayed_PartsStore (0x4a0dd0)
            menu_.playSound(gsnd::PartsTip);
        }
    }

    void drawStatics() override // 00449060
    {
        drawAt(kVoice, 0);
        auto* c = career();
        if (c) {
            const auto& parts = c->data().parts;
            for (std::size_t col = 0; col < 3; ++col)
                for (std::size_t row = 0; row < 5; ++row) {
                    const auto k = static_cast<std::size_t>(scroll_[col]) + row;
                    if (k >= lists_[col].size()) break;
                    const auto def = static_cast<std::size_t>(lists_[col][k]);
                    drawAt(kFirstIcon + static_cast<int>(def), kIconRid[col][row]);
                    const int t = kTextRid[col][row];
                    print(1, rx(t) + 4, ry(t) + 4, parts[def].name);
                    print(1, rx(t) + 4, ry(t) + 16, std::format("${}", parts[def].cost));
                }
        }
        if (sel_ >= 0) {
            const int col = sel_ / 5 == 1 ? 1 : sel_ / 5 == 2 ? 2 : 0;
            drawAt(kSelect, kIconRid[static_cast<std::size_t>(col)][static_cast<std::size_t>(sel_ % 5)]);
        }
        print(0, rx(38) + 4, ry(38) + 4, std::format("${}", c ? c->profile().money : 0));
        drawPopup();
        Screen::drawStatics();
    }

    void hover(std::uint32_t key, int dx, int dy) override // 004498a0
    {
        if (popupBlocking()) return;
        if (!menu_.leftHeld() && !menu_.padClickHeld()) {
            timer_ = 0.3;
        } else {
            timer_ += menu_.frameDt();
            if (timer_ > 0.15) {
                timer_ = 0;
                scroll(key);
            }
        }
        Screen::hover(key, dx, dy);
    }

    void click(std::uint32_t key) override // 00449a60
    {
        if (noMoney_ || sure_) return;
        for (int col = 0; col < 3; ++col)
            for (int row = 0; row < 5; ++row)
                if (key >> 24 == kRowKey[static_cast<std::size_t>(col)][static_cast<std::size_t>(row)] && (key & 0xffffff) == 0) {
                    const int k = col * 5 + row;
                    if (k != sel_) sel_ = k;
                    else purchase();
                    return;
                }
        if (genericClick(key)) return;
        const int idx = elementByKey(key);
        if (idx < 0) return;
        switch (elements()[static_cast<std::size_t>(idx)].rid) {
        case 0: menu_.playSound(gsnd::PartsTip); break;
        case 37: back(); break;
        default: break;
        }
    }

    void update() override // 0044a3f0
    {
        const auto pr = popupInput();
        if (pr.answered) {
            if (pr.index == 2 && pr.yes) {
                if (const int def = selectedDef(); def >= 0)
                    if (auto* c = career()) c->buyPart(def); // Career_BuyPart (0x460f40) (money re-checked)
                sel_ = -1;
            }
            return;
        }
        if (pr.index == 0 && menu_.keyboard().consume(ui::dik::Escape)) back();
    }

private:
    game::Career* career() { return menu_.services().career; }
    int rx(int rid) const { return static_cast<int>(ref(rid).x0); }
    int ry(int rid) const { return static_cast<int>(ref(rid).y0); }
    void drawAt(int element, int rid) { drawElementAt(element, rx(rid), ry(rid)); }

    void back() // 0044a8e0
    {
        menu_.stopSound(gsnd::PartsTip);
        menu_.switchTo(sid::Garage);
    }

    void scroll(std::uint32_t key)
    {
        const auto k = key >> 24;
        for (std::size_t col = 0; col < 3; ++col) {
            static constexpr std::uint8_t up[3] = {0xf0, 0xe8, 0xe0}, dn[3] = {0xcc, 0xc4, 0xbc};
            if (k == up[col] && scroll_[col] > 0) --scroll_[col];
            if (k == dn[col] && static_cast<std::size_t>(scroll_[col]) + 5 < lists_[col].size()) ++scroll_[col];
        }
    }

    // Catalogue index of the selected row; -1 past the end of a short list (UNKNOWN in the original: reads past it).
    int selectedDef() const
    {
        if (sel_ < 0 || sel_ >= 15) return -1;
        const auto col = static_cast<std::size_t>(sel_ / 5);
        const auto k = static_cast<std::size_t>(scroll_[col] + sel_ % 5);
        return k < lists_[col].size() ? lists_[col][k] : -1;
    }

    void purchase()
    {
        auto* c = career();
        const int def = selectedDef();
        if (!c || def < 0) return;
        const auto& p = c->data().parts[static_cast<std::size_t>(def)];
        if (p.slotId == "BODY_00" || p.slotId == "BODY_04") {
            menu_.switchTo(sid::PaintShop);
        } else if (p.cost > c->profile().money) {
            noMoney_ = true;
            sel_ = -1;
        } else {
            sure_ = true;
        }
    }

    std::array<std::vector<int>, 3> lists_; // +0x394 body / +0x3a4 chassis / +0x3b4 engine
    std::array<int, 3> scroll_{};           // +0x388 / +0x38c / +0x390
    int sel_ = -1;                          // +0x384 (ctor -1, kept across visits)
    bool noMoney_ = false, sure_ = false;   // +0x3c4 / +0x3c8
    double timer_ = 0;                      // +0x3d0
};

} // namespace

std::unique_ptr<ui::Screen> makePartStore(ui::MenuSystem& m) { return std::make_unique<PartStoreScreen>(m); }

} // namespace hr::career_ui
