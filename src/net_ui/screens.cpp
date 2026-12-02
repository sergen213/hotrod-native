// Multiplayer setup 0x16/0x17/0x18 (one class, mode = this+0x588) and lobby 0x19, docs/re/screens/multiplayer.md.
// Function addresses in comments are the original HotRod.exe ones.
#include "net_ui/screens.h"

#include <cmath>
#include <deque>
#include <format>
#include <memory>
#include <optional>
#include <thread>

#include "core/log.h"
#include "game/career.h"
#include "net/race_link.h"
#include "net/session.h"
#include "net_ui/state.h"
#include "race/race_mode.h"
#include "race/setup.h"
#include "ui/keyboard.h"
#include "ui/registry.h"

namespace hr::net_ui {

namespace {

namespace sid = ui::screen_id;
namespace dik = ui::dik;

bool cursorOn(const ui::MenuSystem& m) { return std::sin(m.time() * 1000.0 * 0.01) > 0; } // sin(GetTickCount*.01)

// MpConnect_ReadTypedChar (0x4450e0) / MpLobby_ReadTypedChar (0x442980): first newly pressed key with a DIK->char mapping (consumed), 0 when none.
char typedChar(ui::Keyboard& kb) {
    for (int d = 1; d < 256; ++d) {
        const char c = ui::dikChar(d);
        if (c && kb.pending(d)) {
            kb.consume(d);
            return c;
        }
    }
    return 0;
}

// =============================================================================================================
// 0x16 / 0x17 / 0x18
class SetupScreen final : public ui::Screen {
public:
    SetupScreen(ui::MenuSystem& m, int id, int mode, std::shared_ptr<MpState> st)
        : Screen(m, id, "menu\\multiset\\multiset_background.jpg",
                 mode == 0   ? "menu\\multiset\\multiset_host_hit.tga"
                 : mode == 1 ? "menu\\multiset\\multiset_internet_hit.tga"
                             : "menu\\multiset\\multiset_network_hit.tga",
                 mode == 0   ? "menu\\multiset\\multiset_host_ref.tga"
                 : mode == 1 ? "menu\\multiset\\multiset_internet_ref.tga"
                             : "menu\\multiset\\multiset_network_ref.tga"),
          mode_(mode), st_(std::move(st))
    {
    }

    void enter() override // 00445c00
    {
        load();
        core::log::debug("MultiState value: {}", mode_);
        st_->searchDone = false;
        searchPending_ = false;
        searchDelay_ = 0;
        const std::string d = "menu\\multiset\\";
        if (mode_ == 0) {
            addStatic(d + "multiset_box_check.jpg", 0, 0, 0, true);
            addStatic(d + "multiset_host.jpg", 1);
            addStatic(d + "multiset_joinnet_grey.jpg", 3);
            addStatic(d + "multiset_joinlan_grey.jpg", 4);
            addStatic(d + "multiset_notify_gamespy.jpg", 7);
            addStatic(d + "multiset_host_text.jpg", 8);
            addStatic(d + "multiset_box_check.jpg", 7, 0, 0, true);
            addRollover(d + "multiset_back_roll.jpg", 9, 0xf0000000);
            addRollover(d + "multiset_next_roll.jpg", 10, 0xec000000);
        } else if (mode_ == 1) {
            addStatic(d + "multiset_box_check.jpg", 2, 0, 0, true);
            addStatic(d + "multiset_host_grey.jpg", 1);
            addStatic(d + "multiset_joinnet.jpg", 3);
            addStatic(d + "multiset_joinlan_grey.jpg", 4);
            addStatic(d + "multiset_enter_ip_window.jpg", 7);
            addStatic(d + "multiset_enter_ip.jpg", 6);
            addStatic(d + "multiset_ipaddress_text.jpg", 8);
            addRollover(d + "multiset_back_roll.jpg", 9, 0xf0000000);
            addRollover(d + "multiset_next_roll.jpg", 10, 0xec000000);
        } else {
            addStatic(d + "multiset_box_check.jpg", 5, 0, 0, true);
            addStatic(d + "multiset_host_grey.jpg", 1);
            addStatic(d + "multiset_joinnet_grey.jpg", 3);
            addStatic(d + "multiset_joinlan.jpg", 4);
            addStatic(d + "multiset_getsessions_box_unchecked.JPG", 6);
            addStatic(d + "multiset_getsessions.JPG", 7);
            addStatic(d + "multiset_getsessions_window.jpg", 10);
            addStatic(d + "multiset_getsessions_leftarrow.jpg", 8);
            addStatic(d + "multiset_getsessions_rtarrow.jpg", 9);
            addStatic(d + "multiset_getsessions_text.jpg", 11);
            addStatic(d + "multiset_getsessions_box_checked.JPG", 6, 0, 0, true);
            addStatic("menu\\main\\main_multi_popup.jpg", 0);
            addRollover(d + "multiset_getsessions_leftarrow_roll.jpg", 8, 0xf0000000);
            addRollover(d + "multiset_getsessions_rtarrow_roll.jpg", 9, 0xec000000);
            addRollover(d + "multiset_back_roll.jpg", 0xc, 0xe8000000);
            addRollover(d + "multiset_next_roll.jpg", 0xd, 0xe4000000);
        }
    }

