#!/bin/bash
# Measure one stock used car from Rocco's Auto Deals on the Test Track (solo quarter mile).
#   stockrun.sh <deal 1-6> <PROFILENAME> <run-dir> [shift-rpm]
# Precondition: game at the MAIN MENU. Creates a fresh profile ($5000), buys deal <n>, names it CAR<n>,
# goes garage -> TEST TRACK -> Race! and drives with drive.py. Result: <run-dir>/stats.png = garage after the run
# (CURRENT CAR STATS: best time = this run's ET, top speed). All clicks are logged to screens/manifest.tsv.
H=$(dirname "$0"); N=$H/nav.sh
deal=$1; name=$2; out=$3; rpm=${4:-60}
xs=(0 156 414 640 156 414 640); ys=(0 258 258 258 414 414 414)
$N mark "stockrun deal $deal profile $name -> $out"
$N click 200 250 "Play Game"; $N wait 1.5
$N click 197 494 "New Profile"; $N type "$name"; $N key 0D "Enter"; $N wait 1
$N shot "stock_${name}_profile"
$N click 731 539 "Next"; $N wait 2
$N shot "stock_${name}_shopper"
$N dclick ${xs[$deal]} ${ys[$deal]} "double-click deal $deal"; $N wait 1
$N click 320 280 "YES"; $N wait 1
$N click 380 282 "name field"; $N type "CAR$deal"; $N click 568 282 "OK"; $N wait 1.5
$N click 47 578 "Back -> garage"; $N wait 2
$N shot "stock_${name}_garage"
$N click 617 581 "TEST TRACK"; $N wait 2
python3 "$H/drive.py" "$out" --click '737 536' --max-gear 9 --shift-rpm "$rpm" --timeout 100 2>"$out.log"
"$H/nav.sh" mark "stockrun $name done"
# back to the main menu via the garage PROFILES button and Back
$N click 62 578 "PROFILES"; $N wait 1.5; $N click 575 539 "Save Profile"; $N click 59 539 "Back"; $N wait 1.5
