#!/bin/bash
# Run a command (default: full ctest) inside a private, invisible kwin_wayland compositor so GPU
# self-tests never show windows on the user's desktop.
# Usage: scripts/test-private.sh <build-dir> [command...]
# HR_DISPLAY=wayland (default) | x11 (the private kwin's own Xwayland, SDL_VIDEODRIVER=x11)
# HR_KWIN_WIDTH / HR_KWIN_HEIGHT: size of the virtual output (default 1920x1080)
set -euo pipefail
build=${1:?build dir}; shift
mode=${HR_DISPLAY:-wayland}
dir=$(mktemp -d /tmp/hr-kwin.XXXXXX)
sock=hr-test-$$
xwl=()
[ "$mode" = x11 ] && xwl=(--xwayland)
# kwin exports its Xwayland DISPLAY to the session process; record it for the test command.
printf '#!/bin/sh\necho "$DISPLAY" > %s/display\nexec sleep infinity\n' "$dir" > "$dir/session.sh"; chmod +x "$dir/session.sh"
setsid dbus-run-session -- env -u DISPLAY -u WAYLAND_DISPLAY XDG_CONFIG_HOME="$dir/cfg" XDG_DATA_HOME="$dir/data" \
    kwin_wayland --virtual --width "${HR_KWIN_WIDTH:-1920}" --height "${HR_KWIN_HEIGHT:-1080}" --scale 1 --socket "$sock" "${xwl[@]}" \
    --no-lockscreen --no-global-shortcuts --no-kactivities --exit-with-session "$dir/session.sh" \
    > "$dir/kwin.log" 2>&1 &
pid=$!
trap 'kill -- -$pid 2>/dev/null || true; rm -rf "$dir"' EXIT
for _ in $(seq 50); do [ -S "${XDG_RUNTIME_DIR}/$sock" ] && [ -s "$dir/display" -o "$mode" != x11 ] && break; sleep 0.2; done
export WAYLAND_DISPLAY=$sock SDL_VIDEODRIVER=wayland SDL_AUDIO_DRIVER=dummy
unset DISPLAY
if [ "$mode" = x11 ]; then
    DISPLAY=$(cat "$dir/display"); export DISPLAY SDL_VIDEODRIVER=x11
    [ -n "$DISPLAY" ] || { echo "test-private: kwin started no Xwayland" >&2; exit 1; }
fi
export HR_GAME_DIR=${HR_GAME_DIR:-$(cd "$(dirname "$0")/.." && pwd)/_orig/game}
if [ $# -eq 0 ]; then
    ctest --test-dir "$build" --output-on-failure -j "${HR_TEST_JOBS:-4}" --timeout "${HR_TEST_TIMEOUT:-600}"
else
    "$@"
fi
