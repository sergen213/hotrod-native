#include "net/protocol.h"

#include <algorithm>
#include <bit>

namespace hr::net {
namespace {

constexpr std::uint32_t kHelloMagic = 0x44535248;  // "HRSD"
constexpr std::uint32_t kQueryMagic = 0x51535248;  // "HRSQ"
constexpr std::uint32_t kReplyMagic = 0x52535248;  // "HRSR"

struct Writer {
    std::vector<std::uint8_t> b;
    void u8(std::uint32_t v) { b.push_back(static_cast<std::uint8_t>(v)); }
    void u16(std::uint32_t v) { u8(v); u8(v >> 8); }
    void u32(std::uint32_t v) { u16(v); u16(v >> 16); }
    void f32(float v) { u32(std::bit_cast<std::uint32_t>(v)); }
    void f64(double v) { auto x = std::bit_cast<std::uint64_t>(v); u32(static_cast<std::uint32_t>(x)); u32(static_cast<std::uint32_t>(x >> 32)); }
    void str(const std::string& s, std::size_t max) {
        const std::size_t n = std::min(s.size(), max); // strncpy-style truncation of the original fixed arrays
        u8(static_cast<std::uint32_t>(n));
        b.insert(b.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n));
    }
};

struct Reader {
    std::span<const std::uint8_t> s;
    std::size_t p = 0;
    bool ok = true;
    bool need(std::size_t n) { if (p + n > s.size()) ok = false; return ok; }
    std::uint32_t u8() { return need(1) ? s[p++] : 0; }
    std::uint32_t u16() { auto lo = u8(); return lo | (u8() << 8); }
    std::uint32_t u32() { auto lo = u16(); return lo | (u16() << 16); }
    float f32() { return std::bit_cast<float>(u32()); }
    double f64() { std::uint64_t lo = u32(); std::uint64_t hi = u32(); return std::bit_cast<double>(lo | (hi << 32)); }
    std::string str(std::size_t max) {
        const std::size_t n = u8();
        if (n > max || !need(n)) { ok = false; return {}; }
        std::string r(reinterpret_cast<const char*>(s.data() + p), n);
        p += n;
        return r;
    }
    bool done() const { return ok && p == s.size(); }
};

void putMods(Writer& w, const physics::Mods& m) {
    for (float v : {m.maxSpd, m.hp, m.gearLo, m.gearHi, m.wTrac, m.sTrac, m.clutch}) w.f32(v); // record +0xd4 order
}
physics::Mods getMods(Reader& r) {
    physics::Mods m;
    for (float* v : {&m.maxSpd, &m.hp, &m.gearLo, &m.gearHi, &m.wTrac, &m.sTrac, &m.clutch}) *v = r.f32();
    return m;
}

} // namespace

bool CarInfo::operator==(const CarInfo& o) const {
    const auto mods = [](const physics::Mods& m) {
        return std::array{m.maxSpd, m.hp, m.gearLo, m.gearHi, m.wTrac, m.sTrac, m.clutch};
    };
    return cmx == o.cmx && color == o.color && gloss == o.gloss && decal == o.decal && rims == o.rims &&
           mods(this->mods) == mods(o.mods) && quarterTime == o.quarterTime && nitroLevel == o.nitroLevel;
}

bool LobbyState::operator==(const LobbyState& o) const {
    return name == o.name && ready == o.ready && track == o.track && isHost == o.isHost &&
           notifyGameSpy == o.notifyGameSpy && racing == o.racing && car == o.car && betTier == o.betTier && rep == o.rep;
}

std::vector<std::uint8_t> encode(const LobbyState& l) {
    Writer w;
    w.str(l.name, kNameMax);
    w.u8(l.ready); w.u16(static_cast<std::uint32_t>(l.track)); w.u8(l.isHost); w.u8(l.notifyGameSpy); w.u8(l.racing);
    w.str(l.car.cmx, kTextMax);
    for (float c : l.car.color) w.f32(c);
    w.u8(static_cast<std::uint32_t>(l.car.gloss));
    w.str(l.car.decal, kTextMax);
    w.str(l.car.rims, kTextMax);
    putMods(w, l.car.mods);
    w.f32(l.car.quarterTime);
    w.u16(static_cast<std::uint32_t>(l.car.nitroLevel));
    w.u16(static_cast<std::uint32_t>(l.betTier));
    w.u16(static_cast<std::uint32_t>(l.rep));
    return std::move(w.b);
}

