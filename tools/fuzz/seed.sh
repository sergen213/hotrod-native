#!/usr/bin/env bash
# Seeds analysis/fuzz/<name>/ from the original game files (_orig, never committed) and tests/data/save.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); o=$root/_orig; c=$root/analysis/fuzz
mkdir -p "$c"/{zip,ini,image,cmx,level,menumap,db,font,save,net}
cp_small() { local dst=$1; shift; for f in "$@"; do [[ -f $f && $(stat -c%s "$f") -le 1048576 ]] && cp -n "$f" "$dst/$(echo "$f" | md5sum | cut -c1-12)_$(basename "$f")"; done; return 0; }
shopt -s nullglob nocaseglob
cp_small "$c/ini" "$o"/rod/cfg/*.ini "$o"/rod/cfg/*/*.ini "$o"/game/cfg/*.ini "$o"/game/cfg/*/*.ini
cp_small "$c/image" $(ls "$o"/rod/menu/*/*.tga | head -40) $(ls "$o"/rod/images/*.jpg "$o"/game/Images/*.jpg 2>/dev/null | head -20) $(ls "$o"/rod/images/*.tga | head -40)
cp_small "$c/cmx" "$o"/rod/cmx/*.cmx
for f in "$o"/rod/levels/*.lvl "$o"/rod/pkg/*.pkg; do [[ $(stat -c%s "$f") -le 4194304 ]] && { printf '\0'; cat "$f"; } >"$c/level/$(basename "$f")"; done
cp_small "$c/menumap" $(ls "$o"/rod/menu/*/*.ref "$o"/rod/menu/*/*.hit | head -60)
cp_small "$c/db" $(find "$o"/rod/menu -iname '*.db')
cp_small "$c/font" $(ls "$o"/rod/menu/Font/HotRod01/*.tga | head -20)
for f in "$root"/tests/data/save/PlayerProfile*.cfg "$root"/tests/data/save/ProfileMaster.cfg; do { printf '\0'; cat "$f"; } >"$c/save/p_$(basename "$f")"; done
{ printf '\1'; cat "$root/tests/data/save/HiScores.cfg"; } >"$c/save/hiscores"
{ printf '\2'; cat "$root/tests/data/save/SETTINGS.CFG"; } >"$c/save/settings"
# ZIP: small synthetic archive of real cfg files (zip(1)), the 600 MB resource.rod is too large to mutate.
if command -v zip >/dev/null && [[ ! -f $c/zip/cfg.zip ]]; then
    (cd "$o/rod" && zip -q -r "$c/zip/cfg.zip" cfg/Tires.ini cfg/general.ini cfg/Paint.ini && zip -q -0 "$c/zip/stored.zip" cfg/Tracks.ini)
fi
echo "seeded $c"
