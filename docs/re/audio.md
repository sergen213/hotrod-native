# Audio (CineSound.dll + HotRod.exe sound usage) and title video

Implementation: `src/audio` (`hr_audio`), `src/media` (`hr_media`). Addresses are CineSound.dll (0x10000000 base)
or HotRod.exe (0x400000 base); `[addr]` = constant read from the binary.

## 1. Files

| Where | What |
|---|---|
| `resource.rod` `sounds/*.wav` (61) | RIFF PCM, mono 22050 Hz 16-bit, except `LOADING.WAV` (8-bit), `TITLE.WAV` (44.1 kHz stereo), `CARSND_BRAKESOFT.WAV` and `LONG_MENU_AMBIENT.WAV` (44.1 kHz mono). **`LOADING.WAV` and `Revs.WAV` are silent placeholders** (all-zero data). No ADPCM anywhere. |
| install `ogg/*.ogg` (15) | Vorbis. `Title.ogg` 44.1 kHz stereo 54.29 s (= the title video length), `Long_Menu_Ambient.ogg` (44.1 kHz stereo), `Ambient_Showroom.ogg` (44.1 kHz mono, unreferenced), and the Dave McClelland voice tips (`*_Screen.ogg`, `Hot_Rod_Drag_Tour`, `Last_Minute_Tweaks`, `Racing_Events`, `Shopper`, `Skip_to_Race_Day`, `Starting_a_Race`, all 48 kHz stereo). |
| install `videos/title.avi` | AVI, MS-MPEG4 v2 (`MP42`), 320x240, 29.97 fps, 54.29 s, **no audio stream** (ffprobe). |

Names are resolved through the normal data search (resource.rod first, then the addPath dirs `cfg, sounds, ogg,
images, pkg, cmx, levels`, data.md), so the game passes bare names (`"Title.ogg"`, `"ROAR.WAV"`).
`cfg/ambients.ini` is **not audio**: it is the per-level ambient *light* colour (r g b 0..255).

CineSound classes: `cpSoundSample` 0x40001 (loader, `cpWavSample` 0x40002 / `cpOggSample` 0x40003 — the OGG decoder
is linked into CineSound, string "vorbis"), `cpSound3D` 0x40000 (a playing node), `cpSoundEntity` 0x50003 (level
entity, levels.md). Every sample is decoded completely into a DirectSound buffer; `cpSound3D` instances share it with
`DuplicateSoundBuffer`. No streaming, no CD audio use (cpCD exists but the game never plays tracks).

## 2. Device (`snd_init` @10006540)

- DirectSound primary buffer `WAVEFORMATEX {PCM, 2 ch, 22050 Hz, 88200 B/s, align 4, 16 bit}` (0x20001/0x5622/0x15888).
  The mix is therefore 22050 Hz: 44.1/48 kHz music and voices lose everything above 11 kHz. Our mixer runs at
  `kOriginalMixRate = 22050` and SDL resamples to the device.
- 32 voice slots (`g_VoiceSlotFree` (0x10027fb8), 32 bytes set to 1). `update_sound_system` keeps the list sorted (SortSoundsByPriority (0x10007500)) and
  stops everything beyond index 0x20 → at most **32** sounds play. (`Mixer::kMaxVoices = 32`; we refuse new voices
  instead of re-sorting.)
- Volumes: `sndSetPrimaryVolume(v)` / `sndSetCDVolume(v)` (0x10005740 / 0x100056d0) set the **Windows mixer**
  wave-out / CD line (`mixerSetControlDetails`), i.e. system volume, not a DirectSound gain. HotRod.exe init
  Game_Main (0x46de10): option 0xd (sound on) == 0 → both 0, else primary = option 0xe · k_VolumeScaleOneTwelfth [0x47a040]=1/12 and CD =
  option 0x10 · 1/12; the Sound screen uses ·0.1 (screens/sound.md). Since the music/voice tips play through
  DirectSound, the original "CD Audio" slider has no audible effect [INFERENCE]; our port maps it to the Music
  category so it does something. `set_effect_volume` (@10007180) is never called.

## 3. cpSound3D

Fields: +0x1f8 DS buffer, +0x1fc sample, +0x204 stopped flag, +0x208 **type**, +0x20c **max volume**, +0x218
last DS volume, +0x21c priority (= type + volume), +0x220 loop start position, +0x224 voice slot, +0x22b **force
volume**, +0x230 **range** (double), +0x238 original frequency (sample).

Types: **1 = loop** (played with `DSBPLAY_LOOPING` from +0x220; `add_sound` keeps the object), **2 = positional
one-shot** (`add_sound` plays a clone), **3 = non-positional one-shot**.

- `load(name, maxVol, type)` @10004a80: shares/loads the sample, **+0x220 = rand() % sampleLength** — loops start at
  a random position every time they are played.
