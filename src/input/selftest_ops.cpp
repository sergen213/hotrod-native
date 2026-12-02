// Self-test ops of hr_input (InputSystem from Context::get<InputSystem>(), else one owned by the scenario):
//   {"op": "input_inject", "action": "Accelerate", "value": 1.0, "ticks": 60}
//   {"op": "input_tick", "n": 1}                  advance the scenario-owned system (the game loop ticks its own)
//   {"op": "input_expect", "action": "Accelerate", "value": 1.0, "tolerance": 0.001}  checks the last tick
#include "input/selftest_ops.h"

#include <cmath>
#include <format>

#include <nlohmann/json.hpp>

#include "devtools/selftest.h"
#include "input/input_system.h"

namespace hr::input {

namespace {

InputSystem& systemFor(devtools::Context& ctx)
{
    if (auto* s = ctx.get<InputSystem>()) return *s;
    auto& slot = ctx.scratch["input"];
    if (!slot) slot = std::make_shared<InputSystem>();
    return *static_cast<InputSystem*>(slot.get());
}

std::optional<Action> actionArg(const nlohmann::json& a)
{
    return actionFromName(a.value("action", std::string{}));
}

} // namespace

void registerSelfTestOps()
{
    devtools::registerOp("input_inject", [](devtools::Context& ctx, const nlohmann::json& a) {
        auto act = actionArg(a);
        if (!act) return devtools::StepResult::fail("unknown action");
        const float v = a.value("value", 1.0f);
        const int ticks = a.value("ticks", 1);
        if (ticks < 1) return devtools::StepResult::fail("ticks must be >= 1");
        systemFor(ctx).inject(*act, v, ticks);
        return devtools::StepResult::pass(std::format("{} = {} for {} ticks", actionName(*act), v, ticks));
    });
    devtools::registerOp("input_tick", [](devtools::Context& ctx, const nlohmann::json& a) {
        auto& s = systemFor(ctx);
        for (int i = a.value("n", 1); i > 0; --i) s.tick();
        return devtools::StepResult::pass(std::format("tick {}", s.state().tick()));
    });
    devtools::registerOp("input_expect", [](devtools::Context& ctx, const nlohmann::json& a) {
        auto act = actionArg(a);
        if (!act) return devtools::StepResult::fail("unknown action");
        const float want = a.value("value", 1.0f), got = systemFor(ctx).state().value(*act);
        if (std::abs(got - want) > a.value("tolerance", 0.001f))
            return devtools::StepResult::fail(std::format("{}: expected {}, got {}", actionName(*act), want, got));
        return devtools::StepResult::pass(std::format("{} = {}", actionName(*act), got));
    });
}

} // namespace hr::input
