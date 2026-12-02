#!/bin/bash
# Logged navigation for reference screenshots. Every action is appended to $HR_REF/screens/manifest.tsv
# so each screenshot records the exact input sequence that reached it.
#   nav.sh click <vx> <vy> [comment]   left click at 800x600 virtual coords
#   nav.sh key <vkhex> [comment]       key press (Windows VK code)
#   nav.sh type <text>                 type text
#   nav.sh wait <seconds>
#   nav.sh shot <name> [comment]       screenshot -> screens/<name>.png
#   nav.sh mark <comment>              free-form manifest line
H=$(dirname "$0"); . "$H/env.sh"
M=$HR_REF/screens/manifest.tsv; mkdir -p "$HR_REF/screens"
log() { printf '%s\t%s\n' "$(date +%T)" "$*" >> "$M"; }
case "$1" in
click) "$H/w.sh" vclick "$2" "$3"; log "click $2 $3	${*:4}"; sleep 0.7;;
dclick) "$H/w.sh" vdclick "$2" "$3"; log "dclick $2 $3	${*:4}"; sleep 0.7;;
key)   "$H/w.sh" key "$2" 80; log "key $2	${*:3}"; sleep 0.7;;
type)  "$H/w.sh" type "$2"; log "type $2";;
wait)  sleep "$2"; log "wait $2";;
shot)  "$H/cap.sh" "$HR_REF/screens/$2.png" && log "SHOT $2	${*:3}";;
mark)  log "# ${*:2}";;
esac
