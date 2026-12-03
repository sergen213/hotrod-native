#include "net/session.h"

#include <cerrno>
#include <cstring>
#include <format>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "core/log.h"

namespace hr::net {
namespace {

using Clock = std::chrono::steady_clock;

// Sockets are ints on every platform: Windows SOCKET handles fit in 32 bits (and INVALID_SOCKET becomes -1).
#ifdef _WIN32
constexpr int kNoSignal = 0;
int lastError() { return WSAGetLastError(); }
bool wouldBlock(int e) { return e == WSAEWOULDBLOCK; }
bool interrupted(int e) { return e == WSAEINTR; }
bool connectPending(int e) { return e == WSAEWOULDBLOCK; }
void closeSocket(int fd) { ::closesocket(static_cast<SOCKET>(fd)); }
int nonBlocking(SOCKET s) {
    u_long on = 1;
    if (s == INVALID_SOCKET || ::ioctlsocket(s, FIONBIO, &on) != 0) {
        if (s != INVALID_SOCKET) ::closesocket(s);
        return -1;
    }
    return static_cast<int>(s);
}
int openSocket(int type) {
    [[maybe_unused]] static const bool started = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return nonBlocking(::socket(AF_INET, type, 0));
}
int acceptSocket(int listenFd) { return nonBlocking(::accept(static_cast<SOCKET>(listenFd), nullptr, nullptr)); }
// SO_REUSEADDR on Windows lets a second process bind the same port; the default already allows a quick rebind.
void reuseAddress(int) {}
// 1 = connected or failed (SO_ERROR tells), 0 = pending. select: WSAPoll misses failed connects before Windows 10 2004.
int connectDone(int fd) {
    fd_set w, e;
    FD_ZERO(&w);
    FD_ZERO(&e);
    FD_SET(static_cast<SOCKET>(fd), &w);
    FD_SET(static_cast<SOCKET>(fd), &e);
    timeval zero{};
    return ::select(0, nullptr, &w, &e, &zero) > 0 ? 1 : 0;
}
#else
constexpr int kNoSignal = MSG_NOSIGNAL;
int lastError() { return errno; }
bool wouldBlock(int e) { return e == EAGAIN || e == EWOULDBLOCK; }
bool interrupted(int e) { return e == EINTR; }
bool connectPending(int e) { return e == EINPROGRESS; }
void closeSocket(int fd) { ::close(fd); }
int openSocket(int type) { return ::socket(AF_INET, type | SOCK_NONBLOCK | SOCK_CLOEXEC, 0); }
int acceptSocket(int listenFd) { return ::accept4(listenFd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC); }
void setOpt(int fd, int level, int name, int value);
void reuseAddress(int fd) { setOpt(fd, SOL_SOCKET, SO_REUSEADDR, 1); }
int connectDone(int fd) {
    pollfd p{fd, POLLOUT, 0};
    return ::poll(&p, 1, 0) > 0 ? 1 : 0;
}
#endif

void setOpt(int fd, int level, int name, int value) {
    ::setsockopt(fd, level, name, reinterpret_cast<const char*>(&value), sizeof value);
}

// Broadcast address of every IPv4 interface that has one.
std::vector<in_addr> broadcastAddresses() {
    std::vector<in_addr> out;
#ifdef _WIN32
    ULONG size = 16 * 1024;
    std::vector<std::uint8_t> buf;
    ULONG r = ERROR_BUFFER_OVERFLOW;
    for (int tries = 0; tries < 3 && r == ERROR_BUFFER_OVERFLOW; ++tries) {
        buf.resize(size);
        r = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                 nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &size);
    }
    if (r != NO_ERROR) return out;
    for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            if (u->Address.lpSockaddr->sa_family != AF_INET || u->OnLinkPrefixLength >= 32) continue;
            in_addr b = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr;
            b.s_addr |= htonl(0xFFFFFFFFu >> u->OnLinkPrefixLength);
            out.push_back(b);
        }
    }