    void drawStatics() override // 00444c00
    {
        const int n = mode_ == 0 ? 6 : mode_ == 1 ? 7 : 10;
        for (int i = 0; i < n; ++i) drawElement(i);
        if (mode_ == 0 && st_->notifyGameSpy) drawElement(6);
        if (searchPending_) drawElementAt(11, 212, 194);
        Screen::drawStatics();
    }

    void click(std::uint32_t key) override // 004455b0
    {
        const int i = elementByKey(key);
        if (i >= 0) {
            int rid = elements()[static_cast<std::size_t>(i)].rid;
            if (mode_ == 2) rid = rid == 0xc ? 9 : rid == 0xd ? 10 : rid == 9 ? 0x6e : rid == 8 ? 99 : rid;
            const int count = static_cast<int>(st_->sessions.size());
            switch (rid) {
            case 9: leaveToMain(); break;
            case 10: next(mode_ == 0); break;
            case 99:
                if (count >= 2) st_->selected = st_->selected == 0 ? count - 1 : st_->selected - 1;
                break;
            case 0x6e:
                if (count >= 2) st_->selected = (st_->selected + 1) % count;
                break;
            default: break;
            }
            return;
        }
        const std::uint32_t k = key >> 24;
        core::log::debug("0x{:x}", key);
        if (mode_ == 0) {
            if (k == 0xf4) {
                st_->notifyGameSpy = !st_->notifyGameSpy;
                menu_.saveOptions(); // cpGameOptions::save (0x416520)
            } else if (k == 0xfc) {
                menu_.switchTo(sid::MultiInternet);
            } else if (k == 0xf8) {
                menu_.switchTo(sid::MultiLan);
            }
        } else if (mode_ == 1) {
            if (k == 0xff) menu_.switchTo(sid::MultiHost);
            else if (k == 0xf8) menu_.switchTo(sid::MultiLan);
        } else {
            if (k == 0xff) menu_.switchTo(sid::MultiHost);
            else if (k == 0xfc) menu_.switchTo(sid::MultiInternet);
            else if (k == 0xf4) { // case 6: search after the "please wait" panel was drawn
                searchPending_ = true;
                searchDelay_ = 0.3;
            }
        }
    }

    void update() override // 00445a40
    {
        auto& kb = menu_.keyboard();
        if (kb.consume(dik::Escape)) {
            menu_.playSoundIfIdle(8);
            leaveToMain();
            return;
        }
        // The same Enter is seen again by the mode-1 IP entry in frame(), so it is only peeked here.
        if (kb.pending(dik::Enter) || kb.pending(dik::KpEnter)) {
            if (mode_ != 1) {
                kb.consume(dik::Enter);
                kb.consume(dik::KpEnter);
            }
            next(st_->hostFlag); // tests the host flag, not the mode
        }
    }

