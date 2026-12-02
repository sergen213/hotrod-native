# CMX model format (`cmx/*.CMX` in resource.rod)

CMX files are **Cine engine chunk streams** written by Canopy's 3ds Max exporter ("CMAXMTL" material names).
They are not Cal3D: `CAL3D.dll` is linked but no CMX code path touches it. All 85 retail files parse with the
spec below (`cmxdump --all _orig/rod/cmx` → `parsed 85/85 files, unknown tags: 0`).

Implementation: `src/formats/cmx.{h,cpp}` (`hr::formats::cmx`), tool `tools/cmxdump`, tests
`tests/unit/formats_cmx.cpp`. All integers little-endian. Addresses are image VAs of the retail DLLs
(Ghidra projects in `ghidra/<Name>`).

## Loader call chain

| Step | Function | Address |
|---|---|---|
| open file, build stream | `cpHierManager::loadCMX(char const*)` | Cine3D `1000cb30` |
| per-file import (registers handlers, names root `<file>_LOADED`) | `cpHierStream::importChunks(int)` | Cine3D `1000d810` |
| read directory | `cpChunkIFStream::readChunkDir()` | CineCore `100082e0` |
| directory hash insert / lookup | `cpChunkStreamDir::addChunk` / `findChunk` | CineCore `10008d40` / `10001030` |
| import every chunk, last index first; index 0 = root | `cpChunkIFStream::importChunks(int,int)` | CineCore `10007f70` |
| lazy import of a pointer target | `cpChunkIFStream::importNOW(ulong)` | CineCore `10007a70` |
| dispatch by class ID | `cpIOManager::import(cpChunkIFStream&, cpChunk*)` | CineCore `1000ae00` |
| read 128-byte chunk name | `cpClassIOHandler::importClassData` | CineCore `100090d0` |
| field stream | `cpParamBlock::importData(cpChunkIFStream&, int)` | CineCore `1000b9a0` |
| generic field tags 1–7 | `cpParamBlock::Field::importData` | CineCore `1000d350` |
| keyframes | `cpPBAnimation::importPBAnimationData` | CineCore `10015510` |
| one key | `cpPBAnimKey::importPBAnimKey` | CineCore `10018c70` |
| texture chunk (name only) | `cpTextureFileIOHandler::import` | Cine3D `10017660` |

Stream primitives (`srBinIStream`, dx.dll): `getDWord` `10007aa0` (4 bytes, byte-swapped only if the stream's
byte order differs — never for retail files), `getChar` `100079e0` (1 byte), `operator>>` overloads
`10007c90..10008060` (float 4 bytes, double 8, vectors = consecutive floats/doubles/dwords).

## File layout

```
0x000000  chunk data, concatenated (each chunk starts at its directory offset)
...
dirStart  directory: N entries × 16 bytes
          u32 chunkId     arbitrary unique ID (pointer fields refer to it)
          u32 classId     srRegistry class (table below)
          u32 offset      file offset of the chunk's 128-byte name
          u32 end         end offset of the chunk's data (see quirk)
EOF-8     u32 dirSize     = N*16
EOF-4     u32 0xBABEBABE  footer magic (assert "footer_magic == MAGIC_CHUNKSTREAMDIR")
```

`readChunkDir` seeks to EOF-8, reads `dirSize` and the magic, seeks to `EOF-8-dirSize` and reads `dirSize/16`
entries (`addChunk(classId, chunkId)`, then `+8 = offset`, `+0xC = end`). The loader only uses `offset`.

Quirk: for the `cpHierController` root, `end` is **not** the end of its own data: it equals the `end` of a scene
node chunk that follows it (the exporter brackets the node subtree). For every other chunk `end` = offset
right after its animation block. Retail directories always list the root first.

There is no file header: offset 0 is the root chunk's name buffer, which is `"ANONYMOUS\0"` followed by
uninitialised exporter stack bytes (the "garbage" seen in hexdumps). Every name buffer is 128 bytes,
NUL-terminated, garbage after the NUL.

## Chunk body

