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
    EXPECT_TRUE(sys.keyDown(SDL_SCANCODE_W));
    auto& s = sys.tick();
    EXPECT_TRUE(s.pressed(Action::Accelerate));
    EXPECT_FLOAT_EQ(s.throttle(), 1.0f);
    EXPECT_FALSE(s.analog(Action::Accelerate));
    sys.tick();
    EXPECT_TRUE(s.down(Action::Accelerate));
    EXPECT_FALSE(s.pressed(Action::Accelerate));
    sys.handleEvent(keyEvent(SDL_SCANCODE_W, false));
    EXPECT_FALSE(sys.keyDown(SDL_SCANCODE_W));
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
    EXPECT_FALSE(sys.beginCalibration(guid, -1));
    EXPECT_FALSE(sys.beginCalibration(guid, 3));
    ASSERT_TRUE(sys.beginCalibration(guid, 0));
    for (Sint16 v : {-25000, 27000, 1000}) {
        axis(0, v);
        sys.tick();
    }
    auto wheel = sys.endCalibration();
    ASSERT_TRUE(wheel);
    EXPECT_EQ((AxisCalibration{-25000, 1000, 27000, false}), *wheel);

    // A one-sided steering sweep, jitter, or cancellation must leave the saved range intact.
    ASSERT_TRUE(sys.beginCalibration(guid, 0));
    axis(0, -27000);
    sys.tick();
    axis(0, 1000);
    EXPECT_FALSE(sys.endCalibration());
    ASSERT_TRUE(sys.beginCalibration(guid, 0, AxisMode::Full));
    axis(0, 1100);
    sys.tick();
    EXPECT_FALSE(sys.endCalibration());
    ASSERT_TRUE(sys.beginCalibration(guid, 0));
    sys.cancelCalibration();
    EXPECT_FALSE(sys.calibrationProgress());
    EXPECT_FALSE(sys.endCalibration());
    EXPECT_EQ(sys.config().calibration[guid][0], *wheel);

    // Throttle pedal: rests at +30000, fully pressed at -20000 (reversed, partial travel).
    axis(1, 30000);
    ASSERT_TRUE(sys.beginCalibration(guid, 1, AxisMode::Full));
    axis(1, -20000);
    sys.tick();
    ASSERT_TRUE(sys.calibrationProgress());
    EXPECT_EQ(sys.calibrationProgress()->min, -20000);
    EXPECT_FALSE(sys.endCalibration()); // hasn't returned to rest
    EXPECT_FALSE(sys.config().findCalibration(guid, 1));
    axis(1, 30000);
    ASSERT_TRUE(sys.beginCalibration(guid, 1, AxisMode::Full));
    for (Sint16 v : {-20000, 30000}) {
        axis(1, v);
        sys.tick();
    }
    auto throttle = sys.endCalibration(false);
    ASSERT_TRUE(throttle);
    EXPECT_FALSE(sys.config().findCalibration(guid, 1)); // stage before committing both axes
    EXPECT_TRUE(throttle->invert);
    sys.config().calibration[guid][1] = *throttle;
    // Brake pedal: rests at the minimum.
    axis(2, -32768);
    ASSERT_TRUE(sys.beginCalibration(guid, 2, AxisMode::Full));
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
    axis(0, 1000);
    sys.beginCapture();
    SDL_Event ev{};
    ev.type = SDL_EVENT_JOYSTICK_AXIS_MOTION;
    ev.jaxis.which = id;
    ev.jaxis.axis = 0;
    ev.jaxis.value = -20000;
    auto cap = sys.capture(ev, Action::SteerLeft);
    ASSERT_TRUE(cap);
    EXPECT_EQ(formatBinding(*cap), "joyaxis:0-@" + guid);

    // Rebinding with a little rest jitter must not overwrite the measured full-press endpoint or deadzone.
    axis(1, 29950);
    sys.config().calibration[guid][1].deadzone = 0.1f;
    const auto saved = sys.config().calibration[guid][1];
    sys.beginCapture();
    ev.jaxis.axis = 1;
    ev.jaxis.value = 15000;
    cap = sys.capture(ev, Action::Accelerate);
    ASSERT_TRUE(cap);
    EXPECT_EQ(cap->mode, AxisMode::Full);
    EXPECT_EQ(sys.config().calibration[guid][1], saved);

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
    SDL_SetJoystickVirtualAxis(vj, 1, 1200);
    pump(sys);
    SDL_Event e{};
    e.type = SDL_EVENT_JOYSTICK_AXIS_MOTION;
    e.jaxis.which = id;
    e.jaxis.axis = 1;
    sys.beginCapture();
    e.jaxis.value = -24000;
    auto gas = sys.capture(e, Action::Accelerate);
    ASSERT_TRUE(gas);
    EXPECT_EQ(gas->mode, AxisMode::Negative);
    sys.beginCapture();
    e.jaxis.value = 24000;
    auto brake = sys.capture(e, Action::Brake);
    ASSERT_TRUE(brake);
    EXPECT_EQ(brake->mode, AxisMode::Positive);
    ASSERT_TRUE(sys.beginCalibration(g, 1));
    for (Sint16 value : {-32768, 31568, 1200}) {
        SDL_SetJoystickVirtualAxis(vj, 1, value);
        pump(sys);
        sys.tick();
    }
    ASSERT_TRUE(sys.endCalibration());
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 0.0f);
    EXPECT_FLOAT_EQ(sys.state().brake(), 0.0f);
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

