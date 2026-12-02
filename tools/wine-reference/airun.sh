#!/bin/bash
# Street race vs one racer at a frame-rate cap, from a restored profile snapshot (a blown part ends the race and
# blocks RACE!!, so every attempt starts from the same saves).
#   airun.sh <fps> <save-dir> <profile row> <pin x y> <racer x|name-template.png> <out-prefix> <upshift-ms,...>
# exit 2 = the racer is not on the street this time (roster is random per visit)
# e.g. airun.sh 60 analysis/reference/saves/s03_before_ai60 4 "664 185" 698 analysis/reference/runs/ai60/speedy 3000,8600,13100,18600
# Output: <out-prefix>.txt (wkey timed log with "ai z speed" columns, result line incl. oppET), _racer.png (racer info
# box), _stats.png. Restores the saves into the game dir before starting (the game's own copies are overwritten).
H=$(dirname "$0"); . "$H/env.sh"; N=$H/nav.sh; C=$H/cap.sh
fps=$1; saves=$2; row=$3; pin=$4; rx=$5; out=$6; shifts=$7
mkdir -p "$(dirname "$out")"
"$H/run.sh" stop; sleep 1
cp "$saves"/*.cfg "$HR_GAMEDIR/"
DXVK_CONFIG="dxvk.maxFrameRate = $fps" DXVK_HUD=${HR_HUD:-fps} timeout 120 "$H/run.sh" >/dev/null
is() { "$C" /tmp/ai_is.png 2>/dev/null && python3 -c "
from PIL import Image; import numpy as np, sys
a=np.asarray(Image.open('/tmp/ai_is.png').convert('RGB'),np.int16)[100:220,500:900]
b=np.asarray(Image.open('$HR_REF/screens/$1.png').convert('RGB'),np.int16)[100:220,500:900]
sys.exit(0 if np.abs(a-b).mean()<25 else 1)"; }
for i in $(seq 150); do sleep 1; is main_menu && break; done; sleep 3
$N mark "airun fps=$fps saves=$saves row=$row pin=$pin racer x=$rx -> $out"
for try in 1 2 3 4; do
  $N wait 2; $N click 200 250 "Play Game"; $N wait 2
  is profile && break
  is main_menu || $N key 1B "Esc back to main menu"
done
$N click 200 $((239 + (row - 1) * 25)) "profile row $row"; $N wait 1
$N click 731 539 "Next"; $N wait 1.5
$N click 325 279 "YES if the save popup is shown"; $N wait 5
$N click 734 578 "RACE!!"; $N wait 3
$N click $pin "location pin"; $N wait 3
# racer: a name template (analysis/reference/templates/racer_<Name>.png, the info box's first line) or an x position.
# The street roster is re-rolled on every visit, so with a template each of the 6 slots is clicked and compared.
found=
for x in $( [ -f "$rx" ] && echo 105 227 331 453 575 698 || echo "$rx" ); do
  $N click "$x" 312 "racer slot x=$x"; $N wait 0.7
  "$C" /tmp/ai_r.png && magick /tmp/ai_r.png -crop 330x110+380+545 +repage "${out}_racer.png"
  if [ ! -f "$rx" ]; then found=$x; break; fi
  python3 -c "
from PIL import Image; import numpy as np, sys
a=np.asarray(Image.open('${out}_racer.png').convert('L'),np.int16)[2:26,0:200]; b=np.asarray(Image.open('$rx').convert('L'),np.int16)
sys.exit(0 if np.abs(a-b).mean()<3 else 1)" && { found=$x; break; }
done
[ -n "$found" ] || { echo "racer not on the street"; "$H/run.sh" stop; exit 2; }
$N click 734 539 "Race!"; $N wait 5
for try in 1 2 3; do
  $N click 737 536 "Race! (last minute)"; $N wait 3
  is lastminute || break
done
"$H/w.sh" timed "$shifts" > "$out.txt"
$N wait 1; $N key 72 "F3 skip replay"; $N wait 4
"$C" "${out}_stats.png"
grep '^result' "$out.txt"
