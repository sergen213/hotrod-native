# LVL levels, PKG packages, Thumbs.db

Parser: `src/formats/level.{h,cpp}` (`hr::formats::level`), `src/formats/db.{h,cpp}` (`hr::formats::db`).
Tool: `tools/lvldump` (summary, `--entities`, `--obj DIR`, `--render PNG --view top|start|finish|ex,ey,ez,tx,ty,tz
--collision`, `--all DIR`). Tests: `tests/unit/formats_level.cpp`.
Ghidra references are to `analysis/decomp/<Binary>/decomp.c`.

## 1. Container

`levels/*.LVL` and `pkg/*.PKG` use the same Cine **chunk stream** as CMX models: trailing chunk directory plus
`0xBABEBABE` footer, a 128-byte name per chunk, a `cpParamBlock` field stream, and a `cpPBAnimation` block.
The byte-level container spec is in **docs/re/cmx.md** and is not repeated here. `level::parse` calls `cmx::parse`
and `cmx::buildScene`, then decodes the classes below.

HotRod.exe loads a level in two places: the race loader `Level_LoadRace` (0x41fdf0) and the showroom/garage loader
`Level_LoadShowroom` (0x41f540). Both open the file with `srBinIFStream::open`, upper-case the name (`_strupr`), call
`cpChunkIFStream::importChunks(1,1)`, and keep the resulting root `cpLevelEntity` at `this+0x334`.
`cpLevelEntity::getGraphic` (Cineplay `1001af00`) returns the `cpHierController` that holds every drawable.

Files are opened by bare name. `Game_Main` (0x46de10) registers these search paths with `srFileManager::addPath`, in this
order: `cfg`, `sounds`, `ogg`, `images`, `pkg` (s_PkgDir @0x4882a0), `cmx`, `levels`. `srBinIFStream::openZipFile` then
mounts `resource.rod`. Texture names inside levels therefore resolve under `images/`.

## 2. Class IDs found in LVL/PKG

Counts are over all 8 LVL and 4 PKG files.

| ID | Class | DLL / registration | Count |
|---|---|---|---|
| 0x20000 | srLight | Cine3D | 24 |
| 0x20001 | cpFog | Cine3D | 8 |
| 0x20002 | cpModelInstance | Cine3D | 2074 |
| 0x20003 | cpHierController | Cine3D | 12 |
| 0x20004 | cpNode | Cine3D | 1632 |
| 0x20005 | cpCamera | Cine3D decomp.c:4788; HotRod Level_LoadRace+0x373 0x420163 | 30 |
| 0x20100 / 0x20200 / 0x20300 | cpMeshModel / cpMaterial / cpTextureFile | Cine3D | 1426 / 442 / 540 |
| 0x30000 | cpPhyEnvironment | CinePhysics `10001060` | 8 |
| 0x30001 | cpPhyRealObject | CinePhysics `10005cd0` | 48 |
| 0x30002 | cpPhyMaterial | CinePhysics `10001fe0` | 48 |
| 0x40000 | cpSound3D | CineSound `10002c20` | 3 |
| 0x50001 | cpCMXEntity | Cineplay `1000f840` | 12 |
| 0x50003 | cpSoundEntity | Cineplay `1000e8c0` | 3 |
| 0x50005 | cpClipEntity | Cineplay `1000ea80` | 6 |
| 0x50006 | cpLevelEntity | Cineplay `1000d360` | 8 (one root per LVL) |
| 0x50007 | cpParticleSystemEntity | Cineplay `1000ed60` | 6 (PKG only) |
| 0x50011 | cpPackageEntity | Cineplay `1000d060` | 4 (one root per PKG) |
| 0x50012 | cpCameraEntity | Cineplay `1000f000` | 30 |
| 0x50013 | cpPhysicsEntity | Cineplay `1000f0e0` | 48 |
| 0x50021 | cpDetailEntity | Cineplay `1000f760` | 1215 |
| 0x60000 | cpClipBSP | CineBSP (class node lookup in `~cpClipBSP` `1000101e`) | 6 |

Cine3D registers cpScene as **0x20006**. No LVL file contains one; the game creates its scenes in code
("HarleyGame Scene", "sky Scene", "ShowRoom Scene").

