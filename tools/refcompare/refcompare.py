#!/usr/bin/env python3
"""Port-vs-original screen fidelity.

  refcompare.py gen  [--out analysis/fidelity]      write flow_<backend>.json self-test scenarios that replay
                                                    analysis/reference/screens/manifest.tsv (same virtual
                                                    800x600 clicks/keys, frame counts from its timestamps)
  refcompare.py compare [--out analysis/fidelity]   per-screen RMSE port vs reference + side-by-side/diff PNGs
                                                    (<out>/diff/<name>.png) and <out>/report.tsv

Run the scenarios with
  scripts/test-private.sh build-X build-X/src/app/hotrod --self-test analysis/fidelity/flow_opengl.json
(and extra_*/new_* and the vulkan variants); screenshots land in <out>/port/<backend>/<name>.png.

Alignment: references are 1024x768 window captures. Menu screens fill the window (the 800x600 canvas stretched);
3D screens (races, car views) occupy the top-left 800x600 of it (the original's 800x600 3D viewport in a 1024x768
window; the loading screen is full-window), so for those that region is compared against the port frame scaled to
800x600.
"""
import argparse
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REF = ROOT / "analysis/reference/screens"
VK = {"0D": "Return", "1B": "Escape", "08": "Backspace"}
BACKENDS = ("opengl", "vulkan")
THREE_D = ("shopper_cars_view", "garage_viewcar")  # 3D car views (like races) besides race_* / apitrace_race


def secs(t):
    h, m, s = (int(x) for x in t.split(":"))
    return h * 3600 + m * 60 + s


def manifest():
    rows = []
    for line in (REF / "manifest.tsv").read_text().splitlines():
        f = line.split("\t")
        if len(f) < 2 or (f[0] != "video" and f[0].count(":") != 2):
            continue
        rows.append((f[0], f[1].strip(), f[2].strip() if len(f) > 2 else ""))
    return rows


def race(shots, out, policy="legal"):
    """Drive a running race (started by a menu click) to its end, taking `shots` [(name, trigger)]."""
    return [{"op": "career_ui_race_running"},
            {"op": "race_drive", "policy": policy, "max_seconds": 120, "watch_flyover": True,
             "shots": [dict(trig, path=str(out / f"{n}.png")) for n, trig in shots]},
            {"op": "render_frames", "n": 30}]


# Shot triggers from the reference videos (manifest "video SHOT" lines vs drive.py events of the same run): the
# port's race frame 0 is the original's first HUD frame; tree = seconds after HUD (just before green); in progress
# = elapsed time after green (ET).
RACE_SHOTS = {"quick": (5.7, 13.0, 9.3), "testtrack": (5.95, 13.15, 13.05), "country": (5.06, 11.66, 13.6)}


def race_shots(tag):
    fly, tree, et = RACE_SHOTS[tag]
    return [(f"race_flyover_{tag}", {"frame": int(fly * 60)}),
            (f"race_tree_{tag}", {"frame": int(tree * 60)}),
            (f"race_in_progress_{tag}", {"et": et})]


