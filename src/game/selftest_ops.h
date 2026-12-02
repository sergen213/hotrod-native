// hr_game self-test ops (career_*, expect, career_snapshot) and the shared session state hr_save's ops reuse.
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "game/career.h"

namespace hr::devtools {
class Context;
}

namespace hr::game {

struct CareerSession {
    GameData data;
    Rng rng;
    std::unique_ptr<Career> career;
    std::optional<RacersScreen> racers;
    std::map<std::string, nlohmann::json> snapshots;
};

// The session stored in ctx.scratch["career"]; null when career_new has not run.
CareerSession* careerSession(devtools::Context& ctx);
// Loads GameData from ctx.vfs on first use (career_new / load_profile).
CareerSession* ensureCareerSession(devtools::Context& ctx, std::string& error);

nlohmann::json toJson(const Career& c); // observable state for expect/snapshots
void registerSelfTestOps();

} // namespace hr::game
