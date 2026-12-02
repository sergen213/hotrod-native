#!/bin/bash
# Timed-shift Test Track runs driven by the game's own clock (wkey timed, no needle reading, no video lag).
#   timedrun.sh <fps> <profile row|quick> <out-dir> <runs> <upshift-ms,...|tach:x> [brake <release-ms>]
# env WKEY_WHEELS=1: also log wheel/body IVP speeds; WKEY_TAP=<ms> E key hold (default 60)
# Restarts the game with DXVK_CONFIG="dxvk.maxFrameRate = <fps>", loads the profile, then <runs> times:
# garage TEST TRACK -> Race! -> wkey timed -> F3 (skip replay) -> stats.png -> Go to Garage.
# Output: <out-dir>/run<N>.txt (one line per game frame + "result playerET .. topSpeed ..") and run<N>_stats.png.
H=$(dirname "$0"); . "$H/env.sh"; N=$H/nav.sh
fps=$1; row=$2; out=$3; runs=$4; shift 4
mkdir -p "$out"
# is <screen>: current window region matches analysis/reference/screens/<screen>.png (header area)
is() { "$H/cap.sh" /tmp/timed_is.png 2>/dev/null && python3 -c "
from PIL import Image; import numpy as np, sys
a=np.asarray(Image.open('/tmp/timed_is.png').convert('RGB'),np.int16)[100:220,500:900]
b=np.asarray(Image.open('$HR_REF/screens/$1.png').convert('RGB'),np.int16)[100:220,500:900]
sys.exit(0 if np.abs(a-b).mean()<25 else 1)"; }
"$H/run.sh" stop; sleep 1
DXVK_CONFIG="dxvk.maxFrameRate = $fps" DXVK_HUD=${HR_HUD:-} timeout 120 "$H/run.sh" >/dev/null
for i in $(seq 150); do sleep 1; is main_menu && break; done; sleep 3; is main_menu || { echo "main menu not reached"; exit 1; }
$N mark "timedrun maxFrameRate=$fps row $row runs $runs args $* -> $out"
if [ "$row" = quick ]; then  # Quick Race: random car/track, RACE AGAIN on the stats screen repeats it
  for try in 1 2 3 4; do
    $N wait 3; $N click 200 290 "Quick Race"; $N wait 3
    is main_menu || break   # left the main menu (Esc on the main menu would quit the game)
  done
else
  # the first menu click sometimes lands elsewhere (cursor not yet homed): retry until the profile screen shows
  for try in 1 2 3 4; do
    $N wait 3; $N click 200 250 "Play Game"; $N wait 2
    is profile && break
    is main_menu || $N key 1B "Esc: not on the profile screen (nor main menu), back to main menu"
  done
  $N click 200 $((239 + (row - 1) * 25)) "profile row $row"; $N wait 1
  $N click 731 539 "Next"; $N wait 1.5
  $N click 325 279 "YES (save current profile) if the popup is shown"; $N wait 5
fi
for r in $(seq "$runs"); do
  if [ "$row" != quick ]; then
    $N click 617 581 "TEST TRACK"; $N wait 5
    $N click 737 536 "Race! (last minute screen)"
  fi
  "$H/w.sh" timed "$@" > "$out/run$r.txt" 2>&1
  $N wait 1; $N key 72 "F3 skip replay"; $N wait 4
  "$H/cap.sh" "$out/run${r}_stats.png"
  if [ "$row" = quick ]; then $N click 281 469 "RACE AGAIN"; else $N click 723 480 "Go to Garage"; fi; $N wait 3
done