    void frame(std::uint32_t) override // 004451a0
    {
        if (mode_ == 1) ipEntry();
        if (searchPending_) {
            searchDelay_ -= menu_.frameDt();
            if (searchDelay_ <= 0) {
                message_.clear();
                st_->hostFlag = false;
                enumerate("255.255.255.255");
                st_->searchDone = true;
                searchPending_ = false;
            }
        }
        if (mode_ == 2 && st_->searchDone) drawElement(10);

        if (mode_ == 1) {
            const auto& r = ref(7);
            print(0, static_cast<int>(r.x0) + 8, static_cast<int>(r.y0) + 4, cursorOn(menu_) ? ip_ + "|" : ip_);
        }
        const auto& r8 = ref(8);
        if (!st_->sessions.empty()) {
            const auto& s = st_->sessions[static_cast<std::size_t>(st_->selected)].name;
            if (mode_ == 2) print(0, static_cast<int>(ref(10).x0) + 4, static_cast<int>(ref(10).y0) + 4, s);
            else print(0, static_cast<int>(r8.x0) - 92, static_cast<int>(r8.y0) - 24, s);
        }
        if (!message_.empty()) {
            if (mode_ == 2) print(2, static_cast<int>(ref(10).x0) + 4, static_cast<int>(ref(10).y0) + 4, message_);
            else print(2, static_cast<int>(ref(9).x0) - 92, static_cast<int>(r8.y0) - 24, message_);
        }
    }

private:
    void leaveToMain() // 004103d0
    {
        st_->shutdown();
        menu_.switchTo(sid::Main);
    }

    // cpDPFrame::enumSessions (0x40ef00) (blocking enumeration); none -> "No Session Found".
    void enumerate(const std::string& target)
    {
        st_->sessions = st_->browser().search(target, net::kDefaultPort, std::chrono::milliseconds(800));
        st_->selected = 0;
        if (st_->sessions.empty()) message_ = "No Session Found";
    }

    void ipEntry() // 00444e80
    {
        auto& kb = menu_.keyboard();
        if (const char c = typedChar(kb); c && ip_.size() < 15) ip_ += c;
        if (kb.consume(dik::Backspace) && !ip_.empty()) ip_.pop_back();
        if (kb.consume(dik::Enter) || kb.consume(dik::KpEnter)) { // 00444d70
            message_ = "Invalid IP Address";
            int dots = 0;
            for (std::size_t i = 1; i < ip_.size(); ++i) dots += ip_[i] == '.';
            if (ip_.size() > 6 && dots == 3 && st_->browser().query(ip_)) {
                const std::string target = ip_;
                ip_.clear();
                message_.clear();
                enumerate(target);
            }
        }
    }

    // Next / Enter (004455b0 case 10, 00445a40).
    void next(bool host)
    {
        st_->wins = st_->losses = st_->ties = 0;
        if (!st_->net) st_->net = std::make_shared<net::NetSession>();
        const std::string me = st_->playerName(menu_);
        if (host) {
            st_->hostFlag = true;
            if (!st_->net->host(me, net::kDefaultPort)) {
                leaveToMain();
                return;
            }
            // GameSpy listing is not reproduced (multiplayer.md §7); the toggle keeps its log line and logo.
            core::log::info("GAMESPY: {}", st_->notifyGameSpy ? "Notified." : "Not Notified.");
        } else {
            if (st_->sessions.empty()) return;
            const auto& s = st_->sessions[static_cast<std::size_t>(st_->selected)];
            if (!joinBlocking(s.address, s.port, me)) {
                leaveToMain();
                return;
            }
        }
        st_->resetPeers();
        menu_.switchTo(sid::MultiLobby);
    }

