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
  (first 8 lights), `counts.y = min(spots, 16)`. `shadowParams = (1/2048, 1/(4r), 2r/2048, 0)` (map texel, world →
  map depth, one texel in world units). `tint = (SceneParams::tint, shadowStrength)`.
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
  `Trilinear`: linear/linear/mip-linear, anisotropy `min(InitOptions::anisotropy, device max)` (default 1 = off,
  like the original D3D8 game; `settings.json` `renderer.anisotropy` is a port enhancement); if the texture
  has one level it behaves like `Linear`. Anisotropy applies only to scene draws with `Material::anisotropic`
  (default true): sprites/canvas never use it, and the race HUD (`scene::DrawContext::anisotropic = false`) neither.
  GL keeps an isotropic sampler object per filter/wrap and binds it for such draws; Vulkan keeps a second
  (`isoSampler`) per texture and keys the set-1 descriptor cache on the flag.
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
    if ndl > 0: sh = tint.w > 0 ? 1 : shadow(); diffuse += sunColor*ndl*sh; spec += sunColor*pow(max(dot(N, normalize(L+V)),0), p)*sh
    for each point (pos, colour, range):  d = pos - worldPos, Lp = d/|d|, att = clamp(1 - |d|/range, 0, 1)^2
        if dot(N,Lp) > 0: diffuse += colour*att*dot(N,Lp); spec += colour*att*pow(max(dot(N, normalize(Lp+V)),0), p)
    vertexColorLit: rgb = tex.rgb * min(vertexColour * (1 + diffuse - ambient), 1)   (D3D EMISSIVE/DIFFUSE = COLOR1, AMBIENT 0)
    else:           rgb = base.rgb * min(diffuse, 1)
    rgb += specularColor * spec                                          (p = max(specularPower, 1))
else rgb = base.rgb
not Additive/Modulate (port time of day / sun shadows / headlights; all no-ops with the defaults):
    if !lit or vertexColorLit: rgb *= tint.rgb
    if receives shadows and tint.w > 0: rgb *= 1 - tint.w * (1 - shadow())     (lit level meshes saturate under the sun)
    if receives shadows: rgb += base.rgb * sum(spots)                          (cone, quadratic range falloff)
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
`lit` (or being a shadow caster) also controls shadow reception (`flags1.w`). Unlit draws ignore `points`, `sun`, `ambient`.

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
  `lightView = lookAt(c - d*2r, c, up)` with its x/y translation snapped to whole texels (no shimmer while the
  centre moves), `lightProj = ortho(-r, r, -r, r, 0, 4r)` (GL-style glm), `lightViewProj = lightProj * lightView`.
- Casters: Opaque and AlphaTest items with `depthWrite` (AlphaTest discards with its alphaRef in
  `shadow.frag`). No culling, no polygon offset; viewport = whole map; cleared to 1.0.
- Lookup at `worldPos + N * texel` (normal offset, `texel` = one map texel in world units): 4x4 taps of a
  comparison sampler (`LESS_OR_EQUAL`, linear filter, clamp to edge) at half-texel offsets -1.5..1.5, averaged;
  reference depth `p.z - texel * (1 + 2.5 * tan(angle to L, ≤ 6)) / 4r` (covers the receiver's depth change across
  the filter at grazing sun); fades to lit over the outer 10 % of the map; points outside the map are lit.
- The port's sun shadows (`renderer.shadows = "sun"`, `LevelScene::sceneParams`): r = 32 around the point 0.6r in
  front of the camera, the sun aimed from where the level places its light node (TRACK_TEST_00: 19° up, behind the
  start; the original lighting keeps the light's own axis), `shadowStrength` = 0.6 x sun luminance (0 after
  sunset). The Car_Shadow blobs stay as the cars' contact shadows (an overhead sun, e.g. TRACK_01, puts the car's
  map shadow under its body).

## Time of day, car lights and street lamps (port)