def gen_flow(out):
    """The whole manifest walk up to profile_save_popup, then the apitrace garage/race frames."""
    rows = [r for r in manifest() if r[0] == "video" or r[0] <= "01:56:03"]
    timed = [(i, r) for i, r in enumerate(rows) if r[0] != "video" and not r[1].startswith(("#", "wait"))]
    nxt = {}
    for k, (i, r) in enumerate(timed):
        later = timed[k + 1][1][0] if k + 1 < len(timed) else r[0]
        nxt[i] = max(0, secs(later) - secs(r[0]))

    def wait_frames(i):
        return int(min(max(nxt.get(i, 1), 0.2), 3.0) * 60)

    go = [{"op": "ui_click", "x": 737, "y": 536, "frames": 1}]  # lastminute Race!
    steps = [{"op": "career_ui_set", "seed": 7},
             {"op": "ui_loading", "percent": 10},  # the first loading frame (the reference shows the 10 % bar)
             {"op": "screenshot", "path": str(out / "race_loading.png")},
             {"op": "race_start", "type": "quick", "seed": 7},
             {"op": "race_drive", "policy": "legal", "max_seconds": 120, "watch_flyover": True,
              "shots": [dict(t, path=str(out / f"{n}.png")) for n, t in
                        race_shots("quick")]},
             {"op": "render_frames", "n": 60}]
    typed_name = False
    for i, (t, act, note) in enumerate(rows):
        if t == "video" or act.startswith("#SHOT") or act.startswith("wait"):
            continue
        if act.startswith("#"):
            if "Race! on lastminute" in act:
                steps += go + race([], out)  # tt01
            elif act.startswith("# tt02"):
                steps += go + race(race_shots("testtrack"), out)
            elif "drive.py runs/cr01" in act:
                steps += go + race(race_shots("country"), out)
                steps += [{"op": "screenshot", "path": str(out / "stats_career_blew_part.png")}]
            elif act.startswith("# stockrun") and act.endswith("done"):
                steps += go + race([], out)
            continue
        kind, _, arg = act.partition(" ")
        if kind == "SHOT":
            steps.append({"op": "screenshot", "path": str(out / f"{arg.split()[0]}.png")})
            if arg.split()[0] == "profile_saved":  # the port's "PROFILE SAVED." popup waits for a key (FIDELITY.md)
                steps += [{"op": "ui_key", "key": "Space"}, {"op": "render_frames", "n": 2}]
            if arg.split()[0] == "multiplayer_next_returns_main":  # the port hosts (network up): leave the lobby
                steps += [{"op": "ui_goto", "screen": "main", "frames": 30}]
        elif kind in ("click", "dclick"):
            x, y = (int(v) for v in arg.split())
            if kind == "dclick":
                steps.append({"op": "ui_click", "x": x, "y": y, "frames": 4})
            frames = wait_frames(i)
            if t == "01:40:27":  # Country Road pin: a racer draw with Speedy (rumored 21.60) at portrait 5, as here
                steps.append({"op": "career_ui_set", "seed": 20})
            if t == "01:42:15":  # Go to Garage after cr01: the original blew the AIR FILTER there (random)
                steps.append({"op": "career_ui_part", "slot": "ENGINE_09", "cur": 0})
            if t == "01:44:49":  # RACE!! with a blown part: on-blocks popup (reference retaken 6 s after the click)
                steps += [{"op": "ui_click", "x": x, "y": y, "frames": 360},
                          {"op": "screenshot", "path": str(out / "garage_race_blocked_blown.png")}]
                continue
            steps.append({"op": "ui_click", "x": x, "y": y, "frames": frames})
        elif kind == "key" and t in ("01:33:05", "01:42:39"):  # Esc leaves the 3D car view (race input, not menus)
            steps += [{"op": "input_inject", "action": "Escape", "ticks": 2}, {"op": "render_frames", "n": wait_frames(i)}]
        elif kind == "key":
            steps += [{"op": "ui_key", "key": VK[arg.split()[0]]}, {"op": "render_frames", "n": wait_frames(i)}]
        elif kind == "type":
            if arg == "REFTEST" and typed_name:
                continue  # the original's first attempt was retyped (see the manifest comment)
            typed_name = typed_name or arg == "REFTEST"
            steps += [{"op": "ui_key", "text": arg}, {"op": "render_frames", "n": wait_frames(i)}]
    # apitrace session 3: YES saves the current profile and enters the garage; TEST TRACK; Race! (+14 s)
    steps += [{"op": "ui_click", "x": 325, "y": 279, "frames": 180},
              {"op": "screenshot", "path": str(out / "apitrace_garage.png")},
              {"op": "ui_click", "x": 617, "y": 581, "frames": 120}] + go + race(
        [("apitrace_race", {"frame": 14 * 60})], out)
    return steps


def extra_flows(out):
    """Screens outside the manifest walk: title video frames (times matched against videos/title.avi), the splash
    (shown when title.avi is missing), a DNF quick race (red light)."""
    steps = [{"op": "ui_title", "frames": 1}]
    at = 0
    for name, t in (("intro_valusoft_video", 4.3), ("intro_video2", 7.8), ("intro_title_video", 20.4),
                    ("intro_title_logo", 50.9)):
        steps += [{"op": "render_frames", "n": int(t * 60) - at},
                  {"op": "screenshot", "path": str(out / f"{name}.png")}]
        at = int(t * 60)
    steps += [{"op": "ui_key", "key": "Escape"}, {"op": "render_frames", "n": 30},
              {"op": "ui_goto", "screen": 0x20, "frames": 60},
              {"op": "screenshot", "path": str(out / "splash_when_no_title_video.png")},
              {"op": "ui_goto", "screen": "main"},
              {"op": "race_start", "type": "quick", "seed": 3},
              {"op": "race_drive", "policy": "jump", "max_seconds": 120},
              {"op": "render_frames", "n": 60},
              {"op": "screenshot", "path": str(out / "quickstats_dnf.png")}]
    return steps