```
char      name[128]
-- cpTextureFile (0x20300) chunks stop here (end = offset + 0x80) --
ParamBlock            fields of the object
Animation             keyframes (always present, possibly 0 keys)
```

### ParamBlock (`cpParamBlock::importData` 1000b9a0)

```
u32 0x648D9409                  magic (no magic => importData returns 0)
u32 n; u32 header[n]            retail: n=2, {0x00000100, 0x012A0209}; read and ignored
repeat:
  u32 member                    0 => end of block; must be 4 (assert "memberID == Field::ID_FIELD_TYPE")
  u32 4                         ignored (writer emits 4)
  u32 type                      field type (table below)
  u32 1, u32 tag1Value          tag1Value ignored by the loader; retail: 0x20202020 or 7 (exporter garbage)
  u32 2, u32 fieldId            class field ID (e.g. 0x1001 Location)
  repeat:                       field tags until tag 0
    u32 tag; payload
```

If the object already declares `fieldId` (normal case) the existing field imports the data; otherwise a new
field of the file's `type` is created. Field tags are dispatched by `Field::importData` (1000d350):

| tag | payload | meaning |
|---|---|---|
| 1 | u32 | field+4 |
| 2 | u32 | field ID |
| 3 | u32 | flags (stored `|2`); retail 12 |
| 4 | u32 | type |
| 5 | u32 | retail 1 |
| 6 | u32 | retail 0 |
| 7 | u32 len, char[len] | field name (NUL included) |
| other | type-specific (below), else `u32 len, len bytes` skipped |

Every typed field importer falls back to `srCmxField_importBaseTags` (0x1000d8e0): tag **100** u32 (retail 0) and tag **110** u32
(retail 1). Anything still unhandled is skipped as `u32 len + bytes` — the parser does the same and counts
them (`File::unknownTagCount`, 0 for retail).

### Field types (file values; jump table `1000c610`, importer = vtable slot 5)

| type | name | tag 200 value | importer |
|---|---|---|---|
| 1 | Bool | 4 bytes (int) | `10012e10` |
| 2 | Char | 1 | `10012e50` |
| 3 | Short | 2 | `10012e90` |
| 4 | Int | 4 | `10012e10` |
| 5 | Byte | 1 | `10012f70` |
| 6 | Word | 2 | `10013000` |
| 7 | DWord | 4 | `10013090` |
| 8 | Float | 4 | `100130d0` |
| 9 | Double | 8 | `10013160` |
| 10 | Vec2 | 8 | `100131f0` |
| 11 | Vec3 | 12 | `10013290` |
| 12 | Vec4 | 16 | `10013330` |
| 13 | — | assert "import: unknown" | |
| 14 | Vec3i | 12 | `100133e0` |
| 15 | Vec4i | 16 | `10013480` |
| 16 | String | tag 0xD2: `u32 len, char[len]`; tag 0xD3: u32 | `1000da00` |
| 17 | Enum (`addEnumField`; object 0x418 bytes, vtable `1001f72c`) | tag 2001: `u32 4, u32 value` | `1000dd70` |
| 18 | Flag | loader creates no field object for file type 18 → generic length skip; `FlagField::importData` (`1000de00`) reads tags 0x7E5/0x7E6 as `u32 4, u32 value` for class-declared flag fields. Not in retail | |
| 0x65..0x73 | arrays | tag 0x12E: `u32 count`, `count × elem` | `10013880` (×4), `10013730` (×1), `100136a0` (×2), `10013980`/`10013a10` (×8), `10013b20` (×12), `10013c30` (×16) |
| 0xC9..0xD1 | ranged scalars | tags 400/401: value, 402: u32 | `10014560`.. `10014ca0` |
| 0x130 | Pointer | see below | `1000c6b0` |
| 0x131 | Pointer (alt) | importer returns 1 without reading (`10013da0`); never in retail | |
| 0x259 | Pointer array | see below | `1000c8a0` |

