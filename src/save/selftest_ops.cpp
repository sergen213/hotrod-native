#include "save/selftest_ops.h"

#include <format>

#include "devtools/selftest.h"
#include "game/selftest_ops.h"
#include "save/profile_io.h"

namespace hr::save {

using devtools::StepResult;
using nlohmann::json;

void registerSelfTestOps()
{
    game::registerSelfTestOps();

    // {"file": "out/PlayerProfile00.cfg"} (relative to the output dir)
    devtools::registerOp("save_profile", [](devtools::Context& ctx, const json& a) {
        auto* s = game::careerSession(ctx);
        if (!s || !s->career) return StepResult::fail("no career");
        const auto path = ctx.resolveOutput(a.value("file", profileFileName(0)));
        const auto bytes = serializeProfile(s->career->profile());
        if (!writeFile(path, bytes)) return StepResult::fail("cannot write " + path.string());
        return StepResult::pass(std::format("{} bytes -> {}", bytes.size(), path.string()));
    });

    // {"file": ...}: loads into a fresh career (same game data and RNG state).
    devtools::registerOp("load_profile", [](devtools::Context& ctx, const json& a) {
        std::string err;
        auto* s = game::ensureCareerSession(ctx, err);
        if (!s) return StepResult::fail(err);
        const std::string f = a.value("file", profileFileName(0));
        auto path = ctx.resolveOutput(f);
        if (!std::filesystem::exists(path)) path = ctx.resolveInput(f);
        auto bytes = readFile(path);
        if (!bytes) return StepResult::fail("cannot read " + path.string());
        auto career = std::make_unique<game::Career>(s->data, s->rng);
        if (!parseProfile(*bytes, s->data, career->profile(), err)) return StepResult::fail(err);
        career->afterLoad();
        s->career = std::move(career);
        if (a.value("roundtrip", false) && serializeProfile(s->career->profile()) != *bytes)
            return StepResult::fail("re-serialised bytes differ");
        return StepResult::pass(std::format("loaded {}", path.string()));
    });
}

} // namespace hr::save