`renderer.timeOfDay`: `day` = the original. `dusk` = 17.7 h, `night` = 0 h, `cycle` starts at 16.5 h and runs a day in
12 minutes of racing. Sun elevation `65° sin((h-6)/24 · 2π)`, compass direction turning 7.5°/h; a key table by
elevation (`kDayKeys`, level_scene.cpp) gives the tint of pre-lit colours, ambient, point lights, fog and the sky and
the sun colour scale. Night (`LevelScene::nightAmount() > 0.25`, fading in to 0.6), all as spots (`SpotLight`, up to
16 per pass, lighting every shadow receiver) plus additive camera-facing glow billboards:
- Headlights: one spot per side (colour (1, .93, .78) x 1.6, range 18, cone cos 0.978/0.906, aimed 7° down) at the
  lens centres of that side, a glow on every lens. Retail bodies have no headlight nodes; `kHeadlamps` (race/view.cpp)
  holds the lens centres measured on each body mesh (front-facing, unpainted, bright lens triangles; CARC/CARD/CARH by
  eye). Cars missing from the table use their brake-light nodes mirrored to the nose.
- Tail lights: red glows at BRAKELIGHT_01/02 (the brake-light billboards still flash when braking) and one dim red
  spot onto the road behind (range 2.5).
- Street lamps: heads of the posts named STREETLIGHT, LAMPPOST, LIGHTPOST, LAMP_PARKINGLOT, LIGHT_BANNER_LAMP (top
  0.35 of the mesh, split 0.6 apart): sodium glows on all, downward spots (range 12, cone cos 0.6/0.15) on the nearest
  ones that fit the 16 spots, fading out towards the first lamp left out. TRACK_01 41 heads, TRACK_03 48, TRACK_04
  12, TRACK_02 4 (banner lamps); Country Road has none.

Evidence: `tests/selftest/race_lighting.json` (both backends: Country Road blob/day, sun, dusk, night; TRACK_03 night).

## Sprites / canvas

`setCanvas(canvasSize, windowRect)` flushes the scene pass and starts a sprite pass. Sprites are drawn in
submission order (consecutive sprites with equal texture+blend may be batched), no depth test or write, no
culling, scissor = `windowRect`, viewport = whole window. Vertices come from `appendSpriteQuad` (window pixels);
the shader maps pixel `(x, y)` to NDC `(2x/W - 1, 1 - 2y/H)`. Colour = `tex(uv) * colour`; blend factors per
`Sprite::blend` as in the table; AlphaTest discards `a < 0.5`. `fitCanvas(canvas, w, h)` gives the standard
centred aspect-correct rect (pillarbox/letterbox).

## Display: aspect ratio, window modes, live settings (verified, tests/selftest/display_*.json, ui_video_live.json)

The original only offered 4:3 modes (800x600, 1024x768; screens/display.md). Port policy for every other size:
- **Menus / 2D**: the 800x600 canvas is fitted with `fitCanvas` (uniform scale, centred, black pillar/letterbox
  bars). Mouse coordinates use the same fit in logical window units, so they stay exact on HiDPI.
- **3D (race, sky, garage/paint-shop turntable)**: **Hor+** — the original vertical FOV is kept (race 55°,
  sky 65°, garage 45°) and `aspect = viewport w/h`; wider windows show more to the sides, never a stretched or
  cropped image. The race view fills the whole window; the garage/paint-shop car viewport is the canvas rect
  scaled with the menu, so it is always 4:3 and pillarboxed with the art.
- **Race HUD**: drawn in the centred 4:3 rect (`fit4x3`, race_mode.cpp) with its original 60° 4:3 projection.
- Evidence: `display_aspect_menu` (both backends), `display_aspect_race` (both), `display_aspect_garage_{gl,vk}`
  resize one live window through 800x600, 1024x768, 960x720/1280x720, 1440x1080/1920x1080/2560x1080/3840x1080,
  1920x1440/2560x1440/3440x1440, 1400x1050/1680x1050 and 1024x1280: outside the canvas rect is black, the art
  touches every edge of it, and the centre crop of every wide frame equals the 4:3 frame of the same height
  (menus/paint-shop/race incl. HUD: rmse <= 0.04; garage with its rotating car masked). The race frame of a 4:3
  window is therefore exactly the central part of the wide one (same vertical FOV, same HUD placement).
- **HiDPI**: windows are `SDL_WINDOW_HIGH_PIXEL_DENSITY`; rendering uses pixel size, input logical size
  (verified at compositor scale 2: 1024x768 logical = 2048x1536 px, mouse lands on the same canvas point).
- **Window modes**: `platform::Window::setMode` switches windowed/borderless/fullscreen live (renderers follow the
  window pixel size at the next `beginFrame`; Vulkan rebuilds the swapchain on size change / OUT_OF_DATE /
  SUBOPTIMAL).