Array element sizes: 0x65 bool 4, 0x66 char 1, 0x67 short 2, 0x68 int 4, 0x69 byte 1, 0x6A word 2,
0x6B dword 4, 0x6C float 4, 0x6D double 8, 0x6E vec2 8, 0x6F vec3 12, 0x70 vec4 16, 0x72 vec3i 12,
0x73 vec4i 16. Range types: 0xC9/0xCC/0xCF int/dword 4, 0xCA char 1, 0xCB short 2, 0xCD byte 1,
0xCE word 2, 0xD0 float 4, 0xD1 double 8. Retail files use types 1, 4, 7, 8, 9, 11, 12, 16, 17, 0x66,
0x69, 0x6B, 0x6E, 0x6F, 0x70, 0x72, 0x130, 0x259 only. The exporter remaps internal types 0x191.. to these
values in `Field::exportFieldType` (`1000d4b0`).

### Pointer (0x130, `1000c6b0`)

| tag | payload | meaning |
|---|---|---|
| 500 | u32 | mode (retail 1) |
| 501 | u32 | target class ID |
| 502 | u32 | target chunk ID |
| 503 | none | resolve: look up chunk 502, `importNOW` it if not yet imported |

A null pointer is `500,1` then the end tag 0.

### Pointer array (0x259, `1000c8a0`)

| tag | payload | meaning |
|---|---|---|
| 500 | u32 | mode |
| 501 | u32 | element class ID |
| 502 | u32 count | number of elements |
| 503 | u32 unique | number of distinct targets (asserted non-zero) |
| 504 | u32[count] | per element: index into the unique lists (`ptrIndexMap`) |
| 505 | u32[unique] | class ID per unique target, 0 = null (`classIDMap`) |
| 506 | u32[unique] | chunk ID per unique target (`instanceIDMap`) |
| 507 | none | resolve all |

Element *i* → chunk `instanceIDMap[ptrIndexMap[i]]`. An empty array is just `500,1`.

### Animation (`cpPBAnimation::importPBAnimationData` 10015510)

```
u32    0xBABEBABE   (assert "check == 0xbabebabe")
f64    length       animation length in key-time units (cars 100, smoke 30, start flares 25, HUD countdown 60)
i32    keyCount
keyCount × { f64 time; ParamBlock overrides }   (cpPBAnimKey::importPBAnimKey 10018c70)
```

Key param blocks contain a subset of the object's fields. Evaluation is per-component **linear**
interpolation between neighbouring keys (`cpPBAnimation::interpolateVector3` `10017d70`; per-type variants
`100159a0..10017e60`, `interpolateKeys` `10018520`). Rotation columns are lerped component-wise, not slerped.

## Classes (`srRegistry::registerClass` in Cine3D / Cineplay)

| class ID | class | retail count | notes |
|---|---|---|---|
| 0x20000 | srLight | 5 | start-flare light (`GLOBAL_FLARELIGHT`) |
| 0x20001 | cpFog | 0 | |
| 0x20002 | cpModelInstance | 105 | node that draws a mesh |
| 0x20003 | cpHierController | 85 | root, one per file |
| 0x20004 | cpNode | 225 | dummy / attach point |
| 0x20005 | cpCamera | 0 | fields 0x1701 Near Clip Range .. 0x170C Projection Type (LVL files) |
| 0x20006 | cpScene | 0 | |
| 0x20100 | cpMeshModel | 296 | geometry |
| 0x20200 | cpMaterial | 158 | |
| 0x20300 | cpTextureFile | 159 | name only |
| 0x50021 | cpDetailEntity | 7 | Cineplay entity binding a mesh to a node (smoke, splash, countdown, tach) |

### Node fields (all node classes; IDs 0x1001–0x1006)

| ID | name | type | meaning |
|---|---|---|---|
| 0x1001 | Location | vec3 | translation |
| 0x1002–0x1004 | RotColumn0..2 (some keys name them Rotation1..3) | vec3 | rotation matrix columns |
| 0x1005 | Parent | pointer | parent node chunk (null for the root) |
| 0x1006 | ParentID | dword | parent chunk ID (0xFFFFFFFF for the root) |

