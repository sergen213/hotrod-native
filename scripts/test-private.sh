#!/bin/bash
# Run a command (default: full ctest) inside a private, invisible kwin_wayland compositor so GPU
# self-tests never show windows on the user's desktop.
# Usage: scripts/test-private.sh <build-dir> [command...]
set -euo pipefail
build=${1:?build dir}; shift
dir=$(mktemp -d /tmp/hr-kwin.XXXXXX)
sock=hr-test-$$
printf '#!/bin/sh\nexec sleep infinity\n' > "$dir/session.sh"; chmod +x "$dir/session.sh"
setsid dbus-run-session -- env -u DISPLAY -u WAYLAND_DISPLAY XDG_CONFIG_HOME="$dir/cfg" XDG_DATA_HOME="$dir/data" \
    kwin_wayland --virtual --width 1920 --height 1080 --scale 1 --socket "$sock" \
    --no-lockscreen --no-global-shortcuts --no-kactivities --exit-with-session "$dir/session.sh" \
    > "$dir/kwin.log" 2>&1 &
pid=$!
trap 'kill -- -$pid 2>/dev/null || true; rm -rf "$dir"' EXIT
for _ in $(seq 50); do [ -S "${XDG_RUNTIME_DIR}/$sock" ] && break; sleep 0.2; done
export WAYLAND_DISPLAY=$sock SDL_VIDEODRIVER=wayland SDL_AUDIO_DRIVER=dummy
unset DISPLAY
export HR_GAME_DIR=${HR_GAME_DIR:-$(cd "$(dirname "$0")/.." && pwd)/_orig/game}
if [ $# -eq 0 ]; then
    ctest --test-dir "$build" --output-on-failure -j "${HR_TEST_JOBS:-4}" --timeout "${HR_TEST_TIMEOUT:-600}"
else
    "$@"
fi