- **Live settings** (Options > Video, `app::Session::apply`): screens change settings mid-frame through
  `Services::applyVideo`, which only marks them pending; the game loop applies them before the next frame with the
  least work: window mode/size via `setMode`, VSync via `setVsync`, mouse confinement via `SDL_SetWindowMouseGrab`
  (live on the open window); MSAA, anisotropy, menu scaling and validation by a new backend of the same kind on the
  same window; a backend or display change by a new window + backend (`app::restartSession`, also used at start-up
  failure fallback and device loss). Texture detail, fog distance and HUD layout reach a running race through
  `RaceMode::applySettings`.
- **Backend swap without losing state**: the game only ever sees `render::SwappableRenderer` (session.h). It records
  every texture (desc + RGBA) and mesh (vertices/indices, kept current through `updateTexture`/`updateMesh`) and
  translates its own stable handles to the backend's in `draw`/`sprite`. `bind(newBackend)` destroys the old
  backend's objects, then re-creates every live one in the new backend, so menus, the paused race (level, cars,
  HUD, particles, skid marks) and its replay keep their handles and state. Cost: a CPU copy of the uploaded data
  (reported by `display_apply`, e.g. a paused race ≈ the level's textures). `ui_video_live` (both backends via the
  real screens, validation on): mid-race pause → Options → Video → OpenGL→Vulkan→OpenGL→Vulkan, resolution,
  fullscreen/windowed, VSync, MSAA 4x, then 10 more live GL↔VK swaps (RSS +2.8 MB, 0 validation messages), resume:
  the race result equals the uninterrupted headless run of the same seed exactly (`golden`, tolerance 0).
  `display_modes` covers start-up restarts and the Video page on both backends plus 8 GL<->VK restarts and a race.
  The same test clicks every other setting over the paused race in a 1600x900 window and checks it took effect:
  anisotropy 2x (race frame differs, rmse 0.26), fog 1.5x (`RaceMode::fogScale` 1.5, frame rmse 3.2), HUD "Screen
  edges" (`hudWide`, rmse 42), menu scaling Sharp (menu frame rmse 7.5; back to Smooth: identical), confine mouse
  (`SDL_GetWindowMouseGrab` on/off), FPS limit 30 (game loop measured 30.0 fps; Unlimited ≈ 575 fps).
  `ui_video_nav` (both backends) drives the page without a mouse: pad stick + A, arrow keys + Enter, B/Esc.
- **Minimise**: `beginFrame` returns false while `SDL_WINDOW_MINIMIZED`; the game keeps simulating. Restoring is
  verified under X11; on Wayland xdg-shell has no scriptable un-minimise (compositor/user action).
- **Device lost**: Vulkan records `VK_ERROR_DEVICE_LOST`/`SURFACE_LOST` from fence wait, acquire, submit and
  present; GL creates a robust context (`LOSE_CONTEXT_ON_RESET`, plain context if unsupported) and polls
  `glGetGraphicsResetStatus` in `beginFrame`. `IRenderer::deviceLost()` then makes the game loop run the same
  restart as the Display screen.
- **Backend fallback**: `auto` tries Vulkan, an explicit backend that cannot start falls back to the other one
  (logged); only when both fail does start-up abort. Verified with `VK_ICD_FILENAMES=/nonexistent` and
  `__EGL_VENDOR_LIBRARY_FILENAMES=/nonexistent`.
- **Frame pacing**: `--fps-limit` uses absolute deadlines (event pumping and sleep overshoot no longer lower the
  rate); `FixedStepLoop::measuredFps()` is logged at exit. Measured in the private compositor (60 Hz):
  limit 60 → 60.2–60.7, limit 144 → 143.0–143.7, VSync on → 60.2–60.6 fps on both backends.

## Driver / display matrix (verified, scripts/test-drivers.sh)

`scripts/test-drivers.sh <build> [out] [display:driver...]` runs the GPU self-tests (startup_*, ui_main_menu_*,
race_quick_*, scene_car_*, career_garage_flow*, display_*) per configuration and compares every screenshot with
`wayland:hw` using the test's own `compare_backends` thresholds (default min PSNR 35).
- Drivers: **hw** = radeonsi GL + RADV VK; **sw** = llvmpipe GL (`LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe`)
  + lavapipe VK (`VK_DRIVER_FILES`; when `vulkan-swrast` is not installed the script extracts the package of the
  installed mesa version to `~/.cache/hr-lavapipe`, no root); **zink** = GL on zink over RADV
  (`MESA_LOADER_DRIVER_OVERRIDE=zink`), VK unchanged. AMDVLK is not installed on the test machine (not run).