Other registered entity classes that no retail file uses: cpGraphicEntity 0x50002, cpEntity 0x50004,
cpClipPortalEntity 0x50008, cpTriggerEntity 0x50009, cpZoneEntity 0x50010, cpPhyAnchorEntity 0x50014,
cpPhySpringEntity 0x50015, cpPhySuspensionEntity 0x50016, cpPhyConstraintEntity 0x50017, cpPhyRotMotEntity 0x50018,
cpPhyTorqueEntity 0x50019, cpPhysicsPSystemEntity 0x50020, cpDummyEntity 0x50022, cpNPCEntity 0x50023,
cpWaypointEntity 0x50024, cpNPCSpawnerEntity 0x50025, cpPhySuspension 0x30006, cpWavSample 0x40002,
cpOggSample 0x40003.

## 3. Fields per class

Field IDs and names are stored in the files themselves, in the param-block tag 2 and tag 7 entries.
Types use cmx `FieldType`: 1 bool, 7 dword, 8 float, 9 double, 0xb vec3, 0x10 string, 0x11 parser (enum),
0x69 byte array, 0x130 pointer, 0x259 pointer array.

### cpEntity base (every 0x5xxxx entity)
0x5001 EntityName (str), 0x5002 SpawnState (enum), 0x5003 OnControl (enum), 0x5004..0x5008 On/Off delay and
variance and MaxTime (double), 0x5015 Node (ptr to the cpNode that places the entity), 0x5009 TriggerType,
0x500a TargetName, 0x5013 TriggerToggle, 0x500b TriggerFilter, 0x500c..0x5011 trigger timing, 0x5012 TriggerCount,
0x5014 Targets (ptr array), 0x5016 Script (char array), 0x5017 ListenVars, 0x5018 SendVars (byte arrays),
0x501a DetailLevel, 0x5019 Zone (ptr), 0x501b..0x5023 health and damage, 0x5025 Objective#, 0x5026 ScorePoints,
0x5027 IsImportant. Retail values are defaults (no scripts, no triggers, health -1).

### cpLevelEntity (root of an LVL)
0x5601 CDTrack (dword; 2 in every file), 0x5602 Entities (ptr array of every entity, class 0x50000), 0x5603
GraphicHier (ptr to the single cpHierController, named `<LEVEL>.CMX_LOADED`). HotRod gathers entities by class with
`cpLevelEntity::gatherEntitiesByClassID` (Cineplay `10019840`):
- `Level_GatherZoneEntities` (0x41f010): zones 0x50010 (none in the retail files)
- `Level_GatherCameraEntities` (0x41f3a0) and `Level_GatherReplayCameraEntities` (0x41eed0): cameras 0x50012 (prints " Camera Entities Gathered")
- `Level_GatherPhysicsEntities` (0x41ec20): physics 0x50013, hashed by their 0x5d02 PhysicsObject
- `Level_GatherPackageEntities` (0x41edb0): packages 0x50011

### cpPackageEntity (root of a PKG)
0x5b01 PackageName (empty), 0x5b02 Entities, 0x5b03 Graphic (cpHierController `<NAME>.CMX_LOADED`, which has no
meshes), 0x5b04 FirstWaypoint, 0x5b05 LevelType. HotRod.exe opens these packages by name:
`FX_PEELOUTSMOKE_01_PKG.PKG`, `FX_TAILPIPEFLAMESMOKE_PKG_01.PKG`, `FX_CAR_SMOKE.PKG`, `E_CAR_SMOKE_BLACK.PKG`
(`Race_LoadEffectPackages` (0x45b9f0) @0x45ba43..0x45ba70), plus `car_clip.pkg` (Level_LoadCarClipPkg @0x4045d0) and `%s_BIKEFX.PKG` (Level_LoadRace+0x78f @0x42057f). Neither of
the last two is in resource.rod; both are leftovers from the motorbike game this engine came from.

### cpParticleSystemEntity (PKG)
0x5701 CXMFile (sic; particle CMX), 0x5702 MaxParticles (dword), 0x5703 EmitRate, 0x5704 EmitTimeVar,
0x5708 EjectForce, 0x5707 MaxVelocity, 0x5709 Chaos (float), 0x5705 EmitVarianceXYZ, 0x5706 Gravity (vec3).
Each particle system's Node is an unparented cpNode that orients the emitter. Example:
FX_TAILPIPEFLAMESMOKE uses 120 particles with gravity (0,3,-5).

