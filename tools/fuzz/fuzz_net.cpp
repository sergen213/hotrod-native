// LAN protocol decoders (net/protocol.cpp): every decoder on raw input, and decode(encode(x)) == x for
// whatever decodes successfully.
#include "net/protocol.h"
#include "fuzz_common.h"

using namespace hr::net;

template <class T, class D>
static void roundTrip(const std::optional<T>& v, D decode)
{
    if (!v) return;
    const auto once = encode(*v);
    const auto again = decode(std::span<const std::uint8_t>(once));
    if (!again || encode(*again) != once) __builtin_trap(); // byte compare: NaN floats are legal payloads
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const std::span<const std::uint8_t> in(data, size);
    roundTrip(decodeLobby(in), [](auto s) { return decodeLobby(s); });
    roundTrip(decodeChat(in), [](auto s) { return decodeChat(s); });
    roundTrip(decodeCarState(in), [](auto s) { return decodeCarState(s); });
    roundTrip(decodeHello(in), [](auto s) { return decodeHello(s); });
    roundTrip(decodeWelcome(in), [](auto s) { return decodeWelcome(s); });
    roundTrip(decodeSessionReply(in), [](auto s) { return decodeSessionReply(s); });
    if (auto v = decodeFinish(in)) (void)decodeFinish(encodeFinish(*v));
    (void)isQuery(in);
    return 0;
}
