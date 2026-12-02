#include <algorithm>
#include <filesystem>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <unistd.h>

#include "input/input_system.h"

using namespace hr::input;

namespace {

SDL_Event keyEvent(SDL_Scancode sc, bool down)
{
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = sc;
    e.key.down = down;
    return e;
}

void pump(InputSystem& sys)
{
    SDL_UpdateJoysticks();
    SDL_Event e;
    while (SDL_PollEvent(&e)) sys.handleEvent(e);
}

} // namespace

TEST(InputSystem, KeyboardEdgesAndInjection)
{
    InputSystem sys;
    sys.handleEvent(keyEvent(SDL_SCANCODE_W, true));
    auto& s = sys.tick();
    EXPECT_TRUE(s.pressed(Action::Accelerate));
    EXPECT_FLOAT_EQ(s.throttle(), 1.0f);
    EXPECT_FALSE(s.analog(Action::Accelerate));
    sys.tick();
    EXPECT_TRUE(s.down(Action::Accelerate));
    EXPECT_FALSE(s.pressed(Action::Accelerate));
    sys.handleEvent(keyEvent(SDL_SCANCODE_W, false));
    sys.tick();
    EXPECT_TRUE(s.released(Action::Accelerate));

    sys.inject(Action::SteerRight, 0.25f, 2);
    sys.tick();
    EXPECT_FLOAT_EQ(s.steer(), 0.25f);
    EXPECT_TRUE(s.analog(Action::SteerRight));
    sys.tick();
    EXPECT_FLOAT_EQ(s.steer(), 0.25f);
    sys.tick();
    EXPECT_FLOAT_EQ(s.steer(), 0.0f);
}

TEST(InputSystem, RecordReplayIsDeterministic)
{
    InputSystem sys;
    sys.startRecording();
    std::vector<ActionFrame> live;
    for (int t = 0; t < 30; ++t) {
        if (t == 3) sys.handleEvent(keyEvent(SDL_SCANCODE_W, true));
        if (t == 10) sys.handleEvent(keyEvent(SDL_SCANCODE_E, true));
        if (t == 11) sys.handleEvent(keyEvent(SDL_SCANCODE_E, false));
        if (t == 15) sys.inject(Action::Brake, 0.6f, 5);
        live.push_back(sys.tick().frame());
    }
    InputRecording rec = sys.stopRecording();
    ASSERT_EQ(rec.frames, live);

    const auto path = std::filesystem::temp_directory_path() / ("hr_unit_input_" + std::to_string(::getpid()) + ".hrir");
    std::string err;
    ASSERT_TRUE(rec.save(path, err)) << err;
    auto loaded = InputRecording::load(path, err);
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded) << err;

    InputSystem replay; // no live input at all: playback alone reproduces every frame and edge
    replay.play(std::move(*loaded));
    int shifts = 0;
    for (const ActionFrame& f : live) {
        ASSERT_TRUE(replay.playing());
        EXPECT_EQ(replay.tick().frame(), f);
        shifts += replay.state().pressed(Action::ShiftUp);
    }
    EXPECT_EQ(shifts, 1);
    EXPECT_FALSE(replay.playing());
    EXPECT_FLOAT_EQ(replay.tick().throttle(), 0.0f); // back to (idle) live input
}