- Displays: **wayland** = private kwin (`scripts/test-private.sh`); **x11** = the same kwin with `--xwayland`,
  `SDL_VIDEODRIVER=x11` (`HR_DISPLAY=x11 scripts/test-private.sh`); **xvfb** = `xvfb-run`, no window manager.

Result (Mesa 26.3.1, RX 7900 XTX, SDL 3.4.22; cell = result and lowest PSNR vs wayland-hw, none = identical or no
screenshot; `*` = above the GL/VK threshold, see below):

| test | wayland-hw | wayland-sw | wayland-zink | x11-hw | x11-sw | x11-zink | xvfb-sw |
|---|---|---|---|---|---|---|---|
| startup_both / _opengl / _vulkan | PASS | PASS 59dB | PASS 86dB (GL) | PASS | PASS 59dB | PASS 86dB (GL) | PASS 59dB |
| ui_main_menu_both / _gl / _vk | PASS | PASS 58dB | PASS | PASS | PASS 58dB | PASS | PASS 58dB |
| race_quick_both / _gl / _vk | PASS | PASS | PASS | PASS | PASS | PASS | PASS |
| scene_car_both / _gl / _vk | PASS | PASS 53dB | PASS 58dB (GL) | PASS | PASS 53dB | PASS 58dB (GL) | PASS 53dB |
| career_garage_flow (GL) | PASS | PASS 50dB | PASS 57dB | PASS | PASS 50dB | PASS 57dB | PASS 50dB |
| career_garage_flow_vk | PASS | PASS 50dB | PASS | PASS | PASS 50dB | PASS | PASS 50dB |
| display_aspect_garage_gl | PASS | PASS 58dB | PASS 62dB | PASS | PASS 58dB | PASS 62dB | PASS 58dB |
| display_aspect_garage_vk | PASS | PASS 60dB | PASS | PASS | PASS 60dB | PASS | PASS 60dB |
| display_aspect_menu | PASS | PASS 60dB | PASS 85dB | PASS | PASS 60dB | PASS 85dB | PASS 60dB |
| display_aspect_race | PASS | PASS 53dB | PASS 60dB | PASS | PASS 53dB | PASS 60dB | PASS 53dB |
| display_modes | PASS | PASS* 37dB | PASS 61dB | PASS | PASS* 37dB | PASS 61dB | N/A (no WM) |
| display_texture_quality | PASS | PASS* 37dB | PASS 60dB | PASS | PASS* 37dB | PASS 60dB | PASS* 37dB |

- X11 and Wayland frames are bit-identical on every driver.
- `*`: the lavapipe **race** frames (display_modes_race_vulkan, display_texq_*_vulkan) differ from RADV by rmse
  3.4 (PSNR 37) against the GL/VK `max_rmse` 3.0. The difference is rasterisation coverage on silhouette edges
  only: 99.9% of the differing pixels vanish under a 3x3 erosion, and outside 1-px-dilated edges the rmse is
  0.7–0.8. Race frames are dense in high-contrast edges (sky/buildings/cars); RADV GL vs RADV VK on the same frame
  is already rmse 2.4, llvmpipe GL vs lavapipe VK rmse 2.7 (both within 3.0). Shading, textures, fog and HUD
  match; not a port bug.
