// Profile 0x0a (screens/profile.md) on hr_save's ProfileManager and the loaded game::Career.
#include <cctype>
#include <cmath>
#include <format>

#include "core/log.h"
#include "game/career.h"
#include "save/profile_manager.h"
#include "save/settings_cfg.h"
#include "ui/screens/screens.h"

namespace hr::ui {

namespace {

int g_entering = -1;   // g_ProfileEnteringRow (0x48d5e4): row being named (-1 = not entering)
int g_selected = 0;    // g_ProfileSelectedRow (0x4a0b08)

constexpr std::uint8_t kRowKeys[8] = {0xd0, 0xc8, 0xc0, 0xb8, 0xb0, 0xa8, 0xa0, 0x98};

// Calendar_SplitHours (0x462000): career hours -> "Week %d Day %d Hour %d".
std::string careerTime(std::uint32_t t)
{
    const std::uint32_t week = t / 36 + 1, r = t % 36;
    std::uint32_t day = 0, hour = 0;
    if (r < 8) day = 1, hour = r + 1;
    else if (r < 28) day = r / 4, hour = r % 4 + 1;
    else day = 7, hour = r - 28 + 1;
    return std::format("Week {} Day {} Hour {}", week, day, hour);
}

class ProfileScreen final : public Screen {
public:
    explicit ProfileScreen(MenuSystem& m)
        : Screen(m, screen_id::Profile, "menu\\profile\\profile_background.jpg", "menu\\profile\\profile_hit.tga",
                 "menu\\profile\\profile_ref.tga")
    {
    }

    void enter() override // 0044d090
    {
        load();
        overlay_ = addStatic("menu\\profile\\profile_overlay.tga", 0, 0, 0, true);
        addStatic("menu\\generic\\voicetip.jpg", 0);
        addPopup("menu\\profile\\profile_save.jpg", &savePopup_, 1, 0xd4, 0xc2);
        addPopup("menu\\profile\\profile_saved.jpg", &savedPopup_, 0, 0xd4, 0xc2);
        addPopup("menu\\profile\\profile_select.jpg", &selectPopup_, 0, 0xd4, 0xc2);
        addPopup("menu\\profile\\profile_please.jpg", &pleasePopup_, 0, 0xd4, 0xc2);
        addRollover("menu\\profile\\profile_newprofile_roll.jpg", 9, 0xf8000000);
        addRollover("menu\\profile\\profile_loadprofile_roll.jpg", 0xe, 0xf0000000);
        addRollover("menu\\profile\\profile_removeprofile_roll.jpg", 10, 0xe8000000);
        addRollover("menu\\profile\\profile_saveprofile_roll.jpg", 0xd, 0xe0000000);
        addRollover("menu\\profile\\profile_back_roll.jpg", 0xb, 0xff000000);
        addRollover("menu\\profile\\profile_next_roll.jpg", 0xc, 0xd8000000);
        addRollover("menu\\generic\\voicetip_roll.jpg", 0, 0x94000000);
        rebuild();
        if (auto* pm = menu_.services().profiles) g_selected = pm->currentIndex();
        askNext_ = askBack_ = savePopup_ = savedPopup_ = selectPopup_ = pleasePopup_ = loadReq_ = false;
        if (menu_.claimVoiceTip(10)) { // g_VoiceTipPlayed_Profile (0x4a0db4)
            menu_.playSound(0x1a);
        }
    }

    void hover(std::uint32_t key, int dx, int dy) override // 0044eab0
    {
        if (!anyPopup()) Screen::hover(key, dx, dy);
    }

    void drawStatics() override // 0044b2f0
    {
        drawElement(1);
        for (int r = 0; r < static_cast<int>(rows_.size()) && r < 8; ++r) {
            const auto& R = ref(r + 1);
            const int font = r == g_selected ? 2 : 0;
            const int x = static_cast<int>(R.x0), y = static_cast<int>(R.y0);
            const auto& s = rows_[static_cast<std::size_t>(r)];
            print(font, x + 8, y, s.name);
            print(font, x + 0x84, y, std::format("{}", s.respect));
            print(font, x + 0xe6, y, std::format("${}", s.money));
            print(font, x + 0x136, y, careerTime(s.hours));
        }
        if (g_selected >= 0 && g_selected < static_cast<int>(rows_.size()))
            drawElementAt(overlay_, static_cast<int>(ref(g_selected + 1).x0), static_cast<int>(ref(g_selected + 1).y0));
        if (askNext_ || askBack_) savePopup_ = true;
        drawPopup();
        Screen::drawStatics();
    }

