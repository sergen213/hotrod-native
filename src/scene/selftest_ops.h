// Registers the hr_scene self-test ops with hr::devtools:
//   "scene_view": loads a level and/or car and installs ctx.drawFrame to render it; follow with the builtin
//   render_frames / screenshot / compare_screenshot ops. Args (all optional):
//     level "SHOWROOM.LVL" ("" = none, grey background + ShowRoom paint environment), car "CARA_01" ("" = none),
//     color [r,g,b], gloss 0..3, decal -1.., rims "Hub_01", brake, flames, disks (bool),
//     camera "orbit" | "chase" | "start" | "end" | "replayN", yaw/pitch (deg), dist, time (s), lod,
//     texture_detail "high" | "low".
#pragma once

namespace hr::scene {
void registerSelfTestOps();
}
