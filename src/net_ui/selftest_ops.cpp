// Multiplayer self-test ops (tests/selftest/net_*.json). The second player is an in-process scripted peer on its
// own thread with its own NetSession over 127.0.0.1, so one hotrod process can host or join and race.
//   net_profile {name, seed}                     menu career: new profile + cheapest lot car (MULTIPLAYER needs one)
//   net_peer_start {mode:"join"|"host", name, ready, accel, chat, start}
//        join: joins the UI's hosted session; host: hosts (the UI joins it). Sends its lobby state on join, `chat`
//        once, and when hosting with start:true sends StartRace as soon as the UI player is ready.
//        Race: Loaded, then on the UI's race clock (from its car states) a 3 s tree, constant `accel`, finish at 157.087.
//   net_peer_wait {until:"joined"|"lobby"|"chat"|"finished"|"left", frames}   renders menu frames until true
//   net_peer_stop {}
//   net_race_bind {}   hands the running multiplayer race to race_drive (which expects race_start's setup)
#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <format>
#include <mutex>
#include <thread>

#include <nlohmann/json.hpp>

#include "devtools/selftest.h"
#include "game/career.h"
#include "net_ui/state.h"
#include "race/race_mode.h"
#include "ui/menu.h"

namespace hr::net_ui {

namespace {

using devtools::StepResult;
using json = nlohmann::json;

struct Peer {
    // config
    bool host = false, ready = true, start = false;
    std::string name = "Peer", chat;
    double accel = 8.0;
    // status (mu)
    std::mutex mu;
    bool joined = false, finished = false, left = false;
    std::optional<net::LobbyState> uiLobby;
    std::vector<net::ChatLine> chats;
    double localET = -1, remoteET = -1;

    std::atomic<bool> stop{false};
    std::thread th;

    ~Peer() {
        stop = true;
        if (th.joinable()) th.join();
    }

