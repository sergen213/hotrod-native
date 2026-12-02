// Save readers (src/save): PlayerProfile/ProfileMaster, HiScores.cfg, SETTINGS.CFG. First byte selects;
// accepted input must re-serialise without UB and parse again.
#include "game/data.h"
#include "save/hiscores.h"
#include "save/profile_io.h"
#include "save/settings_cfg.h"
#include "fuzz_common.h"

using namespace hr;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    static const bool quiet = (core::log::setLevel(core::log::Level::Off), true);
    (void)quiet;
    static const game::GameData empty;
    static const game::GameData real = [] {
        game::GameData d;
        std::string err;
        if (const auto* vfs = fuzz::gameVfs()) (void)d.load(*vfs, err);
        return d;
    }();
    if (size < 1) return 0;
    const std::vector<std::uint8_t> b(data + 1, data + size);
    std::string err;
    switch (data[0] % 3) {
    case 0:
        for (const auto* gd : {&empty, &real}) {
            game::Profile p;
            if (save::parseProfile(b, *gd, p, err)) {
                const auto out = save::serializeProfile(p);
                game::Profile q;
                if (!save::parseProfile(out, *gd, q, err)) __builtin_trap();
            }
        }
        break;
    case 1: {
        save::HiScores h;
        if (h.fromBytes(b)) {
            h.insert("FUZZ", 12.5);
            for (const auto& e : h.entries) (void)e.name();
            save::HiScores h2;
            if (!h2.fromBytes(h.bytes())) __builtin_trap();
        }
        break;
    }
    default: {
        auto o = save::GameOptions::defaults();
        o.fromBytes(b.data(), b.size());
        o.applyDetailPreset();
        for (int i = 0; i < 48; ++i) {
            o.cycle(i);
            o.cycle(i, true);
        }
        (void)o.bytes();
        break;
    }
    }
    return 0;
}