#else
    ifaddrs* ifs = nullptr;
    if (getifaddrs(&ifs) != 0) return out;
    for (auto* i = ifs; i; i = i->ifa_next)
        if (i->ifa_broadaddr && i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_BROADCAST))
            out.push_back(reinterpret_cast<sockaddr_in*>(i->ifa_broadaddr)->sin_addr);
    freeifaddrs(ifs);
#endif
    return out;
}

bool resolve(const std::string& host, std::uint16_t port, sockaddr_in& out) {
    std::memset(&out, 0, sizeof out);
    out.sin_family = AF_INET;
    out.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &out.sin_addr) == 1) return true;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return false;
    out.sin_addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
    freeaddrinfo(res);
    return true;
}

int udpSocket(std::uint16_t bindPort) {
    const int fd = openSocket(SOCK_DGRAM);
    if (fd < 0) return -1;
    reuseAddress(fd);
    setOpt(fd, SOL_SOCKET, SO_BROADCAST, 1);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(bindPort);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) { closeSocket(fd); return -1; }
    return fd;
}

void closeFd(int& fd) {
    if (fd >= 0) closeSocket(fd);
    fd = -1;
}

std::string sessionNameFor(const std::string& player) { return std::format("{}'s Game", player); } // s_SessionNameFmt @0x48873c

} // namespace

// ---------------------------------------------------------------------------------------------------------
// LanBrowser

LanBrowser::LanBrowser() : fd_(udpSocket(0)) {}
LanBrowser::~LanBrowser() { closeFd(fd_); }

bool LanBrowser::query(const std::string& target, std::uint16_t port) {
    sessions_.clear();
    sockaddr_in to{};
    if (fd_ < 0 || !resolve(target, port, to)) return false;
    const auto q = encodeQuery();
    auto send = [&](sockaddr_in a) {
        return ::sendto(fd_, reinterpret_cast<const char*>(q.data()), static_cast<int>(q.size()), 0,
                        reinterpret_cast<sockaddr*>(&a), sizeof a) == static_cast<ssize_t>(q.size());
    };
    bool ok = send(to); // may fail without a default route; the per-interface sends below still count
    // 255.255.255.255 leaves through the default route only (and not to this machine): also hit every interface's
    // own broadcast address and loopback, as DirectPlay's broadcast enumeration reached all local networks.
    if (to.sin_addr.s_addr == htonl(INADDR_BROADCAST)) {
        for (const in_addr b : broadcastAddresses()) {
            sockaddr_in a = to;
            a.sin_addr = b;
            ok |= send(a);
        }
        sockaddr_in lo = to;
        lo.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ok |= send(lo);
    }
    return ok;
}

