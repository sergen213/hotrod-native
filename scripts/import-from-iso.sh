#!/usr/bin/env bash
# Creates a Hot Rod: American Street Drag game folder from your original CD, without Windows or Wine.
# The result has the same layout as the retail installer's target folder
# ("C:\Program Files (x86)\ValuSoft\Canopy Games\Hot Rod American Street Drag"):
#   HotRod.exe, resource.rod, *.dll, cfg/, Images/, paintshop/, menu/magazine/, ogg/, videos/, modding/, web/,
#   "Hot Rod manual.pdf"
#
# Usage: scripts/import-from-iso.sh <source> [dest]
#   source: an .iso image, a .zip containing the .iso, a mounted CD, or a folder holding data1.hdr/data1.cab
#   dest:   default ${XDG_DATA_HOME:-~/.local/share}/hotrod/game
# Needs: unshield (InstallShield cabs); 7z or bsdtar for .iso/.zip sources.
set -euo pipefail

[ $# -ge 1 ] && [ $# -le 2 ] || { sed -n '2,12p' "$0"; exit 2; }
SRC=$1
DEST=${2:-${XDG_DATA_HOME:-$HOME/.local/share}/hotrod/game}

command -v unshield >/dev/null || { echo "unshield is required (Arch: unshield, Debian/Ubuntu: unshield)" >&2; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

extract() { # archive outdir
    if command -v 7z >/dev/null; then 7z x -y -bd -o"$2" "$1" >/dev/null
    elif command -v bsdtar >/dev/null; then mkdir -p "$2" && bsdtar -xf "$1" -C "$2"
    else echo "7z (p7zip) or bsdtar (libarchive) is required to read $1" >&2; exit 1
    fi
}
find_one() { find "$1" -iname "$2" -print -quit; }

case "${SRC,,}" in
    *.zip) extract "$SRC" "$TMP/zip"
           ISO=$(find_one "$TMP/zip" '*.iso'); [ -n "$ISO" ] || { echo "no .iso inside $SRC" >&2; exit 1; }
           extract "$ISO" "$TMP/cd"; rm -rf "$TMP/zip"; CD="$TMP/cd" ;;
    *.iso) extract "$SRC" "$TMP/cd"; CD="$TMP/cd" ;;
    *)     [ -d "$SRC" ] || { echo "$SRC: not an .iso/.zip or directory" >&2; exit 1; }; CD=$SRC ;;
esac
HDR=$(find_one "$CD" 'data1.hdr')
[ -n "$HDR" ] || { echo "data1.hdr not found in $SRC (is this the Hot Rod: American Street Drag CD?)" >&2; exit 1; }

# unshield names each file group's directory after the group ("Paint Shop" -> Paint_Shop).
unshield -d "$TMP/groups" x "$HDR" >/dev/null
G="$TMP/groups"
[ -f "$G/Program_Files/resource.rod" ] || { echo "resource.rod missing from the cabinets" >&2; exit 1; }

mkdir -p "$DEST"
copy() { # group target ('' = merge into DEST)
    [ -d "$G/$1" ] || { echo "warning: file group $1 missing" >&2; return; }
    mkdir -p "$DEST/$2" && cp -a "$G/$1/." "$DEST/$2"
}
# Group -> install path (InstallShield data1.hdr component destinations, confirmed by a Wine install).
copy Program_Files ''
copy configs cfg
copy Candycoats Images
copy Paint_Shop paintshop
copy covers ''          # covers/menu/magazine -> menu/magazine
copy Manual ''
copy ogg ogg
copy videos videos
copy modding modding
copy web web
# Not installed: MPEG4 codec (system dir; title.avi is decoded natively), InstallShield engine/support files.

echo "Game files imported to $DEST"
echo "Start with: hotrod --game-dir \"$DEST\"   (or pick this folder in the first-launch dialog)"