### cpCameraEntity / cpCamera
0x5c01 Camera (ptr to cpCamera 0x20005), 0x5c02 DynamicFOV. cpCamera has the node frame 0x1001..0x1006 plus:
0x1701 Near Clip Range, 0x1702 Far Clip Range (double), 0x1703..0x1706 Near/Far Environment Range/Scale (float),
0x1707..0x170a ViewPlane UMAX/UMIN/VMAX/VMIN, 0x170b ViewPlane DIST, 0x170c Projection Type. Every retail track has
5 entities named `CAMERA_REPLAY_OBJ` (replay cameras) with clip range 0.1..1000 and UMAX 0.7698 / VMAX 0.5774
(a 75.2° × 60° frustum). Each is placed by its Node.

### cpPhysicsEntity / cpPhyRealObject / cpPhyMaterial / cpPhyEnvironment
cpPhysicsEntity: 0x5d01 Hierarchy, 0x5d02 PhysicsObject (ptr 0x30001), 0x5d03 MeshModel, 0x5d04 CMXGraphic,
0x5d05 UseMeshAsGraphic, 0x5d06 CollisionWAV, 0x5d07 WAVVolume, 0x5d08 WAVRange, 0x5d09 IsOccluder, 0x5d0a IsKeyframed,
0x5d0b MaxTransForce.

cpPhyRealObject: node frame 0x1001..0x1006 (Location, RotColumn0..2), plus
- 0x3101 NoCollisionGroup ("WORLD")
- 0x3102 IsUnmoveable, 0x3103 IsBall, 0x3104 BallRadius, 0x3105 StartsAlive, 0x3106 CollisionEnabled
- 0x3108 PhyMaterial (ptr), 0x3107 PilingOptionOn, 0x3109 Mass
- 0x310a RotationInteriaIsFactor, 0x310b RotationInertia, 0x310c SpeedDampening, 0x310d RotationSpeedDmping
- 0x310e ExtraRadius, 0x310f IsPhantom
- **0x3110 CompactSurface** (byte array, §4)
- 0x3111 Environment (ptr)

cpPhyMaterial: 0x3201 Friction, 0x3202 Elasticity (double). cpPhyEnvironment: 0x3001 Gravity = (0,-9.81,0) in every file.

Every race track has two static objects: `CLIP_<TRACK>` (the road surface, friction 1, 320 triangles) and
`CLIP_WALL_<TRACK>` (invisible side walls about 76 units tall, friction 0, 768 triangles). Extra objects:
TRACK_03 has two bridge clips; TRACK_TEST_00 and AUTOSALES have phone-pole boxes; SHOWROOM and AUTOSALES each have one
floor box. All physics objects have elasticity 0.1.

### cpClipEntity / cpClipBSP (finish trigger)
cpClipEntity: 0x5501 MeshModel, 0x5502 ExportGraphic, 0x5503 ClipBSP (ptr 0x60000), 0x5504 Contents, 0x5505
AnimatedClip. cpClipBSP: 0xf001 Contents (dword), 0xf002 Mins, 0xf003 Maxs (vec3), 0xf004 NumNodes, 0xf005 Nodes
(byte array, 12 bytes per node), 0xf006 NumPlanes, 0xf007 Planes (byte array, 20 bytes per plane).

```
node  { i32 plane; i32 front; i32 back; }              // child < 0 = leaf
plane { u32 unused; f32 nx, ny, nz; f32 dist; }       // first dword is uninitialised exporter memory
```
`cpClipBSP::pointInfo` (CineBSP `10001177`) starts at node 0. While the index is >= 0 it takes `front` when
`dot(n,p) - dist >= eps` and `back` otherwise. The leaf result is -1 for empty space and -2 for solid; this was
checked on TRACK_01.

The planes are in **world space**. Mins/Maxs are the solid's bounds padded by exactly 1.0 unit. Every race track
has exactly one cpClipEntity (Contents 1). It stores two identical 6-node box trees (nodes 0..5 and 6..11), and the
box's near face is exactly at the finish-line z (table §6).

### cpSoundEntity / cpSound3D
cpSoundEntity has 0x5301 Sound (ptr to cpSound3D). cpSound3D has the node frame plus 0x4001 SoundSample (null),
0x4002 WAVName, 0x4003 Volume, 0x4004 Range, 0x4005 Type (enum value 1). Instances:

| Level | Entity | WAV | Range |
|---|---|---|---|
| TRACK_DRAG_01 | SND_CROWD_1 | CROWD_1.WAV | 500 |
| SHOWROOM | RADIO | AMBIENT_SHOWROOM.WAV | 25 |
| AUTOSALES | JUNKYARD | AMBIENT_COUNTRY.WAV | 25 |

The other tracks have no ambient sound in the LVL.

### cpCMXEntity
0x5101 CMXGraphic. TRACK_02, TRACK_DRAG_01 and TRACK_TEST_00 contain the start-light flares RACE_3, RACE_2, RACE_1
and RACE_GO, which use `FX_STARTFLARE_{RED,ORANGE,YELLOW,GREEN}_01.CMX` (not drawn by the port, race.md).

### cpFog
0x1401 Density (float), 0x1402 Range Start, 0x1403 Range End (double). The chunk is named "EXPORT FOG". The colour
comes from the root cpHierController's 0x1601 FogColor; 0x1602 BackgroundColor is also stored there.

## 4. IVP_Compact_Surface (cpPhyRealObject.CompactSurface)

CinePhysics wraps the Ipion Virtual Physics engine (`gcAddCompactSurface(IVP_Compact_Surface*)`). The byte array is
an `IVP_Compact_Surface`, little-endian, with every offset relative to the structure it appears in:

```
+0   f32 mass_center[3]
+12  f32 rotation_inertia[3]
+24  f32 upper_limit_radius
+28  u32 max_factor_surface_deviation:8 | byte_size:24     // byte_size == array length (checked)
+32  i32 offset_ledgetree_root                              // from surface start
+36  i32 dummy[3]
+48  ledges ...
ledgetree node (28 bytes): i32 offset_right_node (0 = terminal; the left child follows at +28),
     i32 offset_compact_ledge (from the node), f32 center[3], f32 radius, u8 box_sizes[3], u8 free
compact ledge (16 bytes): i32 c_point_offset (from the ledge), i32 client_data, u32 flags (0x604: is_compact=1),
     i16 n_triangles, i16 reserved; followed by n_triangles × 16-byte triangles
triangle: u32 tri_index:12 | pierce_index:12 | material_index:7 | is_virtual:1;
     3 × u32 edge { start_point_index:16 | opposite_index:15 (signed) | is_virtual:1 }
point (16 bytes): f32 x, y, z, hesse_val
```
The retail ledges are 2-triangle ledges: one triangle plus its back face. All ledges in a surface share one point
array. Point coordinates are in the object's **local** frame. Applying the cpPhyRealObject's Location/RotColumn
frame puts them exactly on the rendered road. `lvldump --render --view top --collision` overlays them, and the
`Track01Layout` test checks that the road triangle under SPAWNPOINT01 is at the spawn height.

## 5. Coordinate system and units

