# Input (DirectInput) — HotRod.exe

Sources: Ghidra dump `analysis/decomp/HotRod/decomp.c`; addresses are HotRod.exe VAs. Controls *screen* layout,
capture and the keyboard object are in [screens/controls.md](screens/controls.md) (UiRE); this file covers the
device layer and how the race consumes input. Port: `src/input` (hr_input).

## 1. Device layer (`cpDIDevice`-like class, ctor 00428270, dtor 00428320)

`DirectInputCreateA(hInst, 0x700, ...)` (DirectInput 7) in Input_CreateDirectInput (0x4283b0); device kind at `+0xc` selects:

| kind | init | device | data format | coop level |
|---|---|---|---|---|
| 1 | 00428440 | `GUID_SysMouse` (k_GUID_SysMouse 0x47a168) | `c_dfDIMouse` (k_c_dfDIMouse 0x47a218) | 5 = EXCLUSIVE\|FOREGROUND |
| 2 | 004284e0 | `GUID_SysKeyboard` (k_GUID_SysKeyboard 0x47a158) | `c_dfDIKeyboard` (k_c_dfDIKeyboard 0x47a230) | 6 = NONEXCLUSIVE\|FOREGROUND, immediate |
| 3 | 004284e0 | keyboard, buffered: `DIPROP_BUFFERSIZE` = 16 | | |
| 4 | 004285d0 | first attached `DI8DEVCLASS_GAMECTRL` (EnumDevices class 4, flag ATTACHEDONLY, cb Input_EnumGameCtrlCallback (0x429050)) | `c_dfDIJoystick` (k_c_dfDIJoystick 0x47a248, `DIJOYSTATE` 0x50 bytes) | 5 |

Joystick setup Input_SetupJoystick (0x428730): `DIPROP_RANGE` −1000..1000 on all axes, `DIPROP_DEADZONE` 0 (no driver dead
zone; the game applies its own, §3), Acquire. **Only the first enumerated game controller is used.**

Per-kind callbacks (registered in Input_RegisterCallbacks (0x40b6d0) for the global input object `g_InputSystem` (0x4906a0)):

- mouse (+0x04): motion cb Input_OnMouseMotion (0x40b860), buttons 0..1 → Input_OnButton (0x40c430);
- keyboard (+0x1050, kind 2) and buffered keyboard (+0x209c, kind 3): per-DIK press/release cbs;
- joystick (+0x30e8, kind 4): axes cb Input_OnJoystickAxes (0x40bad0) (gets lX,lY,lZ...), buttons **0..7** → Input_OnButton (0x40c430),
  POV cb Input_OnJoystickPov (0x40bd40). Poll InputDevice_PollJoystick (0x428b00) (GetDeviceState 0x50, Poll, re-Acquire on DIERR_INPUTLOST
  0x8007001e); 32 buttons, 2 sliders (cb +0x38/+0x3c), POV0 (cb +0x34).

Polling: mouse Input_PollMouse (0x40b670) → InputDevice_PollMouse (0x428850); joystick Input_PollJoystick (0x40b690) → InputDevice_PollJoystick (0x428b00); keyboard immediate
InputDevice_PollKeyboard (0x4289a0) (GetDeviceState 256; left/right Shift 0x2a/0x36 ignored), buffered Input_PollKeyboardBuffered (0x428a50) (GetDeviceData 16).
The joystick state lands in `g_JoystickState` (0x4947e0) (`[1]`=lX, `[2]`=lY; non-zero `g_JoystickAxesPresent` (0x494800) = axes present) and the
pressed button index in `*g_JoystickPressedButton (0x4948d0)` (one button at a time; `g_JoystickButtonEventPresent` (0x4948f0) = button event present).

### Force feedback

Input_CreateForceEffect1 (0x428d20) / 00428e50 / 00428f50 create three effects (EnumEffects + CreateEffect, `DIEFFECT` size 0x38,
`DIEFF_OBJECTOFFSETS` + cartesian/polar): a periodic one (magnitude 10000, period 100000 µs) into `+0x1c`, a
constant force (10000) into `+0x20` and a short polar constant force (duration 250000 µs) into `+0x18`.
They are only created after a re-acquire when `+0x10 != 0`, but `+0x10` is set to 0 by Input_CreateJoystickDevice (0x4285d0) and nothing
else sets it, and no `IDirectInputEffect::Start` call exists. **Force feedback is dead code in the retail game.**
The port exposes `InputSystem::rumble()` but the game must not use it by default (faithfulness).

## 2. Bindings live in game options (`cpGameOptions` `g_GameOptions` (0x4a01d0), value of option *i* at g_GameOptions_Values `0x4a01d8 + 8i`)

| option | meaning | default (cpGameOptions::resetKeyBindings (0x4163b0)) |
|---|---|---|
| 2 | controller type 0 none, 1 joystick, 2 gamepad, 3 wheel (`g_OptControllerType` (0x4a01e8)) | — |
| 3 | sensitivity 0..9 | 5 |
| 0x12–0x23 | keyboard DIK per action (table below) | |
| 0x24–0x2b | joystick buttons 1..8 → bound action option index | 0x12,0x1b,0x1f,0x16,0,0,0,0 |
| 0x2c | stick up / wheel **R.Pedal** (lY < 0) → action option | 0x12 Accelerate |
| 0x2d | stick down / wheel **L.Pedal** (lY > 0) → action option | 0x16 Brake |