    void frame(std::uint32_t) override // 0044b130: name entry with blinking bar
    {
        if (g_entering < 0 || g_selected < 0 || g_selected >= 8) return;
        const bool bar = std::sin(menu_.time() * 1000.0 * 0.01) > 0;
        const auto& R = ref(g_selected + 1);
        print(2, static_cast<int>(R.x0) + 8, static_cast<int>(R.y0), bar ? name_ + "|" : name_);
    }

    void click(std::uint32_t key) override // 0044b910
    {
        if (savePopup_ || savedPopup_ || selectPopup_ || pleasePopup_) return;
        if (genericClick(key)) return;
        const int n = count();
        const std::uint8_t k = static_cast<std::uint8_t>(key >> 24);
        for (int r = 0; r < 8; ++r)
            if (k == kRowKeys[r]) {
                if (g_entering >= 0) return;
                if (r == g_selected && r < n) next();
                else if (r < n) g_selected = r;
                else {
                    if (n != 0) saveCurrent();
                    startNew(n);
                }
                return;
            }
        const int i = elementByKey(key);
        if (i < 0) return;
        switch (elements()[static_cast<std::size_t>(i)].rid) {
        case 0: menu_.playSound(0x1a); break;
        case 9:
            if (n != 0) saveCurrent();
            startNew(n);
            break;
        case 10:
            if (g_entering < 0 && n >= 1) remove();
            break;
        case 0xb: back(); break;
        case 0xd:
            if (!commitName()) {
                saveCurrent();
                savedPopup_ = true;
            }
            break;
        case 0xe:
            loadReq_ = true;
            next();
            break;
        case 0xc: next(); break;
        default: break;
        }
    }

    void update() override // 0044be10
    {
        auto& kb = menu_.keyboard();
        const auto pr = popupInput();
        if (pr.index == 1 && pr.answered) {
            if (askNext_) {
                askNext_ = false;
                if (pr.yes) {
                    menu_.clearLeftClick();
                    saveCurrent();
                    loadSelected();
                } else if (loadReq_) {
                    loadSelected();
                }
                loadReq_ = false;
                next();
            } else if (askBack_) {
                askBack_ = false;
                if (pr.yes) saveCurrent();
                else loadSelected(); // discard changes
                back();
            }
            return;
        }
        if (pr.index >= 2 && pr.answered) return;
        if (askNext_) {
            if (kb.consume(dik::Y) || menu_.leftClicked()) {
                menu_.clearLeftClick();
                askNext_ = savePopup_ = false;
                saveCurrent();
                loadSelected();
                next();
            } else if (kb.consume(dik::N)) {
                askNext_ = savePopup_ = false;
                loadSelected();
                next();
            }
            return;
        }
        if (askBack_) {
            if (kb.consume(dik::Y) || menu_.leftClicked()) {
                menu_.clearLeftClick();
                askBack_ = savePopup_ = false;
                saveCurrent();
                back();
            } else if (kb.consume(dik::N)) {
                askBack_ = savePopup_ = false;
                loadSelected();
                back();
            }
            return;
        }
        if (pr.index != 0) return; // an unanswered popup is up
        if (g_entering >= 0) {
            for (int d = 0; d < 256; ++d) {
                const char c = dikChar(d);
                if (!c || !kb.pending(d)) continue;
                kb.consume(d); // one character per frame
                const bool alnum = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
                if (alnum && name_.size() < 12) {
                    const bool shift = kb.held(dik::LShift) || kb.held(dik::RShift);
                    name_ += static_cast<char>(shift ? std::toupper(c) : std::tolower(c));
                }
                break;
            }
            kb.consume(dik::Space); // no spaces in names
            if (kb.consume(dik::Backspace) && !name_.empty()) name_.pop_back();
            if (kb.consume(dik::Escape)) {
                g_entering = -1;
                g_selected = 0;
            }
        }
        if (kb.consume(dik::Escape)) back();
        else if (kb.consume(dik::Enter) || kb.consume(dik::KpEnter)) next();
    }

private:
    bool exitPrompt() const override { return askBack_; }
    bool anyPopup() const { return savePopup_ || savedPopup_ || selectPopup_ || pleasePopup_; }