- xvfb: `display_modes` needs a window manager to switch to fullscreen (`_NET_WM_STATE`); bare Xvfb leaves the
  window at 1024x768, so it is skipped there (passes under kwin's Xwayland). Hardware drivers on Xvfb: no DRI3, so
  GL is llvmpipe and RADV reports no presentation support (Vulkan cannot open; `auto` falls back to GL).
- llvmpipe/lavapipe runs are slow (races ~10x); the whole matrix takes ~45 min.

## RenderDoc capture of a port race frame (analysis/rdc/)

`tests/renderdoc/race_frame.json` (test track, frame ~570) with the `renderdoc_capture` op (RenderDoc in-app API,
Start/EndFrameCapture, works for hidden windows): `renderdoccmd capture -w -d <repo> <hotrod> --self-test
tests/renderdoc/race_frame.json` inside `scripts/test-private.sh` for GL; Vulkan needs X11 (RenderDoc 1.46 has no
`VK_KHR_wayland_surface`), i.e. a private kwin with `--xwayland` and `SDL_VIDEODRIVER=x11`. Files:
`race_opengl_capture.rdc`, `race_vulkan_capture.rdc` (+ PNGs).

| pass (in order) | original (apitrace frame_race.md) | port GL | port VK |
|---|---|---|---|
| clear colour+depth | 1 | 1 | 1 (`vkCmdClearAttachments`) |
| sky (own projection, m11 1.569685, fog off) | 5 draws | 5 | 5 |
| world + cars (m11 1.920982, fog on) | ~471 draws | 538 | 538 |
| HUD (m11 1.732051 = 60° 4:3, depth cleared per pass) | ~18 draws | 5 + 17 | 5 + 17 |
| shadow-map pass | none | none | none |

Same order and the same projections as the original; both port backends issue identical draw sequences (565
draws). The world count differs from the trace because the frames are not the same moment/camera (the trace frame
is the elevated start camera of a stock-car run, the port capture the start line with the Christmas tree in view)
and the port draws every node part the level lists without the original's per-node visibility culling
[INFERENCE: CineBSP culling not reproduced]; the HUD has 4 more letter quads in the port's frame.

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

## Modern fixes and enhancements

Bug fixes are on for everyone; enhancements are settings (launcher, `settings.json`) whose defaults keep the original
look.

### Frame-rate independence (always on)

The simulation runs at a fixed 60 Hz (`RaceMode::frame`: real dt clamped to 0.1 s, at most 8 ticks per frame, like the
original's frame-delta clamp). Every value drawn keeps its previous and current tick and is interpolated with the
frame's alpha: car poses, wheel spin and front-wheel steer, the chase camera position/target/roll, the flyover
hand-off glide, flyover/ENDCAM key times, the showroom orbit (azimuth unwrapped at 360°), the tach needle, the
Christmas-tree slide (not across its 15 → 30 frame jump), the loading fade, particle positions and ages, and the
level's own animations. Menus already ran on real frame time (garage/paint-shop turntables, blinks, text cursor,
pad cursor). The one thing the original counted in rendered frames inside a race — the 10-frame delay before the
magazine-cover shot — now counts sim ticks (10/60 s at any frame rate). Skid marks age per tick but do not move.

Evidence: `tests/selftest/race_fps_sweep{,_vk}.json` (`race_fps_sweep` op) drives a quick race at 60 fps with the
test driver (start flyover watched, not skipped), records its input per tick, then replays the same race through the
real `RaceMode::frame` path at 30, 60, 144, 240 fps and uncapped (random 0.67–2.5 ms frames). A second step does the
same for the showroom (300 frames of stick orbit). Result (both backends identical, quick race seed 7):

| fps | ET / opp ET | frames in motion | camera repeats | needle repeats | frames without a new tick | camera error vs reference at equal sim time |
|---|---|---|---|---|---|---|
| 60 (reference) | 13.6667 / 14.3333 | 769 | 0 | 0 | 0 | 0 |
| 30 | identical | 384 | 0 | 0 | 0 | 0 |
| 144 | identical | 1847 | 0 | 0 | 1078 | 3.1e-5 |
| 240 | identical | 3079 | 0 | 0 | 2310 | 3.1e-5 |
| uncapped | identical | 10620 | 0 | 0 | 9851 | 3.1e-5 |

Repeated frames / frames where the reference camera (or smoke) moved, per phase:

| fps | flyover | hand-off | chase | showroom orbit | smoke (frames within one tick) |
|---|---|---|---|---|---|
| 144 | 0 / 1862 | 0 / 333 | 0 / 1951 | 0 / 715 | 0 / 1820 |
| 240 | 0 / 3106 | 0 / 555 | 0 / 3249 | 0 / 1191 | 0 / 3903 |
| uncapped | 0 / 10789 | 0 / 1937 | 0 / 11174 | 0 / 4146 | 0 / 16698 |

"Frames without a new tick" are the frames that would have been exact repeats without interpolation (before this
change the tach needle, roll, hand-off, showroom orbit, smoke and level animations repeated on them). Camera cuts
(e.g. to ENDCAM) are not interpolated.

### Widescreen review (16:9, 21:9, 32:9)

`tests/selftest/display_widescreen_views.json` captures flyover, launch, mid-race, end camera, replay and showroom at
1920x1080, 2560x1080 and 3840x1080, plus garage and paint shop at 2560x1080 (`analysis/widescreen/`). All 3D views are
Hor+ with no clipped geometry: the level draws every node (no side culling), fog uses view depth, the sky has its own
pass. Fixed:
- the race-start loading picture (HUD_BlackFade, 4:3) faded out over a world already fully visible at the sides;
  black bars outside its 4:3 rect now fade with its opacity keys (hud.md §7);
- the magazine cover scaled the whole frame to 800x600 (squashed on wide windows); it now uses the centred 4:3 part.

Garage and paint-shop car viewports belong to the 4:3 menu art and stay pillarboxed.

### Settings

| Setting | `settings.json` | Default | Effect |
|---|---|---|---|
| Fog distance | `renderer.fogDistance` | 1.0 | multiplies race fog start/end (1.5, 2, 3 offered); far clip is 10000 already |
| Menu scaling | `renderer.uiFilter` | `linear` | `sharp`: sharp-bilinear sprite sampling (`sprite.frag`, `SpritePC.target.w`): texel centres stay crisp, only the seam between texels is blended |
| Race HUD layout | `display.hudLayout` | `4:3` | `wide`: HUD viewport spans the window width at the 4:3 height; opponent box shifted to the left edge, your-car box, cluster, speed/gear/boost to the right edge (clip-space shift of the original 60° projection; sizes unchanged); tree, banners and dialogs stay centred |
| Shadows | `renderer.shadows` | `blob` | `sun`: sun shadow map on top of the Car_Shadow blobs (Sun shadows above) |
| Time of day | `renderer.timeOfDay` | `day` | `dusk`, `night` (car and street lights), `cycle` (Time of day above) |
| Pause unfocused | `display.pauseOnFocusLoss` | false | no simulation, drawing or sound while another window has focus; the time away is not simulated |
| Confine mouse | `input.confineMouse` | false | `SDL_SetWindowMouseGrab` while the window has focus (the original's DirectInput mouse was exclusive); released on focus loss |
| ScreenShot key | (binding, F12) | on | the original's action (cpScreenShot::takeScreenShot, `ScreenShots\shot%04d.bmp`); the port writes PNG into the save folder |

Evidence: `tests/selftest/display_enhancements.json` (both backends, GL/VK PSNR 88 dB) renders wide HUD + fog 2x, the
fade bars, and the main menu with each UI filter at 2560x1080. `tests/selftest/app_focus_pause{,_vk}.json` pushes window
focus events into SDL's queue during a race: paused, sim ticks, race clock and mixed audio frames stay at +0 while
unfocused and resume at exactly one tick per 1/60 s frame; the mouse grab follows `confineMouse` and the focus.

### Research (what players needed for the original on modern PCs)

Sources: PCGamingWiki (stub: widescreen "1024x768 maximum", no AF/AA/windowed/borderless, VSync only through a D3D8
wrapper on Windows 10+, GameSpy gone); VOGONS "Problematic Windows games list" (Hot Rod: Garage to Glory, the
same Canopy engine, runs poorly under DxWnd and crashes under dgVoodoo2); a support thread about "half the screen and
weird green/red colours" (16-bit/resolution mode problems of D3D8 titles); the port's own measurement that the
original's physics ran slower uncapped (~3 s per run).

| Issue / common fix | Port |
|---|---|
| widescreen, high resolutions, 4K | native Hor+, any size; HUD 4:3 or `wide`; menus pillarboxed, `uiFilter: sharp` for crisp art |
| frame-rate dependent physics, 60+ fps | fixed 60 Hz sim + interpolation (above) |
| VSync / frame limiter needing wrappers | `renderer.vsync`, `display.fpsLimit` |
| AF / AA via driver overrides | `renderer.anisotropy`, `renderer.msaa` |
| windowed / borderless / alt-tab crashes | native SDL3 window modes, device-loss restart (above) |
| 16-bit colour banding / pink or wrong colours | not applicable: RGBA8 everywhere |
| draw distance / fog | `renderer.fogDistance` |
| mouse | `input.confineMouse`; menu mouse already maps through the canvas fit |
| pause on alt-tab | `display.pauseOnFocusLoss` |
| GameSpy online play | LAN multiplayer with the port's protocol (README) |

Not adopted: an internal render scale / supersampling (MSAA up to 8x and anisotropy cover the original's edge and
texture aliasing; a scaled offscreen target would change both backends' readback/present path); a shadow-resolution
setting (the original renders no shadow map); LOD/pop-in settings (the original's levels have no LOD; the port draws
every node part).
