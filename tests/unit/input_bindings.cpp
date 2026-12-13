#include <gtest/gtest.h>

#include "input/actions.h"
#include "input/classic.h"

using namespace hr::input;

namespace {

Binding parse(std::string_view s)
{
    auto b = parseBinding(s);
    EXPECT_TRUE(b) << s;
    return b.value_or(Binding{});
}

} // namespace

TEST(InputCalibration, SignedHalvesUseOwnTravel)
{
    const AxisCalibration c{-20000, 1000, 31000, false};
    EXPECT_FLOAT_EQ(c.signedValue(1000), 0.0f);
    EXPECT_FLOAT_EQ(c.signedValue(31000), 1.0f);
    EXPECT_FLOAT_EQ(c.signedValue(16000), 0.5f);
    EXPECT_FLOAT_EQ(c.signedValue(-9500), -0.5f);
    EXPECT_FLOAT_EQ(c.signedValue(-32768), -1.0f); // beyond calibrated travel clamps
    EXPECT_FLOAT_EQ(axisValue(c, -9500, AxisMode::Negative), 0.5f);
    EXPECT_FLOAT_EQ(axisValue(c, -9500, AxisMode::Positive), 0.0f);
    AxisCalibration inv = c;
    inv.invert = true;
    EXPECT_FLOAT_EQ(axisValue(inv, -9500, AxisMode::Positive), 0.5f);
}

TEST(InputCalibration, FullRangeAndInversion)
{
    AxisCalibration c{-20000, 30000, 30000, true}; // pedal rests at max, pressed toward min
    EXPECT_FLOAT_EQ(c.fullValue(30000), 0.0f);
    EXPECT_FLOAT_EQ(c.fullValue(-20000), 1.0f);
    EXPECT_FLOAT_EQ(c.fullValue(5000), 0.5f);
    c.observe(-25000);
    EXPECT_EQ(c.min, -25000);
    EXPECT_FLOAT_EQ(axisValue(AxisCalibration{0, 0, 0, false}, 0, AxisMode::Full), 0.0f); // degenerate, no NaN
}

TEST(InputCalibration, DeadzoneRescalesAndCurve)
{
    EXPECT_FLOAT_EQ(shape(0.05f, 0.1f), 0.0f);
    EXPECT_FLOAT_EQ(shape(0.1f, 0.1f), 0.0f);
    EXPECT_FLOAT_EQ(shape(0.55f, 0.1f), 0.5f);
    EXPECT_FLOAT_EQ(shape(1.0f, 0.1f), 1.0f);
    EXPECT_FLOAT_EQ(shape(0.5f, 0.0f, 2.0f), 0.25f);
}

TEST(InputBindings, FormatParseRoundTrip)
{
    for (std::string_view s : {"key:W", "key:Space", "key:Left Ctrl", "mouse:1", "pad:a", "pad:dpleft",
                               "padaxis:righttrigger+", "padaxis:leftx-", "joy:7", "joyaxis:1-", "joyaxis:2~",
                               "joyhat:0:left", "joyaxis:0+@03000000de280000ff11000001000000"})
        EXPECT_EQ(formatBinding(parse(s)), s);
    for (std::string_view s : {"", "key:", "key:NoSuchKey", "joy:-1", "joyaxis:1", "joyhat:0:sideways", "foo:1"})
        EXPECT_FALSE(parseBinding(s)) << s;
}

TEST(InputBindings, DefaultsAreOriginalAndConflictFree)
{
    const InputConfig c = InputConfig::defaults();
    EXPECT_EQ(formatBinding(c.bindings[idx(Action::Accelerate)][0]), "key:W");
    EXPECT_EQ(formatBinding(c.bindings[idx(Action::Brake)][0]), "key:Space");
    EXPECT_EQ(formatBinding(c.bindings[idx(Action::Skip)][0]), "key:F3");
    EXPECT_EQ(actionLabel(Action::SloMotion), "Slo-Motion");
    EXPECT_TRUE(findConflicts(c).empty());
}

TEST(InputBindings, ConflictsRespectContextsAndAxisHalves)
{
    InputConfig c;
    c.bindings[idx(Action::Boost)] = {parse("key:B")};
    c.bindings[idx(Action::MenuAccept)] = {parse("key:B")}; // other context: fine
    EXPECT_TRUE(findConflicts(c).empty());
    c.bindings[idx(Action::Escape)] = {parse("key:B")};      // global clashes with both
    EXPECT_EQ(findConflicts(c).size(), 2u);

    InputConfig d;
    d.bindings[idx(Action::Accelerate)] = {parse("joyaxis:1-")};
    d.bindings[idx(Action::Brake)] = {parse("joyaxis:1+")}; // combined pedals: no overlap
    EXPECT_TRUE(findConflicts(d).empty());
    d.bindings[idx(Action::Boost)] = {parse("joyaxis:1~@abc")}; // full axis overlaps both halves, "any" matches abc
    EXPECT_EQ(findConflicts(d).size(), 2u);
}

