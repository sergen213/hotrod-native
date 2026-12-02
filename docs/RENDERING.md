# Rendering specification (both backends)

`src/render/renderer.h` is the contract. This document fixes everything the header leaves open so the
OpenGL (`src/render_gl`) and Vulkan (`src/render_vk`) backends produce the same image
(`tools/rendercompare`, PSNR >= 35 dB on `src/render/test_scene.cpp`).

## Shared code (single source of truth)

| File | Used for |
|---|---|
| `src/render/shaders/scene.{vert,frag}` | all `draw()` items |
| `src/render/shaders/shadow.{vert,frag}` | sun shadow-map depth pass |
| `src/render/shaders/sprite.{vert,frag}` | canvas sprites |
| `src/render/shader_interface.{h,cpp}` | `FrameUBO`/`DrawUBO`/`SpritePC` C++ layouts and their fill functions, shadow frustum (`sunLightViewProj`), caster rule, `drawOrder` |
| `src/render/canvas.{h,cpp}` | `fitCanvas`, sprite vertex generation (`appendSpriteQuad`), `packColor`, CPU mip chains (`buildMipChain`) |
| `src/render/test_scene.{h,cpp}` | reference scene |

Shaders are GLSL 450 core, no `#include`, no extensions. OpenGL compiles them at runtime (embedded as
strings); Vulkan compiles them with `glslc --target-env=vulkan1.3`, which predefines `VULKAN`.
Everything backend-specific is behind `#ifdef VULKAN`:
- `BIND(set, binding, glBinding)` resolves to `set=,binding=` (Vulkan) or `binding=` (GL).
- Vertex shaders emit GL clip space; under `VULKAN` they apply `y = -y; z = (z + w) / 2`. Vulkan therefore
  uses a positive-height viewport and `VK_FRONT_FACE_COUNTER_CLOCKWISE` (the y negate plus Vulkan's
  y-down framebuffer reproduce GL's on-screen orientation, so winding is unchanged).
- The shadow lookup flips `v` under `VULKAN` because the shadow pass was rasterised with that y flip.

### Bindings

| Resource | Vulkan set/binding | GL binding / unit |
|---|---|---|
| `FrameUBO` (std140, per scene pass) | 0/0 | UBO 0 |
| shadow map `sampler2DShadow` | 0/1 | unit 3 |
| `DrawUBO` (std140, per draw; dynamic offset in Vulkan) | 1/0 | UBO 1 |
| base texture (`baseTex`, sprites: `tex`) | 1/1 | unit 0 |
| second texture | 1/2 | unit 1 |
| env texture | 1/3 | unit 2 |
| `SpritePC` (vec4 target) | push constant | UBO 2 |

Vertex input locations: 0 position (vec3 f32), 1 normal (vec3), 2 uv0 (vec2), 3 uv1 (vec2),
4 colour (RGBA8 UNORM). Stride = `sizeof(hr::render::Vertex)` = 44, offsets 0/12/24/32/40.
Sprite vertices (`SpriteVertex`, stride 20): 0 pos (vec2 window pixels), 1 uv (vec2), 2 colour (RGBA8 UNORM).

UBO field meanings are commented in `scene.vert`. Fill rules:
- `normalMat = transpose(inverse(model))` (as mat4). `sunDir` normalised. `sunColor.w = 1` iff the
  shadow map was rendered this pass. `fogParams.z = 1` iff `fogEnd > fogStart`. `counts.x = min(points, 8)`
  (first 8 lights). `shadowParams = (1/2048, 0.0015, 0.004, 0)`.
- `flags0 = (blend == AlphaTest, lit, fog, int(blend))`, `flags1 = (secondTexture != 0, decalBlend,
  envTexture != 0, lit)`, `params = (envAmount, alphaRef, envMapping == ReflectionLerp, 0)`, `specular = (specularColor, specularPower)`,
  `params2 = (mipBias, minMipLevel, int(mipFilter), vertexColorLit)`.
- Missing textures bind a 1x1 white RGBA texture (`baseTexture == 0` => white).

## Colour space

No sRGB anywhere: textures, render targets and swapchain/default framebuffer are UNORM; shader math works
directly on the stored 0..1 values (like D3D8 fixed function). Clear colour is written as given.

## Textures

- Upload order: rows top first; texture coordinate `v = 0` samples the top row (both APIs, no flip).
- Mips: when `generateMips`, upload level 0 plus `buildMipChain()` levels (CPU 2x2 box filter). No GPU mip
  generation. Without `generateMips` the texture has one level.
- `Nearest`: min/mag nearest, no mip sampling. `Linear`: min/mag linear, base level only.
  `Trilinear`: linear/linear/mip-linear, anisotropy `min(InitOptions::anisotropy, device max)`; if the texture
  has one level it behaves like `Linear`.
- `Repeat`/`Clamp`(to edge)/`Mirror`(ed repeat). LOD bias 0.

## Scene shading (`scene.frag`)

```
tex  = sample(base, uv0) * material.color;  base = tex * vertexColour
sample(t, uv): mipFilter Linear: texture(t, uv)   (the sampler's own filtering)
               Point: textureLod(t, uv, max(floor(textureQueryLod(t, uv).y + mipBias + 0.5), minMipLevel))
               None:  textureLod(t, uv, minMipLevel)        (D3D8 MIPFILTER POINT/NONE, MIPMAPLODBIAS, MAXMIPLEVEL)
if second:  decalBlend ? base.rgb = mix(base.rgb, s.rgb, s.a) : (base *= s, tex *= s)  (s = sample(second, uv1))
if AlphaTest and base.a < alphaRef: discard
N = normalize(normalMat * n), flipped when !gl_FrontFacing;  V = normalize(cameraPos - worldPos)
if lit:
    L = -sunDir; ndl = dot(N, L); diffuse = ambient; spec = 0
    if ndl > 0: sh = shadow(); diffuse += sunColor*ndl*sh; spec += sunColor*pow(max(dot(N, normalize(L+V)),0), p)*sh
    for each point (pos, colour, range):  d = pos - worldPos, Lp = d/|d|, att = clamp(1 - |d|/range, 0, 1)^2
        if dot(N,Lp) > 0: diffuse += colour*att*dot(N,Lp); spec += colour*att*pow(max(dot(N, normalize(Lp+V)),0), p)
    vertexColorLit: rgb = tex.rgb * min(vertexColour * (1 + diffuse - ambient), 1)   (D3D EMISSIVE/DIFFUSE = COLOR1, AMBIENT 0)
    else:           rgb = base.rgb * min(diffuse, 1)
    rgb += specularColor * spec                                          (p = max(specularPower, 1))
else rgb = base.rgb
if env:  R = mat3(view) * reflect(-V, N); m = 2*sqrt(Rx^2 + Ry^2 + (Rz+1)^2)
         SphereAdd:      rgb += textureLod(env, (Rx/m + 0.5, 0.5 - Ry/m), 0).rgb * envAmount   (sphere map, additive)
         ReflectionLerp: rgb = mix(rgb, textureLod(env, vEnvUv, 0).rgb, envAmount)
                         (D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR + D3DTOP_BLENDFACTORALPHA as used by the
                          original car paint/chrome; vEnvUv = (mat3(view) * reflect(normalize(worldPos - cameraPos),
                          normalize(normalMat * n))).xy computed PER VERTEX in scene.vert like D3D; xy is the same in
                          D3D's left-handed camera space)
if material.fog and fogEnd > fogStart:
    f = clamp((fogEnd - viewDepth) / (fogEnd - fogStart), 0, 1)            (viewDepth = -viewSpace.z)
    Additive: rgb *= f;  Modulate: rgb = mix(1, rgb, f);  otherwise rgb = mix(fogColor, rgb, f)
out = (rgb, base.a)   (target clamps to 0..1)
```
`lit` also controls shadow reception. Unlit draws ignore `points`, `sun`, `ambient`.

## Blend / depth / cull state

| BlendMode | colour blend (rgb and alpha use the same factors) | depth write |
|---|---|---|
| Opaque | off | `depthWrite` |
| AlphaTest | off (shader discard) | `depthWrite` |
| AlphaBlend | `SRC_ALPHA, ONE_MINUS_SRC_ALPHA` | never |
| Additive | `SRC_ALPHA, ONE` | never |
| Modulate | `DST_COLOR, ZERO` | never |

Depth test `LESS_OR_EQUAL` when `depthTest`, else always. Depth buffer cleared to 1.0, D24S8 or D32F.
Cull Back/Front/None, front faces CCW in GL clip space. Lines use width 1, no smoothing. MSAA off unless
`msaaSamples > 1`.

## Draw ordering

`draw()` only queues. A scene pass's queue is flushed when `setScene`, `setViewport`, `setCanvas` or
`endFrame` is called:
1. Shadow pass (if `shadows`, sun colour non-zero and the pass has casters), see below.
2. Opaque + AlphaTest items in submission order.
3. Modulate items in submission order.
4. AlphaBlend + Additive items together, stable-sorted by `sortDepth` descending (`sortDepth` is the
   positive view distance; farthest first).

`setViewport(rect)` (window pixels, top-left origin) sets viewport+scissor for following scene passes and
clears the depth buffer inside the rect (colour is kept). `beginFrame` clears colour+depth of the whole
window and sets the viewport to the whole window.

## Sun shadows

One 2048x2048 depth map (D32F) per scene pass, re-rendered at each flush that needs it.
- `r = shadowRadius`, `c = shadowCenter`, `d = normalize(sun.direction)`;
  `up = |d.y| > 0.99 ? (0,0,1) : (0,1,0)`;
  `lightView = lookAt(c - d*2r, c, up)`, `lightProj = ortho(-r, r, -r, r, 0, 4r)` (GL-style glm),
  `lightViewProj = lightProj * lightView`.
- Casters: Opaque and AlphaTest items with `depthWrite` (AlphaTest discards with its alphaRef in
  `shadow.frag`). No culling, no polygon offset; viewport = whole map; cleared to 1.0.
- Lookup: 3x3 taps of a comparison sampler (`LESS_OR_EQUAL`, linear filter, clamp to edge) at
  1-texel offsets, averaged; reference depth `p.z - (0.0015 + 0.004*(1 - clamp(dot(N,L),0,1)))`;
  points outside the map are lit.

## Sprites / canvas

`setCanvas(canvasSize, windowRect)` flushes the scene pass and starts a sprite pass. Sprites are drawn in
submission order (consecutive sprites with equal texture+blend may be batched), no depth test or write, no
culling, scissor = `windowRect`, viewport = whole window. Vertices come from `appendSpriteQuad` (window pixels);
the shader maps pixel `(x, y)` to NDC `(2x/W - 1, 1 - 2y/H)`. Colour = `tex(uv) * colour`; blend factors per
`Sprite::blend` as in the table; AlphaTest discards `a < 0.5`. `fitCanvas(canvas, w, h)` gives the standard
centred aspect-correct rect (pillarbox/letterbox).

## Frame, readback, stats

- Both backends render into an offscreen RGBA8 colour target of window size and copy it to the window at
  `endFrame`. `readback` returns that target from the last `endFrame`: RGBA8, top row first, alpha forced to 255.
- Hidden windows on Wayland never receive frame callbacks: tools/tests create renderers with `vsync = false`.
- `FrameStats`: `drawCalls` counts API draw calls incl. shadow and sprite batches; `triangles` counts
  triangles submitted incl. the shadow pass (strips n-2, lines 0); `gpuMs` is the GPU time of the most recent completed frame from
  timestamp/timer queries (-1 until available).

## Scene layer (`src/scene`, hr_scene)

- **Handedness:** Cine data is left-handed D3D (+Z forward). Render space = Cine with Z negated (`scene/space.h`:
  `toRender(v)`, `toRender(M) = S·M·S`, S = diag(1,1,-1)); triangle winding is reversed once at mesh upload
  (`Model`). Nothing else converts. A converted Cine camera node is used directly as the GL camera world (looks -Z).
- **Car paint (dx.dll renderMeshModel / cpD3D8 extCommand):** `CANDYCOAT_*` textures = paint colour (vertexColor
  TFACTOR) blended by texture alpha, decal/override texture on top, level env map (`cfg/Specularity.ini` col 5)
  lerped by gloss (`envFactor` alpha 0/0x10/0x30/0x60) with `EnvMapping::ReflectionLerp`, plus an additive lit
  specular pass (Specularity colour/power). `CHROMEEFFECT_*` = reflection-mapped chrome. Everything else is
  unlit texture × baked vertex colour.
- **D3D state per mesh (race/garage apitrace, docs/re/reference-harness.md 7.3):** meshes WITH vertex colours
  are pre-lit (lights off, colour = vertex colour); `cpDetailEntity` meshes are pre-lit + lights
  (`vertexColorLit`) and use MIPFILTER NONE; meshes WITHOUT vertex colours are lit (level `ambients.ini` +
  lights, material white). Every 3D draw: alpha test ALPHAREF 1 GREATEREQUAL (`AlphaTest`, alphaRef 0.5/255),
  MIPFILTER POINT, MIPMAPLODBIAS -2, MAXMIPLEVEL 1 at Texture Detail Low. Fog end = level fog end * 3.5
  (srFog::process). Extra directional lights become far point lights. Garage car (no level): AMBIENT white,
  lights off, env map `IMAGES\CANDYCOAT_01.TGA`, FOV 45 deg. Sky pass FOV = main FOV widened by 1.920982/1.569685.
- **Time:** key times are frames at 30 Hz (`kKeyFramesPerSecond`); particles age in frames.
- **Sky:** the track's skybox node is drawn in its own pass (clip 0.05..10000, no fog) before the level pass.
- Tools: `viewer` (`tools/viewer`), self-test op `scene_view` (`tests/selftest/scene_car_*.json`).