    // IDirectPlay4::Open(DPOPEN_JOIN) blocks until joined or failed; Welcome/Reject arrive within the connect timeout.
    bool joinBlocking(const std::string& addr, std::uint16_t port, const std::string& me)
    {
        auto& n = *st_->net;
        if (!n.join(addr, port, me)) return false;
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(6);
        while (std::chrono::steady_clock::now() < end && n.role() == net::Role::Client && !n.hasPeer()) {
            n.poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return n.hasPeer();
    }

    int mode_;
    std::shared_ptr<MpState> st_;
    std::string ip_;      // +0x388
    std::string message_; // +0x488
    bool searchPending_ = false;
    double searchDelay_ = 0;
};

// =============================================================================================================
// 0x19
class LobbyScreen final : public ui::Screen {
public:
    LobbyScreen(ui::MenuSystem& m, std::shared_ptr<MpState> st)
        : Screen(m, sid::MultiLobby, "menu\\multiplayer lobby\\multilobby_background.jpg",
                 "menu\\multiplayer lobby\\multilobby_hit.tga", "menu\\multiplayer lobby\\multilobby_ref.tga"),
          st_(std::move(st))
    {
    }

    void enter() override // 004442d0
    {
        load();
        const std::string d = "menu\\multiplayer lobby\\";
        addStatic(d + "multilobby_countryroad_roll.JPG", 23);
        addStatic(d + "multilobby_officepark_roll.JPG", 21);
        addStatic(d + "multilobby_mainstreet_roll.JPG", 15);
        addStatic(d + "multilobby_river_roll.JPG", 17);
        addStatic(d + "multilobby_lake_roll.JPG", 19);
        addStatic(d + "multilobby_dragstrip_roll.JPG", 25);
        addStatic(d + "multilobby_racer1_winner.JPG", 11);
        addStatic(d + "multilobby_racer2_winner.JPG", 12);
        addStatic(d + "multilobby_racer1_ready_roll.JPG", 1);
        addStatic(d + "multilobby_racer2_ready_roll.JPG", 2);
        addStatic(d + "multilobby_gamespy.jpg", 0);
        addRollover(d + "multilobby_garage_roll.jpg", 0x1c, 0xd4000000);
        addRollover(d + "multilobby_profile_roll.jpg", 0x1b, 0xd8000000);
        addRollover(d + "multilobby_back_roll.jpg", 0x1a, 0xdc000000);
        addRollover(d + "multilobby_race_roll.jpg", 0x1d, 0xd0000000);
        if (!menu_.initialising()) raceEnded();
    }

    void drawStatics() override // 00442340
    {
        if (st_->localReady) drawElement(8);
        if (st_->remoteReady) drawElement(9);
        if (st_->track >= 0 && st_->track <= 5) drawElement(st_->track);
        if (st_->winner == 1) drawElement(6);
        else if (st_->winner == 2) drawElement(7);
        Screen::drawStatics();
    }

    void click(std::uint32_t key) override // 00443a20
    {
        const int i = elementByKey(key);
        if (i >= 0) {
            switch (elements()[static_cast<std::size_t>(i)].rid) {
            case 0x1a: leaveLobby(); break;
            case 0x1b:
                st_->localReady = false;
                menu_.switchTo(sid::Profile);
                break;
            case 0x1c:
                st_->localReady = false;
                menu_.switchTo(sid::Garage);
                break;
            case 0x1d:
                menu_.services().gameMode = 3;
                if (st_->hostFlag && st_->remote && st_->remote->ready) {
                    if (st_->net) st_->net->sendStartRace();
                    startRace();
                }
                break;
            default: break;
            }
            return;
        }
        static constexpr std::pair<std::uint32_t, int> kTracks[] = {{0xf8, 2}, {0xf4, 3}, {0xf0, 4},
                                                                    {0xec, 1}, {0xe8, 0}, {0xe4, 5}};
        const std::uint32_t k = key >> 24;
        for (auto [tk, idx] : kTracks) {
            if (tk == k && st_->hostFlag) {
                st_->track = idx;
                st_->localReady = false;
                sendState();
                return;
            }
        }
        if (k == 0xff) st_->localReady = !st_->localReady;
        sendState();
    }