def new_flows(out, flow):
    """Screens captured later with the Wine harness (manifest '# fidelity-audit' rows): multiplayer setup modes
    and, on the career state of the walk's first garage visit, Event News registration -> calendar SKIP -> drag
    strip."""
    cut = next(i for i, st in enumerate(flow) if st.get("path", "").endswith("/garage.png"))
    click = lambda x, y, f=120: {"op": "ui_click", "x": x, "y": y, "frames": f}
    shot = lambda n: {"op": "screenshot", "path": str(out / f"{n}.png")}
    return flow[:cut + 1] + [
        click(374, 346), click(672, 16), click(380, 397, 60), click(254, 569, 60), click(320, 281),
        click(62, 578), click(374, 380), click(657, 414), shot("calendar_skip_popup"),
        click(325, 279, 180), shot("dragstrip"),
        {"op": "ui_goto", "screen": "main", "frames": 30}, click(200, 410), shot("mp_host"),
        click(300, 246), shot("mp_internet"), click(300, 276, 180), shot("mp_lan")]


def cmd_gen(out):
    out.mkdir(parents=True, exist_ok=True)
    for b in BACKENDS:
        shots = out / "port" / b
        flow = gen_flow(shots)
        for name, steps in (("flow", flow), ("extra", extra_flows(shots)), ("new", new_flows(shots, flow))):
            sc = {"name": f"fidelity_{name}_{b}", "renderer": b, "continue_on_failure": True,
                  "window": {"width": 1024, "height": 768, "hidden": True}, "steps": steps}
            (out / f"{name}_{b}.json").write_text(json.dumps(sc, indent=1))
    print(f"wrote {out}/{{flow,extra,new}}_{{{','.join(BACKENDS)}}}.json")


def load(p):
    from PIL import Image
    return Image.open(p).convert("RGB")


def region(name, ref, port):
    """(reference crop, port image resized to it) per the alignment rule in the module docstring."""
    from PIL import Image
    if name != "race_loading" and (name.startswith(("race_", "apitrace_race")) or name in THREE_D):
        ref = ref.crop((0, 0, 800, 600))
    return ref, port.resize(ref.size, Image.Resampling.BILINEAR)


def rmse(a, b):
    import numpy as np
    d = np.asarray(a, dtype=np.float64) - np.asarray(b, dtype=np.float64)
    return math.sqrt(float((d * d).mean()))


def cmd_compare(out):
    import numpy as np
    from PIL import Image
    (out / "diff").mkdir(parents=True, exist_ok=True)
    rows = []
    for ref_path in sorted(REF.glob("*.png")):
        name = ref_path.stem
        vals, panes = {}, []
        ref = load(ref_path)
        for b in BACKENDS:
            p = out / "port" / b / f"{name}.png"
            if not p.exists():
                vals[b] = None
                continue
            r, q = region(name, ref, load(p))
            vals[b] = rmse(r, q)
            if not panes:
                panes.append(r)
            diff = np.abs(np.asarray(r, dtype=np.int16) - np.asarray(q, dtype=np.int16)).astype(np.uint8)
            panes += [q, Image.fromarray(np.clip(diff.astype(np.int32) * 3, 0, 255).astype(np.uint8))]
        if panes:
            w, h = panes[0].size
            sheet = Image.new("RGB", (w * len(panes) // 2 if len(panes) > 3 else w * len(panes), h * (2 if len(panes) > 3 else 1)))
            # row 1: reference | opengl | diff ; row 2: (blank) | vulkan | diff
            for k, im in enumerate(panes):
                col, row = (0, 0) if k == 0 else ((k - 1) % 2 + 1, (k - 1) // 2)
                sheet.paste(im, (col * w, row * h))
            sheet.save(out / "diff" / f"{name}.png")
        rows.append((name, vals.get("opengl"), vals.get("vulkan")))
    fmt = lambda v: "-" if v is None else f"{v:.1f}"
    lines = ["screen\trmse_gl\trmse_vk"] + [f"{n}\t{fmt(g)}\t{fmt(v)}" for n, g, v in rows]
    (out / "report.tsv").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["gen", "compare"])
    ap.add_argument("--out", type=Path, default=ROOT / "analysis/fidelity")
    a = ap.parse_args()
    (cmd_gen if a.cmd == "gen" else cmd_compare)(a.out.resolve())


if __name__ == "__main__":
    main()