bool LanBrowser::poll() {
    bool changed = false;
    std::uint8_t buf[512];
    for (;;) {
        sockaddr_in from{};
        socklen_t len = sizeof from;
        const ssize_t n =
            ::recvfrom(fd_, reinterpret_cast<char*>(buf), sizeof buf, 0, reinterpret_cast<sockaddr*>(&from), &len);
        if (n < 0) break;
        const auto r = decodeSessionReply({buf, static_cast<std::size_t>(n)});
        // Only joinable sessions of this game version are listed (DPENUMSESSIONS_AVAILABLE + application GUID).
        if (!r || r->version != kProtocolVersion || r->players >= r->maxPlayers) continue;
        char ip[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
        SessionInfo s{r->name, ip, r->port, r->players, r->maxPlayers, r->track};
        bool dup = false; // one host answers on several interfaces: list it once
        for (auto& e : sessions_)
            if ((e.address == s.address || e.name == s.name) && e.port == s.port) dup = true;
        if (!dup) sessions_.push_back(std::move(s));
        changed = true;
    }
    return changed;
}

const std::vector<SessionInfo>& LanBrowser::search(const std::string& target, std::uint16_t port,
                                                   std::chrono::milliseconds wait) {
    if (query(target, port)) {
        const auto end = Clock::now() + wait;
        while (Clock::now() < end) {
            poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        poll();
    }
    return sessions_;
}

// ---------------------------------------------------------------------------------------------------------
// Connection: u16 frame length (type byte + body), u8 type, body.

struct NetSession::Conn {
    int fd = -1;
    bool connecting = false;
    std::vector<std::uint8_t> in, out;
    Clock::time_point opened = Clock::now();

    explicit Conn(int f) : fd(f) {
        setOpt(fd, IPPROTO_TCP, TCP_NODELAY, 1); // per-frame car state
        setOpt(fd, SOL_SOCKET, SO_KEEPALIVE, 1);
        setOpt(fd, IPPROTO_TCP, TCP_KEEPIDLE, 5);
        setOpt(fd, IPPROTO_TCP, TCP_KEEPINTVL, 2);
        setOpt(fd, IPPROTO_TCP, TCP_KEEPCNT, 5);
    }
    ~Conn() { closeFd(fd); }

    void queue(MsgType t, const std::vector<std::uint8_t>& body) {
        const std::size_t n = body.size() + 1;
        out.push_back(static_cast<std::uint8_t>(n));
        out.push_back(static_cast<std::uint8_t>(n >> 8));
        out.push_back(static_cast<std::uint8_t>(t));
        out.insert(out.end(), body.begin(), body.end());
    }
    bool flush() {
        while (!out.empty() && !connecting) {
            const ssize_t k = ::send(fd, reinterpret_cast<const char*>(out.data()), static_cast<int>(out.size()), kNoSignal);
            const int e = k < 0 ? lastError() : 0;
            if (k > 0) {
                out.erase(out.begin(), out.begin() + k);
            } else if (k < 0 && interrupted(e)) {
                continue;
            } else {
                return k < 0 && wouldBlock(e);
            }
        }
        return true;
    }
    bool read() {
        std::uint8_t buf[4096];
        for (;;) {
            const ssize_t k = ::recv(fd, reinterpret_cast<char*>(buf), sizeof buf, 0);
            const int e = k < 0 ? lastError() : 0;
            if (k > 0) {
                in.insert(in.end(), buf, buf + k);
            } else if (k == 0) {
                return false;
            } else if (interrupted(e)) {
                continue;
            } else {
                return wouldBlock(e);
            }
        }
    }
    // 1 = frame extracted, 0 = need more, -1 = protocol error.
    int frame(MsgType& t, std::vector<std::uint8_t>& body, std::size_t& consumed) {
        if (in.size() - consumed < 2) return 0;
        const std::size_t n = in[consumed] | (std::size_t(in[consumed + 1]) << 8);
        if (n == 0 || n > kMaxFrame + 1) return -1;
        if (in.size() - consumed < 2 + n) return 0;
        t = static_cast<MsgType>(in[consumed + 2]);
        body.assign(in.begin() + static_cast<std::ptrdiff_t>(consumed + 3),
                    in.begin() + static_cast<std::ptrdiff_t>(consumed + 2 + n));
        consumed += 2 + n;
        return 1;
    }
};

// ---------------------------------------------------------------------------------------------------------
// NetSession

NetSession::NetSession() = default;
NetSession::~NetSession() { close(); }

bool NetSession::hasPeer() const { return peer_ && (role_ == Role::Host || welcomed_); }

bool NetSession::host(const std::string& playerName, std::uint16_t port) {
    close();
    const int fd = openSocket(SOCK_STREAM);
    if (fd < 0) return false;
    reuseAddress(fd);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(fd, 4) != 0) {
        core::log::warn("net: cannot listen on TCP {}: error {}", port, lastError());
        closeSocket(fd);
        return false;
    }
    listenFd_ = fd;
    udpFd_ = udpSocket(port);
    if (udpFd_ < 0) core::log::warn("net: discovery port UDP {} unavailable; join by IP only", port);
    role_ = Role::Host;
    name_ = playerName.substr(0, kNameMax);
    sessionName_ = sessionNameFor(name_);
    port_ = port;
    core::log::info("net: hosting \"{}\" on port {}", sessionName_, port);
    return true;
}

bool NetSession::join(const std::string& address, std::uint16_t port, const std::string& playerName) {
    close();
    sockaddr_in to{};
    if (!resolve(address, port, to)) return false;
    const int fd = openSocket(SOCK_STREAM);
    if (fd < 0) return false;
    if (::connect(fd, reinterpret_cast<sockaddr*>(&to), sizeof to) != 0 && !connectPending(lastError())) {
        closeSocket(fd);
        return false;
    }
    peer_ = std::make_unique<Conn>(fd);
    peer_->connecting = true;
    name_ = playerName.substr(0, kNameMax);
    port_ = port;
    role_ = Role::Client;
    welcomed_ = false;
    peer_->queue(MsgType::Hello, encode(Hello{kProtocolVersion, name_}));
    return true;
}

void NetSession::close() {
    if (peer_ && !peer_->connecting) {
        peer_->queue(MsgType::Bye, {});
        peer_->flush();
    }
    peer_.reset();
    pending_.clear();
    closeFd(listenFd_);
    closeFd(udpFd_);
    role_ = Role::None;
    welcomed_ = false;
    peerName_.clear();
    sessionName_.clear();
}

void NetSession::send(MsgType t, const std::vector<std::uint8_t>& body) {
    if (!hasPeer()) return;
    peer_->queue(t, body);
    if (!peer_->flush()) dropPeer(true);
}

void NetSession::sendLobby(const LobbyState& s) {
    if (role_ == Role::Host) track_ = s.track;
    send(MsgType::LobbyState, encode(s));
}
void NetSession::sendChat(const ChatLine& c) { send(MsgType::Chat, encode(c)); }
void NetSession::sendStartRace() {
    if (role_ == Role::Host) send(MsgType::StartRace, {});
}
void NetSession::sendLoaded() { send(MsgType::Loaded, {}); }
void NetSession::sendCar(const CarState& c) { send(MsgType::CarState, encode(c)); }
void NetSession::sendFinish(double et) { send(MsgType::FinishTime, encodeFinish(et)); }

bool NetSession::nextEvent(NetEvent& out) {
    if (events_.empty()) return false;
    out = std::move(events_.front());
    events_.pop_front();
    return true;
}

void NetSession::dropPeer(bool notify) {
    const bool wasClient = role_ == Role::Client;
    const bool wasWelcomed = welcomed_;
    peer_.reset();
    peerName_.clear();
    welcomed_ = false;
    if (!wasClient) {
        if (notify) push({.kind = NetEvent::Kind::PeerLeft});
        return;
    }
    if (!wasWelcomed) { // connect / handshake failed
        role_ = Role::None;
        push({.kind = NetEvent::Kind::Disconnected});
        return;
    }
    // The host left: DirectPlay (DPSESSION_MIGRATEHOST) makes the remaining player host (Net_HandleSystemMessage (0x410e50) 0x101).
    push({.kind = NetEvent::Kind::PeerLeft});
    const std::string me = name_;
    if (host(me, port_)) push({.kind = NetEvent::Kind::BecameHost});
    else push({.kind = NetEvent::Kind::Disconnected});
}

void NetSession::serveDiscovery() {
    if (udpFd_ < 0) return;
    std::uint8_t buf[64];
    for (;;) {
        sockaddr_in from{};
        socklen_t len = sizeof from;
        const ssize_t n =
            ::recvfrom(udpFd_, reinterpret_cast<char*>(buf), sizeof buf, 0, reinterpret_cast<sockaddr*>(&from), &len);
        if (n < 0) break;
        if (!isQuery({buf, static_cast<std::size_t>(n)}) || peer_) continue; // full sessions stay silent
        const auto r = encode(SessionReply{kProtocolVersion, port_, 1, kMaxPlayers, track_, sessionName_});
        ::sendto(udpFd_, reinterpret_cast<const char*>(r.data()), static_cast<int>(r.size()), 0,
                 reinterpret_cast<sockaddr*>(&from), len);
    }
}

void NetSession::handleFrame(MsgType t, std::span<const std::uint8_t> body) {
    using K = NetEvent::Kind;
    switch (t) {
    case MsgType::Welcome:
        if (role_ == Role::Client && !welcomed_) {
            if (auto w = decodeWelcome(body)) {
                welcomed_ = true;
                peerName_ = w->hostName;
                sessionName_ = w->sessionName;
                push({.kind = K::PeerJoined, .peerName = peerName_});
            }
        }
        return;
    case MsgType::Reject:
    case MsgType::Kick: {
        NetEvent e{.kind = K::Rejected};
        if (t == MsgType::Reject && !body.empty()) e.reason = static_cast<RejectReason>(body[0]);
        close();
        push(std::move(e));
        return;
    }
    case MsgType::Bye:
        dropPeer(true);
        return;
    case MsgType::Hello:
        return;
    default:
        break;
    }
    if (!hasPeer()) return;
    NetEvent e{.kind = K::Lobby, .peerName = peerName_};
    switch (t) {
    case MsgType::LobbyState:
        if (auto l = decodeLobby(body)) e.lobby = *l; else return;
        break;
    case MsgType::Chat:
        if (auto c = decodeChat(body)) { e.kind = K::Chat; e.chat = *c; } else return;
        break;
    case MsgType::StartRace:
        if (role_ != Role::Client) return; // only the host starts (lobby RACE!! is host-only)
        e.kind = K::StartRace;
        break;
    case MsgType::Loaded:
        e.kind = K::Loaded;
        break;
    case MsgType::CarState:
        if (auto c = decodeCarState(body)) { e.kind = K::Car; e.car = *c; } else return;
        break;
    case MsgType::FinishTime:
        if (auto et = decodeFinish(body)) { e.kind = K::Finish; e.et = *et; } else return;
        break;
    default:
        core::log::debug("net: ignoring message type {}", static_cast<int>(t));
        return;
    }
    push(std::move(e));
}

void NetSession::poll() {
    if (role_ == Role::None) return;
    const auto now = Clock::now();

    if (role_ == Role::Host) {
        serveDiscovery();
        for (;;) {
            const int fd = acceptSocket(listenFd_);
            if (fd < 0) break;
            pending_.push_back(std::make_unique<Conn>(fd));
        }
        for (auto it = pending_.begin(); it != pending_.end();) {
            Conn& c = **it;
            bool drop = !c.read() || now - c.opened > timing_.connect;
            MsgType t{};
            std::vector<std::uint8_t> body;
            std::size_t used = 0;
            if (!drop && c.frame(t, body, used) != 0) {
                const auto h = t == MsgType::Hello ? decodeHello(body) : std::nullopt;
                std::optional<RejectReason> why;
                if (!h) why = RejectReason::BadHello;
                else if (h->version != kProtocolVersion) why = RejectReason::Version;
                else if (peer_) why = RejectReason::Full; // original: host kicks the 3rd player (type 6)
                if (why) {
                    c.queue(MsgType::Reject, {static_cast<std::uint8_t>(*why)});
                    c.flush();
                    drop = true;
                } else {
                    c.in.erase(c.in.begin(), c.in.begin() + static_cast<std::ptrdiff_t>(used));
                    peer_ = std::move(*it);
                    it = pending_.erase(it);
                    peerName_ = h->name;
                    peer_->queue(MsgType::Welcome, encode(Welcome{name_, sessionName_}));
                    push({.kind = NetEvent::Kind::PeerJoined, .peerName = peerName_});
                    continue;
                }
            }
            if (drop) it = pending_.erase(it);
            else ++it;
        }
    }

    if (!peer_) return;
    Conn& c = *peer_;
    if (c.connecting) {
        if (connectDone(c.fd)) {
            int err = 0;
            socklen_t len = sizeof err;
            getsockopt(c.fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len);
            if (err != 0) { dropPeer(true); return; }
            c.connecting = false;
        } else if (now - c.opened > timing_.connect) {
            dropPeer(true);
            return;
        } else {
            return;
        }
    }
    const bool alive = c.read();
    std::size_t used = 0;
    MsgType t{};
    std::vector<std::uint8_t> body;
    for (;;) {
        const int r = c.frame(t, body, used);
        if (r < 0) { dropPeer(true); return; }
        if (r == 0) break;
        Conn* before = peer_.get();
        handleFrame(t, body);
        if (peer_.get() != before || !peer_) return; // dropped / migrated / rejected inside
    }
    c.in.erase(c.in.begin(), c.in.begin() + static_cast<std::ptrdiff_t>(used));
    if (!alive) { dropPeer(true); return; }
    if (!c.flush()) dropPeer(true);
}

} // namespace hr::net