    void run() {
        net::NetSession s;
        if (host ? !s.host(name, net::kDefaultPort) : !s.join("127.0.0.1", net::kDefaultPort, name)) {
            std::lock_guard l(mu);
            left = true;
            return;
        }
        net::MpRaceSync sync;
        bool racing = false, sentStart = false;
        // Game time = the UI's race clock from its car states: the self-test sim runs many times faster than
        // real time, so a wall-clock peer would finish long after the UI and stall its race.
        double uiClock = -1, base = -1, sentClock = -1;
        const double finishET = std::sqrt(2.0 * 157.087 / accel); // constant accel over the quarter mile
        auto lobby = [&] {
            net::LobbyState l;
            l.name = name;
            l.ready = ready;
            l.isHost = host;
            l.track = 5;
            l.rep = 25;
            l.betTier = 1;
            l.car.cmx = "CARB_01";
            l.car.quarterTime = 15.0f;
            s.sendLobby(l);
        };
        auto beginRace = [&] {
            racing = true;
            sync = {};
            uiClock = base = -1;
            s.sendLoaded();
        };
        constexpr double kTree = 3.0; // tree after the UI's Loaded + its first car state
        while (!stop) {
            s.poll();
            net::NetEvent e;
            while (s.nextEvent(e)) {
                using K = net::NetEvent::Kind;
                std::lock_guard l(mu);
                switch (e.kind) {
                case K::PeerJoined:
                    joined = true;
                    lobby();
                    if (!chat.empty()) s.sendChat({name, chat});
                    break;
                case K::Lobby: uiLobby = e.lobby; break;
                case K::Chat: chats.push_back(e.chat); break;
                case K::StartRace: beginRace(); break;
                case K::Loaded: sync.remoteLoaded(); break;
                case K::Car: uiClock = e.car.clock; break;
                case K::Finish: sync.remoteFinish(e.et); remoteET = e.et; break;
                case K::PeerLeft: case K::Rejected: case K::Disconnected: left = true; break;
                default: break;
                }
            }
            {
                std::lock_guard l(mu);
                if (host && start && !sentStart && uiLobby && uiLobby->ready) {
                    sentStart = true;
                    s.sendStartRace();
                    beginRace();
                }
            }
            if (racing && sync.countdownMayRun() && uiClock >= 0 && uiClock != sentClock) {
                sentClock = uiClock;
                if (base < 0) base = uiClock;
                const double et = std::max(0.0, uiClock - base - kTree);
                if (sync.localET() < 0 && et >= finishET) s.sendFinish(sync.localFinish(finishET));
                const double t = std::min(et, finishET);
                net::CarState c;
                c.clock = uiClock - base;
                c.distance = static_cast<float>(0.5 * accel * t * t);
                c.speed = static_cast<float>(accel * t);
                c.gear = 2;
                c.tach = 0.7f;
                s.sendCar(c);
                if (sync.over()) {
                    racing = false;
                    std::lock_guard l(mu);
                    finished = true;
                    localET = sync.localET();
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        s.close();
    }
};

std::shared_ptr<Peer>& thePeer() {
    static std::shared_ptr<Peer> p;
    return p;
}

} // namespace

void registerSelfTestOps()
{
    devtools::registerOp("net_profile", [](devtools::Context& c, const json& a) {
        auto* m = c.get<ui::MenuSystem>();
        if (!m || !m->services().career) return StepResult::fail("net_profile needs the menus and a career");
        auto& k = *m->services().career;
        k.rng().seed(a.value("seed", 1u));
        k.newProfile(a.value("name", std::string("HOSTTEST")));
        // A previous backend's run (maybe aborted mid-race) can leave the scripted peer and the menus' session
        // alive; the peer would then migrate to host on the game port. Stop both first.
        thePeer().reset();
        sharedState()->shutdown();
        int best = -1, price = 0;
        for (int i = 0; i < game::kLotCars; ++i) {
            const int p = game::lotPrice(k.data(), k.profile().lot[static_cast<std::size_t>(i)]);
            if (best < 0 || p < price) best = i, price = p;
        }
        if (k.buyLotCar(best, "Net Car") != game::Status::Ok) return StepResult::fail("cannot buy a car");
        // A lot car is not raceable (needed parts missing or worn out, hp 0): fit the cheapest part of every
        // missing needed slot and restore worn needed parts, as a player would before racing.
        k.enterGarage(); // makes the bought car current
        if (!k.profile().currentCar()) return StepResult::fail("no current car after buying");
        auto& car = *k.profile().currentCar();
        const auto& d = k.data();
        for (int s = 0; s < static_cast<int>(d.slots.size()); ++s) {
            if (!d.slots[static_cast<std::size_t>(s)].needed) continue;
            if (const int i = car.findSlotPart(d, s); i >= 0) {
                auto& p = car.parts[static_cast<std::size_t>(i)];
                if (p.cur == 0) p.cur = p.info(d)->dura;
                continue;
            }
            int def = -1;
            for (int j = 0; j < static_cast<int>(d.parts.size()); ++j)
                if (d.parts[static_cast<std::size_t>(j)].slot == s &&
                    (def < 0 || d.parts[static_cast<std::size_t>(j)].cost < d.parts[static_cast<std::size_t>(def)].cost))
                    def = j;
            if (def < 0) return StepResult::fail(std::format("no part for needed slot {}", s));
            car.addPart(d, game::Part::make(d, def));
        }
        if (!k.raceable(car)) return StepResult::fail("car still not raceable");
        std::string parts;
        for (const auto& p : car.parts) parts += " " + p.idStr() + std::format("({})", p.cur);
        return StepResult::pass(std::format("car {}:{}", car.nameStr(), parts));
    });

    devtools::registerOp("net_peer_start", [](devtools::Context&, const json& a) {
        thePeer().reset(); // stop a previous peer before its socket can take the port again
        auto p = std::make_shared<Peer>();
        p->host = a.value("mode", std::string("join")) == "host";
        p->name = a.value("name", std::string("Peer"));
        p->ready = a.value("ready", true);
        p->accel = a.value("accel", 8.0);
        p->chat = a.value("chat", std::string());
        p->start = a.value("start", false);
        thePeer() = p;
        p->th = std::thread([p = p.get()] { p->run(); });
        return StepResult::pass();
    });

    devtools::registerOp("net_peer_wait", [](devtools::Context& c, const json& a) {
        auto p = thePeer();
        if (!p) return StepResult::fail("no peer");
        const std::string until = a.value("until", std::string("joined"));
        const int frames = a.value("frames", 600);
        for (int i = 0; i < frames; ++i) {
            {
                std::lock_guard l(p->mu);
                const bool done = until == "joined"   ? p->joined
                                  : until == "lobby"  ? p->uiLobby.has_value()
                                  : until == "chat"   ? !p->chats.empty()
                                  : until == "finished" ? p->finished
                                  : until == "left"   ? p->left
                                                      : false;
                if (done) return StepResult::pass(std::format("after {} frames", i));
            }
            if (auto r = c.renderFrames(1); !r.ok) return r;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (until == "frames") return StepResult::pass(); // plain wait: `frames` menu frames, 5 ms apart
        return StepResult::fail("timed out waiting for " + until);
    });

    devtools::registerOp("net_peer_expect", [](devtools::Context&, const json& a) {
        auto p = thePeer();
        if (!p) return StepResult::fail("no peer");
        std::lock_guard l(p->mu);
        if (!p->uiLobby) return StepResult::fail("peer got no lobby state");
        const auto& u = *p->uiLobby;
        if (a.contains("ui_ready") && u.ready != a["ui_ready"].get<bool>())
            return StepResult::fail(std::format("ui ready {}", u.ready));
        if (a.contains("ui_track") && u.track != a["ui_track"].get<int>())
            return StepResult::fail(std::format("ui track {}", u.track));
        if (a.contains("ui_name") && u.name != a["ui_name"].get<std::string>())
            return StepResult::fail("ui name " + u.name);
        if (a.contains("chat")) {
            const auto want = a["chat"].get<std::string>();
            bool found = false;
            for (const auto& ch : p->chats) found |= ch.text == want;
            if (!found) {
                std::string got;
                for (const auto& ch : p->chats) got += std::format(" [{}: {}]", ch.name, ch.text);
                return StepResult::fail("chat not received: " + want + "; got" + got);
            }
        }
        if (a.contains("finished") && p->finished != a["finished"].get<bool>()) return StepResult::fail("finished");
        return StepResult::pass(std::format("ui {} ready {} track {}; peer ET {:.3f} ui ET {:.3f}", u.name, u.ready,
                                            u.track, p->localET, p->remoteET));
    });

    devtools::registerOp("net_race_bind", [](devtools::Context& c, const json&) {
        auto* r = race::activeRace();
        if (!r) return StepResult::fail("no race running");
        if (r->session().setup().type != game::RaceType::Multiplayer) return StepResult::fail("not a multiplayer race");
        c.scratch["race_setup"] = std::make_shared<race::RaceSetup>(r->session().setup());
        return StepResult::pass(std::format("track {}", r->session().setup().location));
    });

    devtools::registerOp("net_peer_stop", [](devtools::Context&, const json&) {
        thePeer().reset();
        return StepResult::pass();
    });
}

} // namespace hr::net_ui