std::optional<LobbyState> decodeLobby(std::span<const std::uint8_t> s) {
    Reader r{s};
    LobbyState l;
    l.name = r.str(kNameMax);
    l.ready = r.u8() != 0;
    l.track = static_cast<int>(r.u16());
    l.isHost = r.u8() != 0;
    l.notifyGameSpy = r.u8() != 0;
    l.racing = r.u8() != 0;
    l.car.cmx = r.str(kTextMax);
    for (float& c : l.car.color) c = r.f32();
    l.car.gloss = static_cast<int>(r.u8());
    l.car.decal = r.str(kTextMax);
    l.car.rims = r.str(kTextMax);
    l.car.mods = getMods(r);
    l.car.quarterTime = r.f32();
    l.car.nitroLevel = static_cast<int>(r.u16());
    l.betTier = static_cast<int>(r.u16());
    l.rep = static_cast<int>(r.u16());
    if (!r.done() || l.track > 5) return std::nullopt;
    return l;
}

std::vector<std::uint8_t> encode(const ChatLine& c) {
    Writer w;
    w.str(c.name, kNameMax);
    w.str(c.text, kChatMax);
    return std::move(w.b);
}

std::optional<ChatLine> decodeChat(std::span<const std::uint8_t> s) {
    Reader r{s};
    ChatLine c;
    c.name = r.str(kNameMax);
    c.text = r.str(kChatMax);
    if (!r.done()) return std::nullopt;
    return c;
}

std::vector<std::uint8_t> encode(const CarState& c) {
    Writer w;
    w.f64(c.clock);
    for (float v : {c.distance, c.lateral, c.heading, c.pitch, c.speed, c.rpm, c.tach, c.steer, c.frontSpin, c.rearSpin})
        w.f32(v);
    w.u8(static_cast<std::uint8_t>(c.gear));
    w.u8(c.flags);
    w.u32(c.events);
    return std::move(w.b);
}

std::optional<CarState> decodeCarState(std::span<const std::uint8_t> s) {
    Reader r{s};
    CarState c;
    c.clock = r.f64();
    for (float* v : {&c.distance, &c.lateral, &c.heading, &c.pitch, &c.speed, &c.rpm, &c.tach, &c.steer, &c.frontSpin,
                     &c.rearSpin})
        *v = r.f32();
    c.gear = static_cast<std::int8_t>(r.u8());
    c.flags = static_cast<std::uint8_t>(r.u8());
    c.events = r.u32();
    if (!r.done()) return std::nullopt;
    return c;
}

std::vector<std::uint8_t> encode(const Hello& h) {
    Writer w;
    w.u32(kHelloMagic);
    w.u32(h.version);
    w.str(h.name, kNameMax);
    return std::move(w.b);
}

std::optional<Hello> decodeHello(std::span<const std::uint8_t> s) {
    Reader r{s};
    if (r.u32() != kHelloMagic) return std::nullopt;
    Hello h;
    h.version = r.u32();
    h.name = r.str(kNameMax);
    if (!r.done()) return std::nullopt;
    return h;
}

std::vector<std::uint8_t> encode(const Welcome& m) {
    Writer w;
    w.str(m.hostName, kNameMax);
    w.str(m.sessionName, kTextMax);
    return std::move(w.b);
}

std::optional<Welcome> decodeWelcome(std::span<const std::uint8_t> s) {
    Reader r{s};
    Welcome m;
    m.hostName = r.str(kNameMax);
    m.sessionName = r.str(kTextMax);
    if (!r.done()) return std::nullopt;
    return m;
}

std::vector<std::uint8_t> encodeFinish(double et) {
    Writer w;
    w.f64(et);
    return std::move(w.b);
}

std::optional<double> decodeFinish(std::span<const std::uint8_t> s) {
    Reader r{s};
    const double et = r.f64();
    if (!r.done()) return std::nullopt;
    return et;
}

std::vector<std::uint8_t> encodeQuery() {
    Writer w;
    w.u32(kQueryMagic);
    w.u32(kProtocolVersion);
    return std::move(w.b);
}

bool isQuery(std::span<const std::uint8_t> s) {
    Reader r{s};
    return r.u32() == kQueryMagic && r.u32() == kProtocolVersion && r.done();
}

std::vector<std::uint8_t> encode(const SessionReply& m) {
    Writer w;
    w.u32(kReplyMagic);
    w.u32(m.version);
    w.u16(m.port);
    w.u8(static_cast<std::uint32_t>(m.players));
    w.u8(static_cast<std::uint32_t>(m.maxPlayers));
    w.u8(static_cast<std::uint32_t>(m.track));
    w.str(m.name, kTextMax);
    return std::move(w.b);
}

std::optional<SessionReply> decodeSessionReply(std::span<const std::uint8_t> s) {
    Reader r{s};
    if (r.u32() != kReplyMagic) return std::nullopt;
    SessionReply m;
    m.version = r.u32();
    m.port = static_cast<std::uint16_t>(r.u16());
    m.players = static_cast<int>(r.u8());
    m.maxPlayers = static_cast<int>(r.u8());
    m.track = static_cast<int>(r.u8());
    m.name = r.str(kTextMax);
    if (!r.done()) return std::nullopt;
    return m;
}

} // namespace hr::net