- `add_sound_no_clone` @10006b20 (what HotRod.exe uses): if playing → `remove_sound`; reset; queued — it starts
  on the next `update_sound_system`, so a sound always restarts from the beginning (loops from +0x220).
- `update_sound_system` @10006e60, every frame: for each queued/playing sound `update_3d_effect(mic, micMatrix,
  micScale, 1.0)`; finished one-shots are dropped.
- Microphone = `set_microphone_location(pos, matrix)` @10007110 (race: camera, menus: origin/identity);
  `set_microphone_scale` is stored but unused by update_3d_effect.

### update_3d_effect @10004680 (`compute3dEffect`)

```
d = |soundWorldPos - mic|;  if d == 0: d = 0.01                      [0x1001bf98]
v = d <= range ? 1 / (d/range + 1)^2 : 0
type 3: v = 1;  type 1: v *= 1.75 [bf90];  type 2: v *= 1.2 [bf88]
v = clamp(v, 0, 1);  if type != 3: v *= 0.925 [bf78]
v = min(v, maxVolume)
pan = 0;  if type == 1 && d > 0.1·range [bf70]:
    x = dot(normalize(sound - mic), micMatrix.row0);  pan = -(x^3) · 50 [bf68]
if forceVolume: v = maxVolume
setSBVolume(v, 1.0); setPanning(pan)
```

- `setSBVolume(v, k)` @10004570: `DS volume (mB) = -trunc((1 - v·k) · 2 · 5000)` ([0x1001bf40] = 5000.0) → linear
  in dB: v = 1 → 0 dB, 0.9 → −10 dB, 0.5 → −50 dB, 0 → −100 dB (DSBVOLUME_MIN, silent). `cineVolumeToGain`.
- `setPanning(p)` @100045c0: clamp(p, −100, 100) · 10 → ±1000 mB (±10 dB on the opposite channel). `cinePanToDb`.
  The sign convention depends on the row layout of the matrix the game passes [UNVERIFIED against a capture].
- `setFreq(hz)` @10004620: clamp(hz, 1000, 45000) Hz → `SetFrequency`. `cineClampFrequency`.

## 4. cpGameSounds (HotRod.exe `g_GameSounds` (0x4a0358), table cpGameSounds::loadTable (0x416950))

31 slots, all loaded with range 75.0, max volume 1.0. Types: slot 0 `LOADING.WAV` and 0x11 `bullet_time_inside.wav`
are 1 (loop), all others 3. Play cpGameSounds::play (0x416820) = stop + play (ids 0x13..0x1e suppressed when option 0x2f ≠ 0),
play-if-idle cpGameSounds::playIfIdle (0x4167b0), stop cpGameSounds::stop (0x416900). Table, ids and screen triggers: ui.md §6 (`GameSound` enum).
Race triggers: start lights 10/9/8/11 (race.md §3), `Revs.WAV` (5, silent file) on race start, win/lose 7/6,
`Engine_Damage.wav` (14) on breakdown, bullet time 0x10–0x12 (Race_ToggleBulletTime (0x424aa0)/b20).

**Music.** There is no music system and **no crossfading**: screens hard-start/stop sounds.
- Menu ambience: `LONG_MENU_AMBIENT.OGG` (cpMenuSystem::create (0x457da0), type 1 loop at the origin, max volume 1.0, or 0.1 when
  option 0x2e "disable menu background sounds"); kept playing by the menu loop cpMenuSystem::run (0x457140) → effective volume
  0.925 (type-1 rule) = −7.5 dB, or 0.1 = −45 dB.
- Title: `Title.ogg` (0x0f) starts with the video; ambience is set to 0.1 while the video plays (startup.md §3).
- Voice tips (0x13–0x1e) are the only per-screen audio.
- Level ambience: `cpSoundEntity` in the LVL (levels.md): `CROWD_1.WAV` (drag strip, range 500),
  `AMBIENT_SHOWROOM.WAV` (showroom), `AMBIENT_COUNTRY.WAV` (autosales), type 1.

## 5. Car sounds (cpJeep, HotRod.exe)

### Sound set (vehicle init cpJeep::init (0x4293d0), prints "Using soundset: ")

By the vehicle horse-power modifier (+0x384, 0..1): `hp > 0.6` k_EngineSndTurboHp [0x479894] → `CARSND_TURBO_`, `hp > 0.2`
k_EngineSndMediumHp [0x479898] → `CARSND_MEDIUM_`, else `CARSND_JUNKER_`.

