#!/bin/bash
# Screenshot one window of the private Xwayland: cap.sh <out.png> [window-title-regex (default ^HotRod$)]
# Root-window capture is black under rootless Xwayland, so capture the window itself via ffmpeg x11grab.
. "$(dirname "$0")/env.sh"
out=$1; t=${2:-^HotRod$}
id=$(xdotool search --onlyvisible --name "$t" 2>/dev/null | tail -1)
[ -z "$id" ] && { echo "no window matching '$t'" >&2; exit 2; }
exec ffmpeg -loglevel error -y -f x11grab -window_id "$id" -i "$DISPLAY" -frames:v 1 "$out"
