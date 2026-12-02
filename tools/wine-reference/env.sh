# Shared env for the Hot Rod Wine reference harness. Source me.
HR_ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
export HR_REF=$HR_ROOT/analysis/reference
export WINEPREFIX=${WINEPREFIX:-$HR_REF/wine}
export WINEDEBUG=${WINEDEBUG:--all}
# never let winemenubuilder write .desktop/menu entries into the user's real desktop
export WINEDLLOVERRIDES_BASE="winemenubuilder.exe=d"
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-$WINEDLLOVERRIDES_BASE}"
export WINEARCH=win64
export KWIN_DIR=$HR_REF/kwin
D=$HOME/.config/heroic/tools/dxvk; export HR_DXVK=${HR_DXVK:-$D/$(cat $D/latest_dxvk 2>/dev/null || echo dxvk-3.2)}
# Install dir inside the prefix (InstallShield default, see docs/re/reference-harness.md)
export HR_GAMEDIR=${HR_GAMEDIR:-"$WINEPREFIX/drive_c/Program Files (x86)/ValuSoft/Canopy Games/Hot Rod American Street Drag"}
[ -f "$KWIN_DIR/display" ] && export DISPLAY=$(cat "$KWIN_DIR/display")
export WAYLAND_DISPLAY=
# game audio goes to a private null sink, never to the user's speakers; record it with
#   parec -d hr_ref_null.monitor --file-format=wav out.wav
if command -v pactl >/dev/null && ! pactl list short sinks 2>/dev/null | grep -q hr_ref_null; then
  def=$(pactl get-default-sink 2>/dev/null)
  pactl load-module module-null-sink sink_name=hr_ref_null sink_properties=device.description=HotRodReference >/dev/null 2>&1
  [ -n "$def" ] && pactl set-default-sink "$def"   # PipeWire may make the new sink the default: put the user's back
fi
export PULSE_SINK=hr_ref_null
