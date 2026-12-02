#!/bin/bash
# Frame-rate dependence run: restart the game with DXVK_CONFIG="dxvk.maxFrameRate = <fps>" (0 = uncapped; DXVK 3.2 has no DXVK_FRAME_RATE), load profile row <row>,
# Test Track with its car, drive.py into <run-dir>. ET: read the HUD at the finish from <run-dir>/run.mkv
# (the garage only keeps the best time). HR_MEMLOG="180:f 14c:i 2e0:f d4>4c:f" also logs
# vehicle fields with memlog.exe into <run-dir>/memlog.txt (+ memlog.bin raw dumps).   fpsrun.sh <fps> <row 1..> <run-dir>
H=$(dirname "$0"); . "$H/env.sh"; N=$H/nav.sh
fps=$1; row=$2; out=$3
"$H/run.sh" stop; sleep 1
DXVK_CONFIG="dxvk.maxFrameRate = $fps" DXVK_HUD=${HR_HUD:-} timeout 120 "$H/run.sh" >/dev/null
# wait for the main menu (title video ~60 s)
for i in $(seq 120); do sleep 1; "$H/cap.sh" /tmp/fps_wait.png 2>/dev/null && python3 -c "
from PIL import Image; import numpy as np, sys; f=np.array(Image.open('/tmp/fps_wait.png').convert('RGB'))
sys.exit(0 if f[150:250,900:1000,0].mean()>200 and f[150:250,900:1000,2].mean()<120 else 1)" && break; done
$N mark "fpsrun maxFrameRate=$fps row $row -> $out"
$N click 200 250 "Play Game"; $N wait 1.5
$N click 200 $((239 + (row - 1) * 25)) "profile row $row"; $N wait 1
$N click 731 539 "Next"; $N wait 1.5
$N click 325 279 "YES (save current profile) if the popup is shown"; $N wait 2
mkdir -p "$out"
if [ -n "$HR_MEMLOG" ]; then # per-poll vehicle log (vtable vt_PlayerVehicle 0x479824 = player vehicle) + raw object dumps
  MEMLOG_RAW="Z:$(realpath "$out")/memlog.bin" timeout 150 wine "$HR_REF/bin/memlog.exe" 479824 1 140 $HR_MEMLOG > "$out/memlog.txt" 2>&1 &
fi
$N click 617 581 "TEST TRACK"; $N wait 2
python3 "$H/drive.py" "$out" --click '737 536' --max-gear 9 --timeout 100 2>"$out.log"
