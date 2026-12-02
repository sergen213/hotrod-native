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
    std::shared_ptr<net::NetSession> net;   // g_NetFramework (0x49a950) + g_LobbyNet (0x49e978) (survives lobby -> race -> lobby)
    std::shared_ptr<net::RaceLink> link;    // the race in progress / just finished
    std::vector<net::SessionInfo> sessions; // enumerated sessions (cpDPFrame +0x30)
    int selected = 0;                       // selected session row (MP setup screen +0x384)
    bool searchDone = false;                // g_MpSearchDone (0x4a0b00)
    bool notifyGameSpy = true;              // g_NotifyGameSpy (0x4a07ec) (default 1)
    bool hostFlag = false;                  // we host (cpGameStats +0x308)
    bool localReady = false, remoteReady = false; // racer ready flags (cpGameStats +0x314 / +0x318)
    int track = 0;                          // g_RaceLocation (0x4a04f0)
    bool racing = false;                    // g_LobbyPeersRacing (0x49e980)
    std::optional<net::LobbyState> remote;  // peer record (g_LobbyPeerManager (0x4a01c8) +0x820[0])
    int wins = 0, losses = 0, ties = 0;     // g_MpLocalWins (0x4a07fc) / 0800 / 0804
    float lastLocal = 0, lastRemote = 0;    // g_PlayerET (0x4a07d0) / 07cc
    int winner = 0;                         // winner banner: 1 local, 2 remote (lobby screen +0x3e5c)
    bool prizePaid = false;                 // wager paid out (lobby screen +0x3e60)

    std::string playerName(ui::MenuSystem& m) const; // g_ProfileName (0x4a0c38)
    int localRep(ui::MenuSystem& m) const;           // Profile_GetTotalRespect (0x463b60)
    net::CarInfo localCar(ui::MenuSystem& m) const;  // Car_BuildRaceCarRecord (0x408b20) of the current car
    net::LanBrowser& browser();
    void resetPeers();
    void shutdown(); // Net_Shutdown (0x412e80) (session closed, back to defaults)

private:
    std::unique_ptr<net::LanBrowser> browser_;
};

std::shared_ptr<MpState> sharedState();
void registerSelfTestOps(); // net_* ops (net_ui/selftest_ops.cpp)

} // namespace hr::net_ui