    void postCursor(std::uint32_t) override // 00442d90
    {
        pollNetwork();
        auto& kb = menu_.keyboard();
        const bool shift = kb.held(dik::LShift) || kb.held(dik::RShift);
        const int maxW = static_cast<int>(ref(24).x1 - ref(24).x0); // 347
        if (char c = typedChar(kb)) {
            c = static_cast<char>(shift ? std::toupper(c) : std::tolower(c));
            if (textWidth(0, input_ + c) < maxW) {
                input_ += c;
                menu_.stopSound(2);
                menu_.playSound(2);
            }
        }
        if (kb.consume(dik::Space) && textWidth(0, input_ + ' ') < maxW) input_ += ' ';
        if (kb.consume(dik::Backspace) && !input_.empty()) input_.pop_back();
        if (kb.consume(dik::Enter) && !input_.empty()) {
            const std::string me = st_->playerName(menu_);
            addLine(me, input_);
            if (st_->net) st_->net->sendChat({me, input_});
            input_.clear();
        }
    }

    void update() override // 00443f30
    {
        if (menu_.keyboard().consume(dik::Escape)) leaveLobby();
    }

    void frame(std::uint32_t) override // 00443120
    {
        if (menu_.currentScreen() != this) return;
        auto& sv = menu_.services();
        if (st_->remote) {
            st_->remoteReady = st_->remote->ready;
            if (st_->winner == 1 && !st_->prizePaid) { // bet to the winner (Profile_AddMoney (0x463e70)), Judge line
                st_->prizePaid = true;
                const int bet = net::mpBet(game::respectLevelFor(st_->localRep(menu_)), st_->remote->betTier);
                if (sv.career) sv.career->addMoney(bet);
                const std::string t = std::format("{} wins ${}", st_->playerName(menu_), bet);
                addLine("Judge", t);
                if (st_->net) st_->net->sendChat({"Judge", t});
            }
        } else {
            st_->wins = st_->losses = st_->ties = 0;
        }
        if (chat_.empty() && st_->racing) {
            addLine("System", "The players are racing.");
            addLine("System", "Please wait for a moment.");
        }
        resend_ += menu_.frameDt();
        if (resend_ > 5.0) {
            sendState();
            resend_ = 0;
        }

        const auto at = [&](int rid, std::string_view s) {
            print(0, static_cast<int>(ref(rid).x0) + 4, static_cast<int>(ref(rid).y0) + 4, s);
        };
        const int total = st_->wins + st_->losses + st_->ties;
        const auto timeText = [&](float t) -> std::string {
            if (total == 0 || t <= 0) return "--.--";
            return t <= 90.0f ? std::format("{:4.2f}", t) : std::string("DQ");
        };
        const std::string me = st_->playerName(menu_);
        at(3, std::format("{}", st_->localRep(menu_)));
        at(5, st_->hostFlag ? "Host: " + me : me);
        at(7, timeText(st_->lastLocal));
        at(9, std::format("{} of {}", st_->wins, total));
        if (st_->remote) {
            at(4, std::format("{}", st_->remote->rep));
            at(6, st_->remote->isHost ? "Host: " + st_->remote->name : st_->remote->name);
            at(8, timeText(st_->lastRemote));
            at(10, std::format("{} of {}", st_->losses, total));
        }
        drawChat();
        if (st_->notifyGameSpy) drawElement(10);
    }

private:
    void leaveLobby() // 00443f50 (not Screen::leave, which switchTo calls)
    {
        st_->shutdown();
        chat_.clear();
        menu_.switchTo(sid::Main);
    }

    void sendState() // Mp_SendLobbyState (0x411540)
    {
        if (!st_->net) return;
        net::LobbyState s;
        s.name = st_->playerName(menu_);
        s.ready = st_->localReady;
        s.track = st_->track;
        s.isHost = st_->hostFlag;
        s.notifyGameSpy = st_->notifyGameSpy;
        s.racing = st_->racing;
        s.car = st_->localCar(menu_);
        s.rep = st_->localRep(menu_);
        s.betTier = game::respectLevelFor(s.rep);
        st_->net->sendLobby(s);
    }