13 slots at vehicle +0x2f8 (cpJeep::createSoundSlot (0x42ad90): range 25.0, max volume 1.0, **force volume set on every slot**, type-1
slots are `add_sound`ed immediately and loop for the car's lifetime):

| slot | file | type | trigger |
|---|---|---|---|
| 0 | `<set>IDLE.WAV` | 1 | engine loop (neutral) |
| 1 | `<set>GEARSHIFT.WAV` | 3 | successful shift up (cpVehiclePhysics::shiftUp (0x469160)) or down (cpVehiclePhysics::shiftDown (0x469340)), Race_UpdatePlayerInput (0x4214f0) |
| 2 | `<set>DRIVE.WAV` | 1 | engine loop (in gear) |
| 3 | `<set>TOPDRIVE.WAV` | 1 | engine loop (5th, tach ≥ 50) |
| 4 | `<set>REV.WAV` | 3 | throttle in neutral: once per press (latch vehicle +0x3c0, cleared on release), only if not playing |
| 5 | `<set>NITRO.WAV` | 3 | nitro fired (play-if-idle) |
| 6/7/8 | `CARSND_BRAKESOFT/MEDIUM/HARD.WAV` | 3 | only from replayed/network input events 10/11/12 (no local trigger found) |
| 9 | `<set>BURNOUT{1,2,3}.WAV` (rand()%3 once per car) | 2 | launch: first throttle in gear (vehicle +0x1b0 latch) |
| 10 | `ROAR.WAV` | 3 | launch too, if hp ≥ 0.9 k_RoarMinHorsepower [0x477df0]; max volume set to 0.8 first |
| 11 | `CarCrash.wav` | 3 | player hits the AI (Race_OnPlayerHitOpponent (0x46bd70)) |
| 12 | `<set>BLOWOUT.WAV` | 3 | loaded, never played |

Because of force volume, car sounds are never distance-attenuated; only the loops (type 1) get pan.

### Engine update cpJeep::updateEngineSound (0x42aee0) (each frame)

`tach` = Car_UpdateTach (0x4695e0) (physics.md §5: 0..100; raw free-rev rpm `+0x98` in neutral or before the green light, the
smoothed in-race tach otherwise — note this function advances the smoothing on every call, and the engine update
calls it 1–2 times). `orig` = the loop sample's own rate (all 22050 Hz).

```
idleV = driveV = topV = 0;  idleF = driveF = topF = 0
if gear < 0 (neutral):                idleV = 1; idleF = tach·0.01·orig + orig      k_EnginePitchPerTach [0x4798b0]
elif gear > 3 && tach >= 50 k_TopDriveMinTach [0x4798ac]: topV = 1; topF = tach·0.005·orig + orig     k_TopDrivePitchPerTach [0x4798a8]
else:                                 driveV = 1; driveF = tach·0.01·orig + orig
maxVolume(idle, drive, top) = idleV, driveV, topV        (force volume → DS 0 dB or −100 dB)
setFreq(idle, idleF); setFreq(drive, driveF); setFreq(top, topF)   (0 → clamped to 1000 Hz, inaudible)
```

So exactly one loop is audible and the switch is instantaneous (no layering, no crossfade, no throttle/load
dependence): idle 1.0×..2.0× pitch, drive 1.0×..2.0× (in-race tach floor 0.1 → 1.1×), top-drive 1.25×..1.5×.
There is **no** tire-squeal/slip synthesis, turbo whistle, blow-off or backfire sound (the tailpipe flame is visual).

Multiplayer remote cars (`g_ReplayPlayback (0x4a04ec) ≠ 0`): the six values (idleV, idleF, driveV, driveF, topV, topF) come from the
network slots 0xd..0x12 instead, and every slot's max volume is `f = clamp((50 − min(d, 50))·0.02·1.25, 0.85, 1)`
with d = distance to the local car (+0x314). Not implemented yet (needs hr_net).

`EngineSound::update(tach, gear, throttle)` implements the update and the REV latch; `launch()`, `play(CarSound)`
cover the rest. Throttle/load/"shifting" of the planned API do not influence the original's engine sound, so they
are not parameters.

## 6. Settings mapping (port)

`Settings::audio`: master → mixer master; sfx → Sfx (original "Sound FX" = primary volume); music → Music
(Title.ogg, menu ambience; original "CD Audio"); voice → Voice (voice tips). Linear gains, applied after the
CineSound dB law.

## 7. Title video

Played by cpMenuSystem::playTitleVideo (0x456e40) via `AVIFIL32` + the shipped `MPEG4_Codec/MPG4C32.DLL` (VideoPlayer_Construct (0x46c7b0)..VideoPlayer_IsOpen (0x46cad0), scaling
UNKNOWN — screens/startup.md §3). `hr::media::VideoDecoder` decodes it with FFmpeg's `msmpeg4v2` decoder to RGBA;
`VideoPlayer` streams frames into one renderer texture and is skippable; the soundtrack is `Title.ogg`
(GameSound 0x0f), started by the caller. hr_media is built only when FFmpeg development packages are found.

## 8. Unknowns

- Pan sign (matrix row convention) — compare with a Wine capture.
- The exact order of the 32-voice priority sort (SortSoundsByPriority (0x10007500)).
- Whether DirectSound in the original drivers applied any interpolation when resampling (we use linear).