// Wheel + separate pedals through a real SDL virtual joystick: hotplug, interactive calibration, bindings.
TEST(InputSystem, VirtualWheelAndPedalsCalibration)
{
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD)) << SDL_GetError();
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_WHEEL;
    desc.naxes = 3;
    desc.nbuttons = 4;
    desc.nhats = 1;
    desc.name = "HR Virtual Wheel";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    ASSERT_NE(id, 0u) << SDL_GetError();
    SDL_Joystick* vj = SDL_OpenJoystick(id); // handle to drive the virtual axes
    ASSERT_TRUE(vj);
    const std::string guid = [&] {
        char b[33];
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), b, sizeof b);
        return std::string(b);
    }();

    InputConfig cfg; // only bindings of this device, so real attached controllers cannot interfere
    cfg.controller = ControllerType::Wheel;
    cfg.bindings[idx(Action::SteerLeft)] = {*parseBinding("joyaxis:0-@" + guid)};
    cfg.bindings[idx(Action::SteerRight)] = {*parseBinding("joyaxis:0+@" + guid)};
    cfg.bindings[idx(Action::ShiftUp)] = {*parseBinding("joy:1@" + guid)};
    cfg.bindings[idx(Action::MenuDown)] = {*parseBinding("joyhat:0:down@" + guid)};
    setPedalLayout(cfg, PedalLayout::Separate, guid, 1, 2);
    InputSystem sys(cfg, Tuning{0.0f, 0.0f, 1.0f});

    auto axis = [&](int a, Sint16 v) {
        SDL_SetJoystickVirtualAxis(vj, a, v);
        pump(sys);
    };
    pump(sys); // JOYSTICK_ADDED
    sys.openAttachedDevices(); // idempotent
    auto devs = sys.devices();
    auto it = std::ranges::find_if(devs, [&](auto& d) { return d.guid == guid; });
    ASSERT_NE(it, devs.end());
    EXPECT_FALSE(it->gamepad);
    EXPECT_EQ(it->axes, 3);

    // Wheel: rest slightly off-centre, lock-to-lock travel less than the int16 range.
    axis(0, 1000);
    sys.beginCalibration(guid, 0);
    for (Sint16 v : {-25000, 27000, 1000}) {
        axis(0, v);
        sys.tick();
    }
    auto wheel = sys.endCalibration();
    ASSERT_TRUE(wheel);
    EXPECT_EQ((AxisCalibration{-25000, 1000, 27000, false}), *wheel);

    // Throttle pedal: rests at +30000, fully pressed at -20000 (reversed, partial travel).
    axis(1, 30000);
    sys.beginCalibration(guid, 1);
    for (Sint16 v : {-20000, 30000}) {
        axis(1, v);
        sys.tick();
    }
    ASSERT_TRUE(sys.endCalibration());
    sys.config().calibration[guid][1].invert = true;
    // Brake pedal: rests at the minimum.
    axis(2, -32768);
    sys.beginCalibration(guid, 2);
    for (Sint16 v : {32767, -32768}) {
        axis(2, v);
        sys.tick();
    }
    ASSERT_TRUE(sys.endCalibration());
    EXPECT_FALSE(sys.endCalibration()); // nothing in progress

    axis(0, 1000);
    axis(1, 30000);
    axis(2, -32768);
    auto& s = sys.tick();
    EXPECT_FLOAT_EQ(s.steer(), 0.0f);
    EXPECT_FLOAT_EQ(s.throttle(), 0.0f);
    EXPECT_FLOAT_EQ(s.brake(), 0.0f);

    axis(0, -12000); // half left
    axis(1, 5000);   // half throttle
    axis(2, 0);      // half brake
    sys.tick();
    EXPECT_NEAR(s.steer(), -0.5f, 1e-4);
    EXPECT_TRUE(s.analog(Action::SteerLeft));
    EXPECT_NEAR(s.throttle(), 0.5f, 1e-4);
    EXPECT_NEAR(s.brake(), 0.5f, 1e-4);

    axis(0, 27000);
    axis(1, -20000);
    SDL_SetJoystickVirtualButton(vj, 1, true);
    SDL_SetJoystickVirtualHat(vj, 0, SDL_HAT_DOWN);
    pump(sys);
    sys.tick();
    EXPECT_FLOAT_EQ(s.steer(), 1.0f);
    EXPECT_FLOAT_EQ(s.throttle(), 1.0f);
    EXPECT_TRUE(s.pressed(Action::ShiftUp));
    EXPECT_TRUE(s.down(Action::MenuDown));

    // Rebinding capture sees this device's raw axis motion.
    SDL_Event ev{};
    ev.type = SDL_EVENT_JOYSTICK_AXIS_MOTION;
    ev.jaxis.which = id;
    ev.jaxis.axis = 0;
    ev.jaxis.value = -20000;
    auto cap = sys.capture(ev);
    ASSERT_TRUE(cap);
    EXPECT_EQ(formatBinding(*cap), "joyaxis:0-@" + guid);

    // Controller type None ignores the device; hot-unplug closes it.
    sys.config().controller = ControllerType::None;
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 0.0f);
    sys.config().controller = ControllerType::Wheel;

    SDL_CloseJoystick(vj);
    ASSERT_TRUE(SDL_DetachVirtualJoystick(id));
    pump(sys);
    EXPECT_TRUE(std::ranges::none_of(sys.devices(), [&](auto& d) { return d.guid == guid; }));
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 0.0f);
    SDL_QuitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD);
}

TEST(InputSystem, VirtualCombinedPedals)
{
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD)) << SDL_GetError();
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_WHEEL;
    desc.naxes = 2;
    desc.name = "HR Virtual Wheel 2";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    ASSERT_NE(id, 0u) << SDL_GetError();
    SDL_Joystick* vj = SDL_OpenJoystick(id);
    char g[33];
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), g, sizeof g);

    InputConfig cfg;
    cfg.controller = ControllerType::Wheel;
    setPedalLayout(cfg, PedalLayout::Combined, g, 1, 1); // original R.Pedal (up) = gas, L.Pedal (down) = brake
    InputSystem sys(cfg, Tuning{0.0f, 0.0f, 1.0f});
    pump(sys);
    SDL_SetJoystickVirtualAxis(vj, 1, -32768);
    pump(sys);
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 1.0f);
    EXPECT_FLOAT_EQ(sys.state().brake(), 0.0f);
    SDL_SetJoystickVirtualAxis(vj, 1, 16384);
    pump(sys);
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 0.0f);
    EXPECT_NEAR(sys.state().brake(), 0.5f, 1e-4);

    SDL_CloseJoystick(vj);
    SDL_DetachVirtualJoystick(id);
    pump(sys);
    SDL_QuitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD);
}