TEST(InputBindings, BindSwapReplaceAllow)
{
    InputConfig c = InputConfig::defaults();
    // Original keyboard capture: binding W to Brake gives Accelerate Brake's old key (Space).
    auto changed = bind(c, Action::Brake, 0, parse("key:W"), BindPolicy::Swap);
    ASSERT_EQ(changed, std::vector{Action::Accelerate});
    EXPECT_EQ(formatBinding(c.bindings[idx(Action::Accelerate)][0]), "key:Space");
    EXPECT_EQ(formatBinding(c.bindings[idx(Action::Brake)][0]), "key:W");
    EXPECT_TRUE(findConflicts(c).empty());

    changed = bind(c, Action::Boost, 99, parse("joy:1"), BindPolicy::Replace); // ShiftUp loses joy:1
    EXPECT_EQ(changed, std::vector{Action::ShiftUp});
    EXPECT_EQ(formatBinding(c.bindings[idx(Action::Boost)].back()), "joy:1");
    EXPECT_TRUE(findConflicts(c).empty());

    EXPECT_TRUE(bind(c, Action::Pause, 0, parse("key:Q"), BindPolicy::Allow).empty());
    EXPECT_FALSE(findConflicts(c).empty());
}

TEST(InputBindings, JsonRoundTripAndPartialFiles)
{
    InputConfig c = InputConfig::defaults();
    c.controller = ControllerType::Wheel;
    c.sensitivity = 7;
    setPedalLayout(c, PedalLayout::Separate, "dev1", 1, 2);
    c.calibration["dev1"][1] = {-20000, 30000, 30000, true, 0.08f};
    InputConfig back;
    std::string err;
    ASSERT_TRUE(fromJson(toJson(c), back, err)) << err;
    EXPECT_EQ(back.controller, ControllerType::Wheel);
    EXPECT_EQ(back.sensitivity, 7);
    EXPECT_EQ(back.bindings, c.bindings);
    EXPECT_EQ(back.calibration, c.calibration);

    ASSERT_TRUE(fromJson(R"({"bindings":{"Boost":["key:N"],"FutureAction":["key:Z"]}})", back, err)) << err;
    EXPECT_EQ(formatBinding(back.bindings[idx(Action::Boost)][0]), "key:N");
    EXPECT_EQ(back.bindings[idx(Action::Accelerate)], InputConfig::defaults().bindings[idx(Action::Accelerate)]);

    ASSERT_TRUE(fromJson(R"({"bindings":{"Brake":["joyaxis:1+@none","joy:3@wheel"]}})", back, err));
    EXPECT_EQ(back.bindings[idx(Action::Brake)][0], parse("joyaxis:1+"));
    EXPECT_EQ(back.bindings[idx(Action::Brake)][1], parse("joy:3@wheel"));

    ASSERT_TRUE(fromJson(R"({"calibration":{"dev":{"1":{"min":-10000,"max":20000,"invert":true}}}})", back, err));
    EXPECT_EQ(back.calibration["dev"][1], (AxisCalibration{-10000, 0, 20000, true}));
    EXPECT_FALSE(fromJson(R"({"calibration":{"dev":{"1":{"deadzone":1}}}})", back, err));
    EXPECT_FALSE(fromJson(R"({"calibration":{"dev":{"1":{"min":-40000}}}})", back, err));
    EXPECT_FALSE(fromJson(R"({"calibration":{"dev":{"-1":{}}}})", back, err));
    EXPECT_EQ(back.calibration["dev"][1], (AxisCalibration{-10000, 0, 20000, true}));

    EXPECT_FALSE(fromJson(R"({"bindings":{"Boost":["key:Nope"]}})", back, err));
    EXPECT_FALSE(fromJson(R"({"calibration":{"d":{"0":{"min":5,"center":0,"max":9}}}})", back, err));
}

TEST(InputBindings, GameOptionsControllerOverride)
{
    InputConfig c;
    c.controller = ControllerType::Gamepad;
    applyGameOptionsController(c, -1); // retail value keeps the saved type
    EXPECT_EQ(c.controller, ControllerType::Gamepad);
    applyGameOptionsController(c, 3);
    EXPECT_EQ(c.controller, ControllerType::Wheel);
    applyGameOptionsController(c, 4); // accepted by the exe but matches no device kind
    EXPECT_EQ(c.controller, ControllerType::None);
    applyGameOptionsController(c, 7);
    EXPECT_EQ(c.controller, ControllerType::None);
}

TEST(InputClassic, KeyboardRampAndStick)
{
    EXPECT_NEAR(classicDeadzone(5), 0.09, 1e-12);
    EXPECT_NEAR(classicGain(0), 1.4, 1e-12);

    InputState s;
    ClassicSteering st;
    ActionFrame f;
    f.value[idx(Action::SteerLeft)] = 1.0f;
    s.advance(f);
    EXPECT_DOUBLE_EQ(*st.update(s, 0.1), 0.2); // first frame: ramp reset to 0.1
    s.advance(f);
    EXPECT_NEAR(*st.update(s, 0.1), 2 * 0.5, 1e-12);
    for (int i = 0; i < 20; ++i) st.update(s, 0.1);
    EXPECT_DOUBLE_EQ(*st.update(s, 0.1), 5.0); // capped at 2.5 * 2

    ActionFrame stick;
    stick.value[idx(Action::SteerRight)] = 0.5f;
    stick.analog[idx(Action::SteerRight)] = true;
    s.advance(stick);
    EXPECT_DOUBLE_EQ(*st.update(s, 0.1), -1.375);
    s.advance(ActionFrame{});
    EXPECT_FALSE(st.update(s, 0.1));

    ActionFrame gas;
    gas.value[idx(Action::Accelerate)] = 0.8f;
    gas.analog[idx(Action::Accelerate)] = true;
    s.advance(gas);
    EXPECT_NEAR(classicThrottle(s, 5), 0.72, 1e-6);
    EXPECT_DOUBLE_EQ(classicThrottle(s, 0), 1.0);
}