Local matrix = columns `[RotColumn0 RotColumn1 RotColumn2 Location]` (column vectors); world = parent world ×
local. `cpHierController` adds FogColor (0x1601) and BackgroundColor (0x1602) vec3.

`cpModelInstance` adds: AlignAngle 0x1501 double, AlignAxis 0x1502 vec3, Alignment 0x1503 bool (billboard;
set on spark/smoke/fireball FX and the brake light), Model 0x1504 → cpMeshModel, LocalLocation 0x1505 and
LocalRotCol0..2 0x1506–0x1508 (mesh offset; identity in every retail file, so its composition order is
UNVERIFIED — implemented as world × local-offset), ExclusionMask 0x1509 dword.

`srLight` adds 0x1101–0x1115: Ambient/Diffuse/Specular/Attenuation/SpotDirection vec3, AttenuationModel dword,
Far/NearAttenuationStart/End double, Intensity/SafeRange/SpotAngle/SpotExponent float, Spot/Directional/
ViewCull/NearAttenuation/FarAttenuation-Enabled bool, ExclusionMask dword. Light keys repeat every light field;
Intensity varies over time (0 ↔ 0.3 in the start flares) and Diffuse carries the flare colour. The typed model
(`Node::light`) holds the rest values; animated light fields are read from `Chunk::keys`.

`cpDetailEntity` (0x5001–0x5027 entity/trigger fields: EntityName string, SpawnState/OnControl/TriggerType/
TriggerFilter/TriggerToggle/DetailLevel enum, delays/health doubles, Targets pointer array, Node pointer, Script
char array, ListenVars/SendVars byte arrays, Zone pointer, ...) plus 0x6501 MeshModel pointer, 0x6502
DetailAligned bool, 0x6503 AlignmentAxis vec3, 0x6504 AlignmentAngle double. The parser maps `Node` → parent
and `MeshModel` → mesh; it has no transform of its own.

### cpMeshModel (0x20100; field setup `cpMeshModel::addClassParameters` Cine3D `10011190`, read-back
`refreshPBlock` `100106a0`)

| ID | name | type | meaning |
|---|---|---|---|
| 0x1201 | PolygonCount | int | triangles |
| 0x1202 / 0x1203 | ActivePolygonCount / ActivePolygonTable | int / dword[] | retail: count = PolygonCount, table empty |
| 0x1204–0x120B | MaterialPass{1..4}{Front,Back} | pointer → cpMaterial | per-mesh material |
| 0x120C | PassCount | int | retail always 1 |
| 0x120E–0x1211 | PolyShaderPass1..4 | dword[] | per-polygon srShader override (10 retail meshes) |
| 0x1212–0x1219 | PolyTexturePass{p}Stage{s} | pointer array → cpTextureFile | per-polygon texture |
| 0x121A–0x121D | PolyUVIndexPass1..4 | vec3i[] | per-triangle indices into the pass UV array |
| 0x121E | PolyVertex | vec3i[] | per-triangle vertex indices |
| 0x121F–0x1222 | ShaderPass1..4 | dword | srShader state (below) |
| 0x1223 | SortBias | float | |
| 0x1224–0x122B | TexturePass{p}Stage{s} | pointer → cpTextureFile | per-mesh texture |
| 0x122C / 0x122D | UVCount / VertexCount | int | |
| 0x122E–0x1231 | VertexDIGPass1..4 | vec3[VertexCount] | per-vertex RGB intensity ("diffuse … gradient"; ~0.996 grey on cars) |
| 0x1232–0x1235 | VertexDCGPass1..4 | vec4[] | per-vertex RGBA colour; empty in retail |
| 0x1236 | VertexLoc | vec3[VertexCount] | positions (mesh space) |
| 0x1237–0x123E | VertexMaterialPass{p}{Front,Back} | pointer array → cpMaterial | per-vertex material |
| 0x1240 | VertexShadeIndex | dword[VertexCount] | vertices with equal value share one normal (smoothing groups); identity in 166 meshes |
| 0x1241–0x1244 | VertexSCGPass1..4 | vec4[] | specular colour; empty in retail |
| 0x1245–0x124C | VertexTexCoordsPass{p}Stage{s} | vec2[UVCount] | UVs, D3D convention (v down, image row 0 = v 0) |
| 0x124D–0x1253 | FrontFacesEnabled, BackFacesEnabled, UseFrontMaterialForBackFacesEnabled, UseFrontAsTwoSided, DisableBoundingBoxEnabled, DisableBoundingSphereEnabled, SortEnabled | bool | 72 meshes sort; no retail mesh is two-sided |
| 0x1254–0x1256 | SampleStartFrame / EndFrame / FrameStep | dword | retail 0xFFFFFFFF |
| 0x1257–0x125A | LODMODEL0..3 | pointer → cpMeshModel | lower-detail meshes (cars: 4 LODs, e.g. CARA 3610 → 2696/1794/867/349 tris) |
| 0x125B | CLIPFAROVERRIDE | double | retail −1 |