    void pollNetwork() // Net_PollMessages (0x410fe0)
    {
        if (!st_->net) return;
        st_->net->poll();
        net::NetEvent e;
        using K = net::NetEvent::Kind;
        while (st_->net->nextEvent(e)) {
            switch (e.kind) {
            case K::PeerJoined: sendState(); break; // DPSYS_CREATEPLAYERORGROUP
            case K::Lobby: // Mp_OnLobbyStateMsg (0x411110)
                if (e.lobby.isHost && !st_->hostFlag) {
                    st_->track = e.lobby.track;
                    st_->notifyGameSpy = e.lobby.notifyGameSpy;
                    st_->racing = e.lobby.racing;
                    menu_.services().gameMode = 3;
                }
                st_->remote = e.lobby;
                st_->remoteReady = e.lobby.ready;
                break;
            case K::Chat: addLine(e.chat.name, e.chat.text); break;
            case K::StartRace: // Mp_OnStartRace (0x4106d0)
                st_->localReady = false;
                startRace();
                return; // the rest of the queue is for the race / the lobby after it
            case K::PeerLeft: // DPSYS_DESTROYPLAYERORGROUP
                st_->remote.reset();
                st_->remoteReady = false;
                break;
            case K::BecameHost: // DPSYS_HOST
                if (!st_->link) st_->racing = false;
                st_->hostFlag = true;
                st_->localReady = st_->remoteReady = false;
                sendState();
                break;
            case K::Rejected: // Kick (6) -> Mp_ShutdownAndReturnToMenu (0x4103d0)
            case K::Disconnected:
                leaveLobby();
                return;
            default: break; // stale race messages
            }
        }
    }

    void startRace() // 00443a20 case 0x1d / Mp_OnStartRace (0x4106d0)
    {
        auto& sv = menu_.services();
        if (!sv.career || !sv.vfs || !st_->remote) return;
        st_->link = std::make_shared<net::RaceLink>(st_->net);
        race::RaceSetup s;
        s.type = game::RaceType::Multiplayer;
        s.location = st_->track;
        s.player = race::playerCarSpec(*sv.career);
        s.opponent = toSpec(st_->remote->car);
        s.carStats = race::loadCarStats(*sv.vfs);
        s.net = st_->link;
        race::setPendingRace(std::move(s));
        st_->prizePaid = false;
        st_->racing = true;
        sv.gameMode = 3;
        menu_.requestRace();
    }

    // Back from a type-3 race: Race_ProcessResults (0x423160) case 3 (tallies, last times, result chat lines) and the winner banner.
    void raceEnded()
    {
        if (!st_->link) return;
        const auto link = std::move(st_->link);
        st_->link.reset();
        st_->racing = false;
        const double l = link->localET(), r = link->remoteET();
        st_->lastLocal = static_cast<float>(l);
        st_->lastRemote = static_cast<float>(r);
        if (l > 0 && r > 0) {
            switch (net::mpTally(l, r)) {
            case net::MpTally::Win: ++st_->wins; break;
            case net::MpTally::Loss: ++st_->losses; break;
            case net::MpTally::NoResult: ++st_->ties; break;
            }
            st_->winner = net::lobbyWinner(l, r);
        }
        const auto line = [&](double me, double other, bool dnf) {
            if (dnf) return std::string("DNF");
            const double a = me < 0 ? 30.0 : me, b = other < 0 ? 30.0 : other;
            return std::format("{} {}", net::mpTimeText(me), a < b ? "(Winner)" : a == b ? "(Tie)" : " ");
        };
        const auto& last = race::lastRace();
        addLine(st_->playerName(menu_), line(l, r, last.valid && last.state == 4));
        if (st_->remote) addLine(st_->remote->name, line(r, l, r > net::kDnfTime));
    }

    static race::CarSpec toSpec(const net::CarInfo& c)
    {
        race::CarSpec s;
        s.cmx = c.cmx;
        s.color = {c.color[0], c.color[1], c.color[2]};
        s.gloss = c.gloss;
        s.decal = c.decal;
        s.rims = c.rims;
        s.mods = c.mods;
        s.quarterTime = c.quarterTime;
        s.nitroLevel = c.nitroLevel;
        return s;
    }

