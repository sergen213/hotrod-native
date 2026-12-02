// State the four multiplayer screens share (the original's globals, multiplayer.md "Global state").
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "net/race_link.h"
#include "net/session.h"

namespace hr::ui {
class MenuSystem;
}

namespace hr::net_ui {

struct MpState {
    std::shared_ptr<net::NetSession> net;   // DAT_0049a950 + DAT_0049e978 (survives lobby -> race -> lobby)
    std::shared_ptr<net::RaceLink> link;    // the race in progress / just finished
    std::vector<net::SessionInfo> sessions; // net+0x30 enumerated sessions
    int selected = 0;                       // setup +0x384
    bool searchDone = false;                // DAT_004a0b00
    bool notifyGameSpy = true;              // DAT_004a07ec (default 1)
    bool hostFlag = false;                  // race+0x308
    bool localReady = false, remoteReady = false; // race+0x314 / +0x318
    int track = 0;                          // DAT_004a04f0
    bool racing = false;                    // DAT_0049e980
    std::optional<net::LobbyState> remote;  // peer record (DAT_004a01c8 +0x820[0])
    int wins = 0, losses = 0, ties = 0;     // DAT_004a07fc / 0800 / 0804
    float lastLocal = 0, lastRemote = 0;    // DAT_004a07d0 / 07cc
    int winner = 0;                         // lobby +0x3e5c
    bool prizePaid = false;                 // lobby +0x3e60

    std::string playerName(ui::MenuSystem& m) const; // DAT_004a0c38
    int localRep(ui::MenuSystem& m) const;           // FUN_00463b60
    net::CarInfo localCar(ui::MenuSystem& m) const;  // FUN_00408b20 of the current car
    net::LanBrowser& browser();
    void resetPeers();
    void shutdown(); // FUN_00412e80 (session closed, back to defaults)

private:
    std::unique_ptr<net::LanBrowser> browser_;
};

std::shared_ptr<MpState> sharedState();
void registerSelfTestOps(); // net_* ops (net_ui/selftest_ops.cpp)

} // namespace hr::net_ui
