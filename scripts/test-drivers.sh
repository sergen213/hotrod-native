#!/bin/bash
# Driver x display-server matrix for the GPU self-tests (docs/RENDERING.md "Driver / display matrix").
# Usage: scripts/test-drivers.sh <build-dir> [out-dir] [config...]
#   config = <display>:<driver>; display wayland|x11|xvfb, driver hw|sw|zink.
#   hw = radeonsi GL + radv VK, sw = llvmpipe GL + lavapipe VK, zink = GL on zink over radv + radv VK.
#   Default: every display x driver combination except xvfb:hw/xvfb:zink (Xvfb has no DRI3).
# lavapipe: system ICD if installed, else Arch/CachyOS vulkan-swrast (same version as mesa) extracted to
# ~/.cache/hr-lavapipe without root. Screenshots of every config are compared with wayland:hw using the
# test's own compare_backends thresholds (default min_psnr 35).
# HR_DRIVER_TESTS overrides the test glob list.
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
build=$(realpath "${1:?build dir}"); shift
out=$(realpath -m "${1:-$build/driver-matrix}"); [ $# -gt 0 ] && shift
hotrod=$build/src/app/hotrod
tests=()
for g in ${HR_DRIVER_TESTS:-startup_* ui_main_menu_* race_quick_* scene_car_* career_garage_flow* display_*}; do
    tests+=("$root"/tests/selftest/$g.json)
done

if [ "${1:-}" = --inner ]; then # runs inside the display server: <dir> <tests...>
    dir=$2; shift 2
    for t in "$@"; do
        n=$(basename "$t" .json); mkdir -p "$dir/$n"
        # Window-mode switches need a window manager (_NET_WM_STATE); bare Xvfb has none.
        if [ -n "${HR_NO_WM:-}" ] && [ "$n" = display_modes ]; then
            printf '%s\tN/A\n' "$n" >> "$dir/results.tsv"; printf '  %-28s N/A (no WM)\n' "$n"; continue
        fi
        ( cd "$dir/$n" && timeout "${HR_TEST_TIMEOUT:-600}" "$hotrod" --self-test "$t" > log.txt 2>&1 ); rc=$?
        case $rc in 0) r=PASS ;; 77) r=SKIP ;; *) r="FAIL($rc)" ;; esac
        printf '%s\t%s\n' "$n" "$r" >> "$dir/results.tsv"
        printf '  %-28s %s\n' "$n" "$r"
    done
    exit 0
fi

lvp_icd() {
    local f
    for f in /usr/share/vulkan/icd.d/lvp_icd*.json; do [ -e "$f" ] && { echo "$f"; return; }; done
    local c=$HOME/.cache/hr-lavapipe ver
    if [ ! -e "$c/lvp_icd.json" ]; then
        ver=$(pacman -Q mesa | cut -d' ' -f2) || return 1
        mkdir -p "$c"
        local url
        for url in "https://cdn77.cachyos.org/repo/x86_64_v3/cachyos-v3/vulkan-swrast-${ver/:/%3A}-x86_64_v3.pkg.tar.zst" \
                   "https://geo.mirror.pkgbuild.com/extra/os/x86_64/vulkan-swrast-${ver/:/%3A}-x86_64.pkg.tar.zst"; do
            curl -fsSL -o "$c/pkg.tar.zst" "$url" && break
        done
        tar -C "$c" -xf "$c/pkg.tar.zst" usr || return 1
        sed "s#\"libvulkan_lvp.so\"#\"$c/usr/lib/libvulkan_lvp.so\"#" "$c"/usr/share/vulkan/icd.d/lvp_icd*.json > "$c/lvp_icd.json"
    fi
    echo "$c/lvp_icd.json"
}

configs=("$@")
[ ${#configs[@]} -eq 0 ] && configs=(wayland:hw wayland:sw wayland:zink x11:hw x11:sw x11:zink xvfb:sw)
rm -rf "$out"; mkdir -p "$out"
for cfg in "${configs[@]}"; do
    disp=${cfg%%:*}; drv=${cfg#*:}
    env=(SDL_AUDIO_DRIVER=dummy HR_GAME_DIR="${HR_GAME_DIR:-$root/_orig/game}")
    case $drv in
        hw) ;;
        sw) icd=$(lvp_icd) || { echo "lavapipe unavailable" >&2; exit 1; }
            env+=(LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe VK_DRIVER_FILES="$icd" VK_ICD_FILENAMES="$icd") ;;
        zink) env+=(MESA_LOADER_DRIVER_OVERRIDE=zink) ;;
        *) echo "unknown driver $drv" >&2; exit 2 ;;
    esac
    echo "== $cfg"
    case $disp in
        wayland|x11) env HR_DISPLAY="$disp" "${env[@]}" "$root/scripts/test-private.sh" "$build" "$0" "$build" "$out" --inner "$out/$disp-$drv" "${tests[@]}" ;;
        xvfb) env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEODRIVER=x11 HR_NO_WM=1 "${env[@]}" xvfb-run -a -s "-screen 0 1920x1080x24" \
                  "$0" "$build" "$out" --inner "$out/$disp-$drv" "${tests[@]}" ;;
        *) echo "unknown display $disp" >&2; exit 2 ;;
    esac
done

# Matrix + cross-driver screenshot comparison against wayland-hw.
python3 - "$out" "$root/tests/selftest" <<'EOF'
import json, math, os, sys
import numpy as np
from PIL import Image
out, tdir = sys.argv[1], sys.argv[2]
cfgs = sorted(d for d in os.listdir(out) if os.path.isfile(f"{out}/{d}/results.tsv"))
res = {c: dict(l.rstrip("\n").split("\t") for l in open(f"{out}/{c}/results.tsv")) for c in cfgs}
names = sorted({n for r in res.values() for n in r})
ref = "wayland-hw" if "wayland-hw" in cfgs else cfgs[0]
bad = 0
print("| test | " + " | ".join(cfgs) + " |\n|---|" + "---|" * len(cfgs))
for n in names:
    cb = json.load(open(f"{tdir}/{n}.json")).get("compare_backends", {})
    min_psnr, max_rmse = cb.get("min_psnr", 35.0), cb.get("max_rmse", math.inf)
    cells = []
    for c in cfgs:
        r = res[c].get(n, "-")
        worst, over = math.inf, False
        if c != ref and r == "PASS":
            d = f"{out}/{ref}/{n}"
            for png in sorted(f for f in os.listdir(d) if f.endswith(".png")):
                p = f"{out}/{c}/{n}/{png}"
                if not os.path.exists(p): continue
                a = np.asarray(Image.open(f"{d}/{png}").convert("RGB"), np.float64)
                b = np.asarray(Image.open(p).convert("RGB"), np.float64)
                if a.shape != b.shape: r = "FAIL(size)"; break
                mse = ((a - b) ** 2).mean()
                psnr = math.inf if mse == 0 else 10 * math.log10(255 * 255 / mse)
                if psnr < min_psnr or math.sqrt(mse) > max_rmse:
                    over = True
                    print(f"  {c} {n}/{png}: psnr {psnr:.2f} rmse {math.sqrt(mse):.2f}", file=sys.stderr)
                worst = min(worst, psnr)
        if not r.startswith(("PASS", "SKIP", "N/A", "-")): bad += 1
        cells.append(r + ("*" if over else "") + ("" if worst == math.inf else f" {worst:.0f}dB"))
    print(f"| {n} | " + " | ".join(cells) + " |")
print(f"\nreference {ref}; NdB = lowest PSNR of the test's screenshots vs {ref}; * = below the test's threshold")
sys.exit(1 if bad else 0)
EOF