    // MpLobby_AddChatLine (0x4425c0): ": text" word-agnostic wrap at 347 px, newest first, at most 20 + 1 lines kept.
    void addLine(const std::string& name, const std::string& text)
    {
        const std::string s = ": " + text;
        const int maxW = static_cast<int>(ref(24).x1 - ref(24).x0);
        std::size_t p = 0;
        bool first = true;
        while (p < s.size()) {
            int budget = maxW - (first ? textWidth(0, name) : 0);
            std::string part;
            while (p < s.size() && budget > 0) {
                budget -= textWidth(0, std::string(1, s[p]));
                part += s[p++];
            }
            if (chat_.size() > 20) chat_.pop_back();
            chat_.push_front({first ? name : std::string(), part, first});
            first = false;
        }
        menu_.playSoundIfIdle(2);
    }

    void drawChat() // MpLobby_DrawChat (0x442b10)
    {
        static constexpr int kRows[] = {22, 20, 18, 16, 14, 13};
        for (std::size_t i = 0; i < 6 && i < chat_.size(); ++i) {
            const auto& r = ref(kRows[i]);
            const int x = static_cast<int>(r.x0) + 4, y = static_cast<int>(r.y0) + 4;
            const auto& l = chat_[i];
            if (l.hasName) {
                print(2, x, y, l.name);
                print(0, x + textWidth(0, l.name), y, l.text);
            } else {
                print(0, x, y, l.text);
            }
        }
        const auto& r = ref(24);
        print(0, static_cast<int>(r.x0) + 4, static_cast<int>(r.y0) + 4, cursorOn(menu_) ? input_ + "|" : input_);
    }

    struct Line {
        std::string name, text;
        bool hasName;
    };
    std::shared_ptr<MpState> st_;
    std::string input_;      // +0x384
    std::deque<Line> chat_;  // +0x484
    double resend_ = 0;      // +0x3e68
};

} // namespace

// ---------------------------------------------------------------------------------------------------------
std::string MpState::playerName(ui::MenuSystem& m) const
{
    const auto* c = m.services().career;
    return c ? c->profile().name() : std::string("Player");
}

int MpState::localRep(ui::MenuSystem& m) const
{
    const auto* c = m.services().career;
    return c ? c->profile().totalRespect(c->data()) : 0;
}

net::CarInfo MpState::localCar(ui::MenuSystem& m) const
{
    net::CarInfo i;
    const auto* c = m.services().career;
    if (!c) return i;
    const race::CarSpec s = race::playerCarSpec(*c);
    i.cmx = s.cmx;
    i.color = {s.color.x, s.color.y, s.color.z};
    i.gloss = s.gloss;
    i.decal = s.decal;
    i.rims = s.rims;
    i.mods = s.mods;
    i.quarterTime = s.quarterTime;
    i.nitroLevel = s.nitroLevel;
    return i;
}

net::LanBrowser& MpState::browser()
{
    if (!browser_) browser_ = std::make_unique<net::LanBrowser>();
    return *browser_;
}

void MpState::resetPeers()
{
    remote.reset();
    localReady = remoteReady = false;
    winner = 0;
    racing = false;
}

void MpState::shutdown() // Net_Shutdown (0x412e80)
{
    if (net) net->close();
    link.reset();
    resetPeers();
    hostFlag = false;
    sessions.clear(); // a stale entry would make Enter on the setup screens join a session that is gone
}

std::shared_ptr<MpState> sharedState()
{
    static const auto s = std::make_shared<MpState>();
    return s;
}

void registerScreens()
{
    const auto st = sharedState();
    ui::registerScreen(sid::MultiHost, [st](ui::MenuSystem& m) { return std::make_unique<SetupScreen>(m, sid::MultiHost, 0, st); });
    ui::registerScreen(sid::MultiInternet, [st](ui::MenuSystem& m) { return std::make_unique<SetupScreen>(m, sid::MultiInternet, 1, st); });
    ui::registerScreen(sid::MultiLan, [st](ui::MenuSystem& m) { return std::make_unique<SetupScreen>(m, sid::MultiLan, 2, st); });
    ui::registerScreen(sid::MultiLobby, [st](ui::MenuSystem& m) { return std::make_unique<LobbyScreen>(m, st); });
}

} // namespace hr::net_ui