**No normals are stored.** The parser computes area-weighted smooth normals per `VertexShadeIndex` group.
Retail data uses pass 1 / stage 1 only. Texture per polygon comes from `PolyTexturePass1Stage1` when present,
else `TexturePass1Stage1`; material per vertex from `VertexMaterialPass1Front` when present, else
`MaterialPass1Front`. Mesh keys (35 meshes: smoke, flares, HUD countdown, ...) override `VertexLoc` (vertex
animation) and `VertexTexCoordsPass1Stage1` with arrays of the base sizes.

### srShader state word (`operator<<(ostream&, srShader const&)` dx.dll `1005fc90`)

| bits | field | values |
|---|---|---|
| 0–2 | depth func | NEVER, LESS, EQUAL, LEQUAL, GREATER, NOTEQUAL, GEQUAL, ALWAYS |
| 3 | depth write | |
| 4 | colour write | |
| 5–7 | dst blend | ZERO, ONE, SRC_COLOR, ONE_MINUS_SRC_COLOR, SRC_ALPHA, ONE_MINUS_SRC_ALPHA |
| 8–9 | fog | DISABLE, ENABLE, SCALE_FRAGMENT, WHITE |
| 10–11 | gradient (vertex colour) | DISABLE, MODULATE, ADD |
| 12 | secondary gradient | |
| 13–14 | src blend | ZERO, ONE, SRC_ALPHA, ONE_MINUS_SRC_ALPHA |
| 15 | texturing | |
| 16–19 / 20–22 | detail colour / alpha op | DISABLE, DETAIL, SCALE, INVSCALE, ADD, SUB, SUBR, BLEND, DETAILBLEND |
| 23 | alpha test | |
| 24 | dither | |
| 25–28 / 29–31 | second detail colour / alpha op | as above |

Retail values: `0x0100A51B` (214 meshes: LEQUAL+write, opaque ONE/ZERO, fog, modulate, textured),
`0x0000C4B3` (36: alpha blend SRC_ALPHA/1−SRC_ALPHA, no depth write), `0x0000C433` (30: additive SRC_ALPHA/ONE),
`0x0100251B`, `0x0100C5BB`, `0x0100C423`, `0x0080C5B3`, `0x0080C533` (alpha test).

### cpMaterial (0x20200, IDs 0x1301–0x130E)

Ambient/Diffuse/Emissive/Specular vec4, Opacity/Shininess/Translucency double, bools "Depth Cue Enabled",
"Depth Cue to Alpha Enabled", "Specular to Diffuse Enabled", "Diffuse to Specular Enabled",
"Specular and Diffuse Enabled", EnvironmentMappingOn. Car materials have diffuse ≈ 0.196: they are lighting
terms, not a texture tint (textured previews look correct without multiplying them in). Keys animate Diffuse and
Opacity (fades). EnvironmentMappingOn is 0 in every retail material: chrome uses the baked `CHROMEEFFECT_01.JPG`
texture.

### cpTextureFile (0x20300)

