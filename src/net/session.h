// LAN session layer replacing the original's DirectPlay 4 framework (cpDPFrame / cpDPSession, multiplayer.md §2):
//   LanBrowser  = "Get sessions" / "Join internet" enumeration (EnumSessions DPENUMSESSIONS_AVAILABLE)
//   NetSession  = host ("%s's Game", max 2 players) / join, reliable ordered messages, keep-alive, host migration
// Everything is non-blocking and polled from the game loop (the original used a receive thread feeding a
// mutex-protected queue drained once per frame by Net_PollMessages (0x410fe0); same observable ordering).
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "net/protocol.h"

namespace hr::net {

struct SessionInfo {
    std::string name;    // "Bob's Game" (UI session window shows this)
    std::string address; // IPv4 dotted
    std::uint16_t port = kDefaultPort;
    int players = 1;
    int maxPlayers = kMaxPlayers;
    int track = 0;
};

class LanBrowser {
public:
    LanBrowser();
    ~LanBrowser();
    LanBrowser(const LanBrowser&) = delete;
    LanBrowser& operator=(const LanBrowser&) = delete;

    // Sends a query and clears the list. target: "255.255.255.255" (LAN broadcast) or a host IP/name
    // (Join internet). False when the target does not resolve or the datagram cannot be sent.
    bool query(const std::string& target = "255.255.255.255", std::uint16_t port = kDefaultPort);
    // Collects replies (non-blocking); returns true when the list changed.
    bool poll();
    // query + poll for `wait` (the original enumeration blocks too, behind the "please wait" panel).
    const std::vector<SessionInfo>& search(const std::string& target = "255.255.255.255",
                                           std::uint16_t port = kDefaultPort,
                                           std::chrono::milliseconds wait = std::chrono::milliseconds(500));
    const std::vector<SessionInfo>& sessions() const { return sessions_; }

private:
    int fd_ = -1;
    std::vector<SessionInfo> sessions_;
};

enum class Role { None, Host, Client };

struct NetEvent {
    enum class Kind {
        PeerJoined,   // host: a client was admitted; client: Welcome received (peerName = host)
        PeerLeft,     // the other player left / timed out (DPSYS_DESTROYPLAYERORGROUP)
        BecameHost,   // client whose host left now hosts its own session (DPSYS_HOST, MIGRATEHOST)
        Lobby,        // lobby
        Chat,         // chat
        StartRace,    // host started the race (client must load the race now)
        Loaded,       // peer finished loading the race level
        Car,          // car
        Finish,       // et
        Rejected,     // reason; session is closed (original: Kick -> main menu)
        Disconnected, // connection lost and no migration possible / connect failed
    };
    Kind kind = Kind::Lobby;
    std::string peerName{};
    LobbyState lobby{};
    ChatLine chat{};
    CarState car{};
    double et = 0;
    RejectReason reason = RejectReason::Full;
};

class NetSession {
public:
    // Dead peers are found by TCP keep-alive (idle 5 s, 2 s x 5 probes), so screens that do not poll (garage,
    // profile while in a multiplayer session) never time the peer out; DirectPlay's KEEPALIVE ran in dplayx too.
    struct Timing {
        std::chrono::milliseconds connect{5000}; // join attempt / pending Hello
    };

    NetSession();
    ~NetSession();
    NetSession(const NetSession&) = delete;
    NetSession& operator=(const NetSession&) = delete;

    void setTiming(const Timing& t) { timing_ = t; }

    // Host: listen on TCP `port` and answer discovery on UDP `port` while a slot is free.
    bool host(const std::string& playerName, std::uint16_t port = kDefaultPort);
    // Client: non-blocking connect; PeerJoined, Rejected or Disconnected follows from poll().
    bool join(const std::string& address, std::uint16_t port, const std::string& playerName);
    void close(); // sends Bye, back to Role::None

    void poll(); // network I/O; queues events
    bool nextEvent(NetEvent& out);
    // Puts an event back at the end of the queue (the race hands lobby events on to the lobby screen).
    void defer(NetEvent e) { events_.push_back(std::move(e)); }

    // Game messages (dropped silently without a peer, like a DirectPlay send to an empty session).
    void sendLobby(const LobbyState& s);
    void sendChat(const ChatLine& c);
    void sendStartRace(); // host only
    void sendLoaded();
    void sendCar(const CarState& c);
    void sendFinish(double et);

    Role role() const { return role_; }
    bool isHost() const { return role_ == Role::Host; }
    bool hasPeer() const;
    const std::string& sessionName() const { return sessionName_; }
    const std::string& peerName() const { return peerName_; }
    std::uint16_t port() const { return port_; }

private:
    struct Conn;
    void send(MsgType t, const std::vector<std::uint8_t>& body);
    void dropPeer(bool notify);
    void handleFrame(MsgType t, std::span<const std::uint8_t> body);
    void serveDiscovery();
    void push(NetEvent e) { events_.push_back(std::move(e)); }

    Role role_ = Role::None;
    Timing timing_;
    std::string name_, sessionName_, peerName_;
    std::uint16_t port_ = 0;
    int listenFd_ = -1, udpFd_ = -1;
    std::unique_ptr<Conn> peer_;    // admitted peer (host) or the host (client)
    std::vector<std::unique_ptr<Conn>> pending_; // host: connections waiting for Hello
    bool welcomed_ = false;         // client: Welcome received
    std::deque<NetEvent> events_;
    int track_ = 0;                 // last lobby track, advertised in discovery replies
};

} // namespace hr::net
