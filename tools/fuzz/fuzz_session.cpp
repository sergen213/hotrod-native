// LAN session receive path (net/session.cpp): the TCP frame splitter and frame dispatch of a real NetSession
// over loopback. First byte: even = we are the host and the input is what a joining client sends (Hello
// first), odd = we joined and the input is what the host sends (Welcome first). The input is streamed in
// chunks whose sizes come from the second byte, so frames straddle reads.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "fuzz_common.h"
#include "net/session.h"

using namespace hr::net;

namespace {

std::uint16_t basePort()
{
    static const auto p = static_cast<std::uint16_t>(20000 + ::getpid() % 20000);
    return p;
}

int listenOn(std::uint16_t port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    const int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons(port);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(fd, 4) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

int connectTo(std::uint16_t port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons(port);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

void pump(NetSession& s)
{
    s.poll();
    NetEvent e;
    while (s.nextEvent(e)) {}
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    static const bool quiet = (hr::core::log::setLevel(hr::core::log::Level::Off), true);
    (void)quiet;
    if (size < 2) return 0;
    const bool asHost = !(data[0] & 1);
    const std::size_t chunk = std::size_t(data[1]) * 4 + 1;
    data += 2;
    size -= 2;
    NetSession s;
    int peer = -1, lfd = -1;
    if (asHost) {
        if (!s.host("FUZZHOST", basePort())) return 0;
        peer = connectTo(basePort());
    } else {
        lfd = listenOn(static_cast<std::uint16_t>(basePort() + 1));
        if (lfd < 0 || !s.join("127.0.0.1", static_cast<std::uint16_t>(basePort() + 1), "FUZZJOIN")) {
            if (lfd >= 0) ::close(lfd);
            return 0;
        }
        peer = ::accept4(lfd, nullptr, nullptr, SOCK_CLOEXEC);
    }
    if (peer >= 0) {
        for (std::size_t off = 0; off < size; off += chunk) {
            const std::size_t n = std::min(chunk, size - off);
            if (::send(peer, data + off, n, MSG_NOSIGNAL) != ssize_t(n)) break;
            pump(s);
        }
        ::shutdown(peer, SHUT_WR);
        for (int i = 0; i < 4; ++i) pump(s);
        ::close(peer);
        pump(s);
    }
    s.close();
    if (lfd >= 0) ::close(lfd);
    return 0;
}
