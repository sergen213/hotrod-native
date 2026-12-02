// Native LAN protocol of the port. Semantically the original HotRod.exe DirectPlay 4 game messages
// (cpDPMessages.cpp, docs/re/multiplayer.md §3): same message set, same meaning, same 2-player limit, but a
// little-endian, pointer-free encoding over TCP (reliable + ordered, like the original DPSEND_GUARANTEED sends)
// plus a UDP query/reply for the "Get sessions" list. Not wire-compatible with the original (multiplayer.md §6).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "physics/stats.h"

namespace hr::net {

inline constexpr std::uint16_t kDefaultPort = 47630;   // TCP game port and UDP discovery port
inline constexpr std::uint32_t kProtocolVersion = 1;   // Hello / discovery version check
inline constexpr int kMaxPlayers = 2;                  // DPSESSIONDESC2.dwMaxPlayers = 2, GameSpy \maxplayers\2
inline constexpr std::size_t kNameMax = 31;            // original char[32] (strncpy 0x20)
inline constexpr std::size_t kChatMax = 63;            // original char[64] (strncpy 0x40)
inline constexpr std::size_t kTextMax = 63;            // cmx / decal / rims names
inline constexpr std::size_t kMaxFrame = 1024;         // largest accepted frame body

// Game message ids 0..6 are the original's (dispatch Net_DispatchGameMessage (0x410f30)); 0x80+ are transport messages of this port
// that replace DirectPlay's own session/player handling.
enum class MsgType : std::uint8_t {
    LobbyState = 0, // Mp_SendLobbyState (0x411540) -> Mp_OnLobbyStateMsg (0x411110): player + car + lobby settings (0x128 bytes originally)
    Chat = 1,       // Mp_SendChat (0x410a70) / Mp_SendChatAsSpeaker (0x410ae0) -> Mp_OnChatMsg (0x410b50): {name[32], text[64]}
    CarState = 2,   // Mp_SendCarState (0x423a10) -> Mp_OnCarState (0x423e40): remote car pose, every race frame
    StartRace = 3,  // Mp_SendStartRace (0x4103f0) -> Mp_OnStartRace (0x4106d0): host pressed RACE!!
    Loaded = 4,     // Mp_SendLoaded (0x410210) -> Mp_OnLoaded (0x410250): race level loaded (countdown gate)
    FinishTime = 5, // Mp_SendFinishTime (0x424760) -> Mp_OnFinishTime (0x424900): ET (100.0 = disqualified)
    Kick = 6,       // Mp_SendKick (0x410390) -> Mp_ShutdownAndReturnToMenu (0x4103d0): third player is sent back to the main menu
    Hello = 0x80,   // client -> host: magic, version, player name
    Welcome = 0x81, // host -> client: host name, session name
    Reject = 0x82,  // host -> client: reason, then close
    Bye = 0x84,     // orderly leave
};

enum class RejectReason : std::uint8_t { Full = 1, Version = 2, BadHello = 3 };

// Car record as the lobby message carries it (original: message +0x34, the 0xF0-byte car record of
// Car_BuildRaceCarRecord (0x408b20) — quarter time, CMX string, paint, decal, nitro level, seven mods).
struct CarInfo {
    std::string cmx = "CARA_01";
    std::array<float, 3> color{0.75f, 0.1f, 0.1f};
    int gloss = 1;
    std::string decal;
    std::string rims = "Stock_B";
    physics::Mods mods;
    float quarterTime = 17.0f;
    int nitroLevel = 0;
    bool operator==(const CarInfo&) const;
};

// Type 0 (0x128 bytes in the original; offsets are the original message offsets).
struct LobbyState {
    std::string name;            // +0x00 char[32] player name (g_ProfileName (0x4a0c38))
    bool ready = false;          // +0x20 racer-1 ready flag of the sender
    int track = 0;               // +0x24 u16 location 0..5 (host's value is authoritative)
    bool isHost = false;         // +0x28
    bool notifyGameSpy = false;  // +0x2c
    bool racing = false;         // +0x30 u16 "peers are racing" (lobby system chat lines)
    CarInfo car;                 // +0x34 car record
    int betTier = 0;             // +0x124 u16 Profile_UpdateRespectLevel (0x4605c0)(rep)
    int rep = 0;                 // +0x126 u16 profile rep + car rep (Profile_GetTotalRespect (0x463b60))
    bool operator==(const LobbyState&) const;
};

struct ChatLine {
    std::string name; // "Judge" for prize lines (Mp_SendChatAsSpeaker (0x410ae0))
    std::string text;
};

// Type 2. The original sends world matrices of the body and four wheels plus |speed|, a nitro-fired one-shot and
// the sender's game clock (0x108 bytes). The port's drag physics is one-dimensional, so the semantic state is sent.
struct CarState {
    enum Flag : std::uint8_t {
        Nitro = 1, Peel = 2, Throttle = 4, Handbrake = 8, Finished = 16, Launched = 32, Broken = 64,
    };
    double clock = 0;     // sender race clock (race+0x250), drives interpolation
    float distance = 0, lateral = 0, heading = 0, pitch = 0;
    float speed = 0;      // units/s
    float rpm = 0;        // free-rev gauge 0..100
    float tach = -1;      // smoothed in-race tach fraction (engine sound)
    float steer = 0;
    float frontSpin = 0, rearSpin = 0; // rad/s
    std::int8_t gear = -1;
    std::uint8_t flags = 0;
    std::uint32_t events = 0; // physics::Event bits since the previous send (nitro fired, shifts, launch)
    bool operator==(const CarState&) const = default;
};

struct Hello {
    std::uint32_t version = kProtocolVersion;
    std::string name;
};
struct Welcome {
    std::string hostName;
    std::string sessionName; // "%s's Game" (s_SessionNameFmt @0x48873c)
};

// UDP discovery (DirectPlay EnumSessions with DPENUMSESSIONS_AVAILABLE: only joinable sessions answer).
struct SessionReply {
    std::uint32_t version = kProtocolVersion;
    std::uint16_t port = kDefaultPort;
    int players = 1;
    int maxPlayers = kMaxPlayers;
    int track = 0;
    std::string name;
};

// --- encoding ---------------------------------------------------------------------------------------------
std::vector<std::uint8_t> encode(const LobbyState&);
std::vector<std::uint8_t> encode(const ChatLine&);
std::vector<std::uint8_t> encode(const CarState&);
std::vector<std::uint8_t> encode(const Hello&);
std::vector<std::uint8_t> encode(const Welcome&);
std::vector<std::uint8_t> encodeFinish(double et);
std::vector<std::uint8_t> encodeQuery();                 // UDP request
std::vector<std::uint8_t> encode(const SessionReply&);  // UDP reply

// Decoders return nullopt on truncated / malformed input (untrusted network data).
std::optional<LobbyState> decodeLobby(std::span<const std::uint8_t>);
std::optional<ChatLine> decodeChat(std::span<const std::uint8_t>);
std::optional<CarState> decodeCarState(std::span<const std::uint8_t>);
std::optional<Hello> decodeHello(std::span<const std::uint8_t>);
std::optional<Welcome> decodeWelcome(std::span<const std::uint8_t>);
std::optional<double> decodeFinish(std::span<const std::uint8_t>);
bool isQuery(std::span<const std::uint8_t>);
std::optional<SessionReply> decodeSessionReply(std::span<const std::uint8_t>);

} // namespace hr::net