The coordinate system is left-handed (D3D): +X right, +Y up, +Z down the track. Previews are only correct with
left-handed projection. Evidence: "HOT ROD", "TV-6" and the welcome banner read correctly only in that view
(analysis/level_preview/*_start.png). `lvldump --obj` writes raw Cine coordinates, so right-handed OBJ viewers show a
mirror image.

Unit [INFERENCE]: **1 unit = 2.54 m.** The exporter scale is 0.3937, and fog ranges and track lengths are round
metres times 0.3937: fog start is always 3.937007 = 10 m, and spawn-to-finish distances are 157.48 = 400.0 m
(table §6). Car bodies are about 1.8 units (about 4.6 m) long (docs/re/cmx.md).

## 6. Track semantics (HotRod.exe)

- Track index to file (`cpGameStats::getTrackLevelName` (0x4183a0)): 0 → `TRACK_TEST_00.LVL`, 5 → `TRACK_DRAG_01.LVL`, otherwise `TRACK_%02d.LVL`.
  The GameSpy map name (switch GameSpy_InfoCallback+0x50 @0x417310) is 0 "Test Track", 1..4 "Track 0N", default "Track 01".
  "Bonus Track" s_BonusTrack @0x489398 is used only as the initial value.
- cfg/Tracks.ini lists TRACK_00..TRACK_13. TRACK_05..12 point to `M_TRACK_0N.LVL` (morning) and `E_TRACK_0N.LVL`
  (evening), which do **not** exist in resource.rod. Classes: D=01 City, C=02 Industrial, B=03 Docks, A=04 Beach.
  gameoptions.ini `TRACK_NAMES` lists TRACK_00..04.
- **Spawn / lanes**: nodes `SPAWNPOINT01`, `SPAWNPOINT02` (`Level_FindSpawnPoints` (0x41e460) loops `SPAWNPOINT%02d` over 2 cars and
  stores the world location and rotation). The showroom uses only SPAWNPOINT01 (`Level_LoadShowroom` (0x41f540)).
- **Cameras**: `srRegistry::find(cpNode, "STARTCAM")` and `"ENDCAM"` are asserted in `Level_LoadRace` (0x41fdf0) and are animated
  nodes (16..31 keys). cfg/Cameras.ini also names StartCam_NN/EndCam_NN/CopCam_NN.cmx files.
- **Sky**: the model instance `SKYBOX_%s` (`Level_LoadRace` (0x41fdf0) @0x420715) is reparented into a separate "sky Scene" with
  its own camera (clip 0.05..10000, aspect 4/3). It is hidden when settings slot 10 is 0.
- **Ambient light**: cfg/ambients.ini, row r, columns 1..3 × (1/255) (`0x479760` = 0.0039216). Row r is the
  line index of the level name in **cfg/Specularity.ini** (`Level_GetSpecularityRow` (0x424cf0)), not in ambients.ini. Both files list
  levels in the same order. Specularity.ini also gives the car specular colour, power and env map per level.
- **Finish**: the finish-line graphic is node `FINISH_LINE_NEW_<LEVEL>` (a 2-triangle quad using FINISH_LINE.TGA,
  opacity 0.75). The trigger is the cpClipBSP described above. The race code at `0x401b7f` and `0x42b326`
  string-compares each name in the car's contact-name list (`[car+0x54]+0x1c8`, count `+0x1d0`) against "VOID"
  s_VOID @0x488200 and "FINISH" s_FINISH @0x4881f8. UNKNOWN: which code writes "FINISH" into that list. A clip contents → name
  mapping is the likely source (`cpClipBSPGen::findContents(srTexture*)`), but this is unverified.
- **Start lights**: the RACE_3/2/1/GO cpCMXEntities exist only on TRACK_02 and TRACK_DRAG_01; TRAFFICLIGHT_* meshes
  appear elsewhere. The HUD countdown is separate (HUD_Lights_0N.cmx, docs elsewhere).

| Level | SPAWN1 (x,y,z) | SPAWN2 x | Finish z (= trigger plane) | Length (units / m) | Trigger x / y range | Fog density, start..end |
|---|---|---|---|---|---|---|
| TRACK_TEST_00 | (1.1643, 0.5718, -90.5512) | -1.2270 | 66.9291 | 157.480 / 400.0 | ±3.36 / y up to 53.11 | 0.112, 11.42..60.06 |
| TRACK_01 (City) | (0.8292, 0.0000, -79.5276) | -1.1616 | 77.9528 | 157.480 / 400.0 | -3.04..2.71 | 0.6, 3.94..35.43 |
| TRACK_02 (Industrial) | (0.9424, 0.0433, -58.0217) | -1.1616 | 106.6933 | 164.715 / 418.4 | -5.13..5.16 | 0.6, 3.94..27.56 |
| TRACK_03 (Docks/river) | (1.0553, 0.0394, -57.8772) | -1.1616 | 106.6933 | 164.570 / 418.0 | -4.44..4.64 | 0.7, 3.94..23.62 |
| TRACK_04 (Beach) | (0.9743, 0.0000, -116.1417) | -1.1616 | 41.3386 | 157.480 / 400.0 | ±3.36 | 1.0, 3.94..15.75 |
| TRACK_DRAG_01 | (1.6775, 0.5688, -91.7323) | -2.2900 | 65.3543 | 157.087 / 399.0 | -4.64..4.27 | 0.112, 8.54..26.82 |

The SPAWN2 y and z values equal SPAWN1's. The lane axes are SPAWNPOINT01 at +x and SPAWNPOINT02 at -x, both facing
+Z (identity rotation). Trigger x ranges are Mins/Maxs ± 1, computed from the stored planes for TRACK_01; for the
other tracks they are derived as Mins + 1 / Maxs - 1. There are no 1/8-mile or 1/4-mile marker nodes in any LVL;
UNKNOWN whether the game computes intermediate splits from distance. TRACK_02/03 are about 7.2 units longer than
400 m. UNKNOWN whether the timer starts at the spawn line (the start timing lives in HotRod.exe `Race_ResultEvent` (0x4229d0),
traced by PhysicsRE).

SHOWROOM and AUTOSALES are garage/dealer scenes: one SPAWNPOINT01, a floor box clip, and no cameras or triggers.

## 7. Water, sky and lighting content

- TRACK_03 river: mesh `RIVER_NEW_BOTTOM_TRACK_03` (with `_LOD0..3`). It is vertex/UV animated through
  cpMeshModel keyframes (13 keys over an animation length of 120), uses material
  `RIVER_WATER_BOTTOM ( STANDARD )_PASS_0_TRACK_03`, and is drawn opaque with fog. `ST_RIVERBED_ANIM_TRACK_03` is
  a static model instance. Water is visual only; there is no physics water.
- Lighting: srLights per level are AUTOSALES 1, SHOWROOM 6 (omni), TRACK_01 3, TRACK_02 5, TRACK_03 4, TRACK_04 3,
  TRACK_DRAG_01 1, TRACK_TEST_00 1. They are named `<LEVEL>.CMX_FDIRECT0N` / `_SUN_LIGHT` / `_OMNI_0N`. Lights
  are not checked for the "directional" flag here. Per-vertex lighting is baked into the meshes' VertexDIG/VertexDCG colours (cmx.md); there are no
  lightmap textures.
- Parked low-poly cars use `CANDYCOAT_LP_*` / `CANDYCOAT_LOWPOLYCAR*` textures. These are absent from
  `resource.rod/images` and are found in the install's loose `Candycoats/` folder [INFERENCE: the same lookup path
  CmxRE uses].

## 8. PKG summary

| File | Particle CMX: max, rate, eject, vmax, chaos, variance, gravity |
|---|---|
| FX_CAR_SMOKE.PKG | CAR_SMOKE.CMX: 120, 0, 1, 1, 0, (360,360,360), (0,-1,0) |
| E_CAR_SMOKE_BLACK.PKG | CAR_SMOKE_BLACK.CMX: 120, 1, 1, 1, 0, (45,45,0), (0,1,0) |
| FX_PEELOUTSMOKE_01_PKG.PKG | FX_PEELOUTSMOKE_01.CMX: 120, 3, 1, 1, 0.05, (5,0,5), (0,-1,0) |
| FX_TAILPIPEFLAMESMOKE_PKG_01.PKG | 3: FX_TAILPIPEFLAMESMOKE_01 (120, var 90°), FX_TAILPIPEFIREBALL_01/02 (120, eject 5) |

Run `lvldump pkg/<NAME>.PKG` for every value. The particle simulation (cpParticleSystemEntity update in Cineplay)
has not been reverse-engineered yet: UNKNOWN.

## 9. Thumbs.db (the only *.db files)

`menu/RACERS/Thumbs.db` (144 entries) and `menu/SHOPPER_CARS/Thumbs.db` (46 entries) are Windows XP Explorer
thumbnail caches that were zipped into resource.rod by accident. No original binary contains the string "Thumbs"
or ".db", so the game ignores them.

Format: an OLE2 compound file (`D0 CF 11 E0`, 512-byte sectors, mini stream below 4096 bytes).
- `Catalog` stream: u16 header length (16), u16 version (6), u32 count, u32 width (96), u32 height (96); then per
  entry: u32 length, u32 index, u64 FILETIME, UTF-16 file name.
- Thumbnail streams are named by the decimal index written backwards. Each has a 12-byte header {12, 1, size} and
  a 16-byte image header, followed by a JPEG starting `FF D8 FF C0` (no JFIF segment).

## 10. Verification

- `lvldump --all _orig/rod/levels`, `--all _orig/rod/pkg`, `--all _orig/rod/menu/RACERS`, `--all
  _orig/rod/menu/SHOPPER_CARS`: all 8 + 4 + 2 files parse.
- Previews in analysis/level_preview/ (gitignored): `<LEVEL>_start.png` and `<LEVEL>_top.png` (with collision,
  spawns and trigger overlay) were inspected visually.
- `hr_unit_tests --gtest_filter=FormatsLevel*`: 7 tests.