    int count() const { return menu_.services().profiles ? menu_.services().profiles->count() : 0; }

    void rebuild()
    {
        rows_.clear();
        auto& s = menu_.services();
        if (s.profiles && s.career) rows_ = s.profiles->list(s.career->profile());
    }

    void saveCurrent()
    {
        auto& s = menu_.services();
        if (s.profiles && s.career && !s.profiles->saveCurrent(*s.career)) core::log::error("profile: save failed");
    }

    void loadSelected()
    {
        auto& s = menu_.services();
        if (s.profiles && s.career && !s.profiles->load(g_selected, *s.career))
            core::log::error("profile: cannot load profile {}", g_selected);
    }

    void startNew(int n) // 0044c390
    {
        if (g_entering >= 0 || n > 7) return;
        g_entering = g_selected = n;
        name_.clear();
    }

    bool commitName() // 0044c400
    {
        if (g_entering < 0) return false;
        if (name_.empty()) {
            g_entering = -1;
            return true;
        }
        auto& s = menu_.services();
        if (s.profiles && s.career && s.profiles->create(name_, *s.career)) {
            saveCurrent();
            s.profiles->saveMaster();
        } else {
            core::log::error("profile: cannot create '{}'", name_);
        }
        rebuild();
        g_entering = -1;
        return true;
    }

    void remove() // 0044cf30
    {
        auto& s = menu_.services();
        if (!s.profiles || !s.career) return;
        const int n = count() - 1;
        const int victim = g_selected < n ? g_selected : n; // later profiles shift up one slot
        if (g_selected == n && g_selected != 0) --g_selected;
        s.profiles->remove(victim, *s.career);
        rebuild();
    }

    bool hasCar() const
    {
        auto* c = menu_.services().career;
        return c && c->profile().currentCar() != nullptr;
    }

    void back() // 0044c220
    {
        menu_.stopSound(0x1a);
        if (commitName()) return;
        auto& s = menu_.services();
        if (s.profiles && s.career && s.profiles->count() > 0 &&
            s.profiles->differsFromFile(s.profiles->currentIndex(), s.career->profile())) {
            askBack_ = true;
            return;
        }
        if (s.gameMode == 3) menu_.switchTo(hasCar() ? screen_id::MultiLobby : screen_id::ShopperCars);
        else menu_.switchTo(screen_id::Main);
    }

    void next() // 0044c2b0
    {
        if (g_entering >= 0 && name_.empty()) {
            pleasePopup_ = true;
            return;
        }
        if (commitName()) return;
        if (count() == 0) {
            selectPopup_ = true;
            return;
        }
        auto& s = menu_.services();
        if (s.profiles && s.career && s.profiles->differsFromFile(g_selected, s.career->profile())) {
            askNext_ = true;
            return;
        }
        loadSelected();
        menu_.stopSound(0x1a);
        if (!hasCar()) menu_.switchTo(screen_id::ShopperCars);
        else if (s.gameMode == 3) menu_.switchTo(screen_id::MultiLobby);
        else menu_.switchTo(screen_id::Garage);
    }

    std::vector<save::ProfileManager::Summary> rows_;
    std::string name_; // +0x438 (max 12)
    int overlay_ = 0;
    bool askNext_ = false, askBack_ = false; // +0x388 / +0x38c
    bool savePopup_ = false, savedPopup_ = false, selectPopup_ = false, pleasePopup_ = false;
    bool loadReq_ = false; // +0x3a0
};

} // namespace

std::unique_ptr<Screen> makeProfileScreen(MenuSystem& m) { return std::make_unique<ProfileScreen>(m); }

} // namespace hr::ui