Name only; the runtime path is `images\<name>` (`bw_images\<name>` when `gUseBlackWhite`) — strings Cine3D
`10030e08`/`10030e10`. Car bodies reference `CANDYCOAT_<CAR>_BODY00.TGA`, which is not in resource.rod but in the
loose `Candycoats/` install folder; paint jobs are `Paint_Shop/<CAR>_01/CandyCoat_car?_BodyNN.tga` (same UV
layout, verified visually). HotRod.exe builds `images\CandyCoat_...` names (string `0048a19c`) — the exact
override mechanism is UNKNOWN (later wave). Texture names absent from the install: `065.TGA` (LETTER.CMX;
exists as `menu/Font/HotRod01/065.tga`) and `HUD_LABEL_{LAP,POSITION,TIME}.TGA` (HUD_RACE.CMX).

## Coordinate system

Left-handed (Direct3D): +X right, +Y up, +Z forward; triangles as stored. Evidence: tyre nodes `*_LEFT` sit at
−X with the front tyres at +Z; the licence plate and HUD_Cluster textures read correctly only when viewed from −Z
with a left-handed projection. A right-handed renderer must mirror one axis (cmxdump preview uses
`scale(1,1,-1)`). Scale: car bodies are ~0.6 units wide, ~1.8 long (unit ≈ 1 m / ~2.7 — UNVERIFIED).

## Game usage (HotRod.exe)

Car assembly (`cpAiVehicle::assemble` (0x401370), `cpJeep::init` (0x4293d0), `cpJeep::attachShadow` (0x42a3c0)): loads `Car_BrakeLight_01.cmx` at nodes
`BRAKELIGHT_01/02`, `Car_DiskBrake_01.CMX` at the four `TIRE_{FRONT,BACK}_{LEFT,RIGHT}`, `FX_TAILPIPEFLAME_01.CMX`
at `BOOST_NODE_01/02`, `Car_LicensePlate_01.CMX` at `LICENSEPLATE_01`, `Car_Shadow.CMX`. Wheels are separate files
(`hub_01/02`, `race_01..04`, `Stock_B`, `ww`, each `_L`/`_R`) placed at the tyre nodes. Each car file also has an
`ACCESSORIES<car>` node (spelling varies: `ACESSORIESCARB`, `ACCESORIES`). HUD files are loaded by
`Hud_LoadCmxModels` (0x4135f0), `LETTER.CMX` by `cpFont3D::loadLetterCmx` (0x414650).

## Verification

- `cmxdump --all _orig/rod/cmx`: 85/85, 0 unknown tags. Classes: 5 srLight, 105 cpModelInstance,
  85 cpHierController, 225 cpNode, 296 cpMeshModel, 158 cpMaterial, 159 cpTextureFile, 7 cpDetailEntity.
- `hr_unit_tests --gtest_filter=FormatsCmx*`: synthetic round trip, truncation/corruption robustness, and every
  retail file (indices in range, finite transforms/positions/UVs/normals, textures resolvable via Vfs).
- ASan+UBSan: 85 files × 200 random corruptions/truncations each, no findings.
- Offline renders (`cmxdump --render`, gitignored `analysis/cmx_preview/`): CARA_01 with hub/race wheels at the
  tyre nodes, painted with `CandyCoat_carA_Body01.tga`; CARK_01 with whitewalls and flame paint; ALIEN, SHEBEAST,
  repto, HUD_Cluster, start flare, licence plate.

## UNKNOWN / open

- Key time unit (frames at 30 Hz is likely for 3ds Max exports; the caller that converts game time was not traced).
- Composition order of cpModelInstance LocalLocation/LocalRotCol (always identity in retail).
- Exact semantics of VertexDIG vs material lighting in the D3D path (how Diffuse/Ambient/Emissive combine with
  the per-vertex intensity); the dx.dll vertex pipe (`srVertexPipe`) was not traced.
- Alignment/billboard math for AlignAxis/AlignAngle.
- LOD switch distances (not in CMX; probably engine/config side).
- Field tag1 values (0x20202020 / 7) and header dwords {0x100, 0x012A0209}: ignored by the loader.
- Where node `LICENSEPLATE_01` lives (not a node in any retail car CMX).