TEST(InputSystem, SeparateUsbPedalsCaptureAndReconnect)
{
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD)) << SDL_GetError();
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_WHEEL;
    desc.naxes = 1;
    desc.vendor_id = 0x1234;
    desc.product_id = 1;
    desc.name = "HR Virtual Brake";
    const auto brakeId = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick* brake = SDL_OpenJoystick(brakeId);
    ASSERT_TRUE(brake);
    desc.product_id = 2;
    desc.name = "HR Virtual Throttle";
    const auto gasId = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick* gas = SDL_OpenJoystick(gasId);
    ASSERT_TRUE(gas);

    InputConfig config;
    config.controller = ControllerType::Wheel;
    InputSystem sys(config, Tuning{0.0f, 0.0f, 1.0f});
    SDL_SetJoystickVirtualAxis(gas, 0, 32767);
    SDL_SetJoystickVirtualAxis(brake, 0, -32768);
    pump(sys);
    SDL_Event e{};
    e.type = SDL_EVENT_JOYSTICK_AXIS_MOTION;
    e.jaxis.which = gasId;
    sys.beginCapture();
    e.jaxis.value = 32600;
    EXPECT_FALSE(sys.capture(e, Action::Accelerate)); // near rest, not 99% pressed
    e.jaxis.value = 16000;
    auto throttle = sys.capture(e, Action::Accelerate);
    ASSERT_TRUE(throttle);
    EXPECT_EQ(throttle->mode, AxisMode::Full);
    bind(sys.config(), Action::Accelerate, 0, *throttle, BindPolicy::Replace);
    e.jaxis.which = brakeId;
    e.jaxis.value = -15000;
    sys.beginCapture();
    sys.cancelCapture();
    EXPECT_FALSE(sys.capture(e, Action::Brake));
    sys.beginCapture();
    auto stop = sys.capture(e, Action::Brake);
    ASSERT_TRUE(stop);
    EXPECT_EQ(stop->mode, AxisMode::Full);
    EXPECT_NE(throttle->device, stop->device);
    bind(sys.config(), Action::Brake, 0, *stop, BindPolicy::Replace);
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 0.0f);
    EXPECT_FLOAT_EQ(sys.state().brake(), 0.0f);
    auto& cal = sys.config().calibration[throttle->device][0];
    cal.deadzone = 0.2f;
    SDL_SetJoystickVirtualAxis(gas, 0, 25000);
    SDL_SetJoystickVirtualAxis(brake, 0, 0);
    pump(sys);
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 0.0f);
    EXPECT_NEAR(sys.state().brake(), 0.5f, 0.001f);
    SDL_SetJoystickVirtualAxis(gas, 0, 0);
    pump(sys);
    EXPECT_NEAR(sys.tick().throttle(), 0.375f, 0.001f);
    EXPECT_FLOAT_EQ(sys.state().throttle(), sys.previewAxis(cal, 0, AxisMode::Full, Action::Accelerate));

    std::string error;
    ASSERT_TRUE(fromJson(toJson(sys.config()), config, error)) << error;
    ASSERT_TRUE(sys.beginCalibration(throttle->device, 0, AxisMode::Full));
    SDL_SetJoystickVirtualAxis(gas, 0, -32768);
    pump(sys);
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 1.0f);
    SDL_CloseJoystick(gas);
    ASSERT_TRUE(SDL_DetachVirtualJoystick(gasId));
    pump(sys);
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 0.0f);
    EXPECT_NEAR(sys.state().brake(), 0.5f, 0.001f);
    const auto newId = SDL_AttachVirtualJoystick(&desc);
    ASSERT_NE(gasId, newId);
    gas = SDL_OpenJoystick(newId);
    ASSERT_TRUE(gas);
    pump(sys);
    EXPECT_FALSE(sys.endCalibration());
    EXPECT_EQ(sys.config().calibration, config.calibration);
    sys.config() = config;
    EXPECT_NEAR(sys.tick().throttle(), 0.375f, 0.001f);
    SDL_SetJoystickVirtualAxis(gas, 0, 32767);
    SDL_SetJoystickVirtualAxis(brake, 0, 32767);
    pump(sys);
    EXPECT_FLOAT_EQ(sys.tick().throttle(), 0.0f);
    EXPECT_FLOAT_EQ(sys.state().brake(), 1.0f);

    SDL_CloseJoystick(gas);
    SDL_CloseJoystick(brake);
    SDL_DetachVirtualJoystick(newId);
    SDL_DetachVirtualJoystick(brakeId);
    pump(sys);
    SDL_QuitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD);
}
