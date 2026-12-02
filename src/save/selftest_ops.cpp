#include "save/selftest_ops.h"

#include <format>

#include <unistd.h>

#include "devtools/selftest.h"
#include "game/selftest_ops.h"
#include "save/profile_io.h"

namespace hr::save {

using devtools::StepResult;
using nlohmann::json;

namespace {

// Profiles written by self-tests go to a private per-run temp dir (removed with the context), never to the cwd or
// the player's save dir. An absolute "file" is used as is.
std::filesystem::path saveDirFor(devtools::Context& ctx)
{
    auto& slot = ctx.scratch["save_dir"];
    if (!slot) {
        auto dir = std::filesystem::temp_directory_path() / std::format("hotrod-selftest-{}-{}", ::getpid(), static_cast<const void*>(&ctx));
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        slot = std::shared_ptr<void>(new std::filesystem::path(dir), [](void* p) {
            auto* path = static_cast<std::filesystem::path*>(p);
            std::error_code ec2;
            std::filesystem::remove_all(*path, ec2);
            delete path;
        });
    }
    return *static_cast<std::filesystem::path*>(slot.get());
}

std::filesystem::path profilePathFor(devtools::Context& ctx, const json& a)
{
    const std::filesystem::path f = a.value("file", profileFileName(0));
    return f.is_absolute() ? f : saveDirFor(ctx) / f;
}

} // namespace

void registerSelfTestOps()
{
    game::registerSelfTestOps();

    // {"file": "PlayerProfile00.cfg"} (relative to the self-test's private save dir)
    devtools::registerOp("save_profile", [](devtools::Context& ctx, const json& a) {
        auto* s = game::careerSession(ctx);
        if (!s || !s->career) return StepResult::fail("no career");
        const auto path = profilePathFor(ctx, a);
        const auto bytes = serializeProfile(s->career->profile());
        if (!writeFile(path, bytes)) return StepResult::fail("cannot write " + path.string());
        return StepResult::pass(std::format("{} bytes -> {}", bytes.size(), path.string()));
    });

    // {"file": ...}: loads into a fresh career (same game data and RNG state).
    devtools::registerOp("load_profile", [](devtools::Context& ctx, const json& a) {
        std::string err;
        auto* s = game::ensureCareerSession(ctx, err);
        if (!s) return StepResult::fail(err);
        // A profile saved earlier in this run, else an input file (e.g. an original save next to the scenario).
        auto path = profilePathFor(ctx, a);
        if (!std::filesystem::exists(path)) path = ctx.resolveInput(a.value("file", profileFileName(0)));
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