`cfg/gameoptions.ini` line 6 `CONTROLLER`: if `0 <= v < 5` it overrides option 2 at startup (main Game_Main (0x46de10),
`g_OptControllerType (0x4a01e8) = intTokenVal(6,1)`); the retail value `-1` keeps the saved option. 4 is accepted but
matches no case (behaves as none).

Actions (labels table k_ControlActionLabels 0x48a664, option table k_ControlActionOptionIdx 0x48a634, use site in race Race_UpdatePlayerInput (0x4214f0) / Race_HandleMiscKeys (0x420dc0)):

| action | option | default DIK | race semantics (keyboard object vfunc) |
|---|---|---|---|
| Accelerate | 0x12 | W | held (+0x04) |
| Steer Left | 0x13 | A | held |
| Steer Right | 0x14 | D | held |
| Brake | 0x16 | Space | held |
| Boost (nitrous) | 0x1f | B | edge (+0x0c) |
| Escape | 0x21 | Esc | edge: pause menu toggle |
| Shift Up | 0x1b | E | held check then consume = edge |
| Shift Down | 0x1c | Q | edge |
| ScreenShot | 0x22 | F12 | edge |
| Switch Cam | 0x1a | F1 | edge, camera = (cam+1) % 5 |
| Slo-Motion | 0x19 | M | edge, replay only (`g_ReplayPlayback (0x4a04ec) != 0`) |
| Skip Key | 0x23 | F3 | held (skips intro fly-by / race end) |
| (hidden) Pause | 0x18 | P | edge, toggles pause (not on the controls screen) |
| (hidden) — | 0x1e | G | edge, calls an empty function cpAiVehicle::engineSoundNop (0x402270) |
| (hidden) unused | 0x15 S, 0x17 F2, 0x1d C, 0x20 Tab | | no reader found |

Joystick buttons do not drive actions directly: Input_InjectJoystickButtonKeys (0x420f50) injects the *keyboard key* of the bound action
(keyboard vfunc +0x08), only on the first frame for the edge actions 0x19–0x1c, 0x1e, 0x1f, 0x21–0x23
(per-button "held last frame" array at race `+0x360`). The port maps controller sources straight to actions,
which is equivalent.

## 3. Analog math (race, every frame)

`s` = option 3 (0..9), `k = (1 − 0.1·(s+1)) + 0.5` ∈ [0.5, 1.4] (Input_ReadAnalogSteering (0x420fe0) Input_ReadAnalogSteering @0x420fe0; constants 0x477db0 1.0,
0x477dc8 0.1, 0x477df8 0.5).

**Throttle** (race `+0x220`, default 1.0 = keyboard full throttle): when lY < 0 and option 0x2c is set, the bound
key is injected, and if it is Accelerate: `throttle = k · (−lY) · 0.001`; lY > 0 with 0x2d bound to Accelerate:
`k · lY · 0.001`. Clamped to [0, 1]. Only Accelerate is analog; Brake via pedal is digital.

**Steering (stick)**: `maxX` (race `+0x350`, starts at 0) auto-ranges to the largest |lX| seen (a frame that raises
it is ignored). Dead zone `dz = k · maxX · 0.1`; if `|lX| <= dz` no steering command is issued (keyboard steering
still applies); else `x = (lX ∓ dz) / (maxX − dz)` and the command is `x · −2.75` (k_SteerCommandScale 0x479770), left positive,
passed to cpVehiclePhysics::steer (0x468d60) (car steer).

**Steering (keyboard)** (Race_UpdatePlayerInput (0x4214f0)): ramps `L` (g_SteerKeyRampLeft 0x4896e0) and `R` (g_SteerKeyRampRight 0x4896e8) start at ±0.1; while the key was held
the previous frame `L += dt · 4.0` (k_SteerRampRate 0x4796e0) capped 2.5, `R −= dt·4` capped −2.5; released → reset to ±0.1. Held
key issues steer command `2·L` (left) / `2·R` (right). So keys reach 5.0 after 0.6 s while a full stick gives 2.75.
(g_DeadSteerRampLeft 0x4896f0/g_DeadSteerRampRight 0x4896f8 ±0.1..0.35 ramps exist but their flags are cleared every frame: dead.)

**Replay** (`g_ReplayPlayback (0x4a04ec) != 0`, Race_PlaybackReplayInput (0x4212f0)): the race records input events into `race+0x148`
(Replay_RecordInputBit (0x467250) event ids 0 accel, 1 brake, 2 left, 3 right, 4 shift up, 5 shift down, 6 G, 8 boost, 9 launch)
and plays them back from there; the stick replay uses fixed dz `0.1·maxX` and the response curve
|x| < 0.3 → ×0.25, < 0.6 → ×0.5, < 0.85 → ×0.75, then ×2.75.

## 4. Menus

Menus are mouse driven (cpMenu, ui.md). With option 2 == 2 (gamepad) the joystick axes move the menu cursor
(cpMenuSystem::updateInput (0x456720): cursor += 2·lX, 2·lY); otherwise the mouse does. Esc = back on every screen.

## 5. Port mapping (src/input)

- Actions = the table above (+ hidden Pause) plus menu navigation (up/down/left/right/accept/back) for gamepads.
- `config.controller` mirrors option 2 (+ −1 auto); `applyGameOptionsController()` reproduces the ini override.
- `classicDeadzone(s)`/`classicThrottleGain(s)` = `0.1·k` and `k`; `ClassicSteering` reproduces §3 keyboard ramp and
  stick scaling so game code can feed the original steer units to physics.
- Calibration (min/center/max/invert per joystick axis) replaces the original auto-ranging `maxX`.
