#!/bin/bash
# Start (start) / stop (stop) a private, invisible kwin_wayland+Xwayland compositor.
# Writes the Xwayland DISPLAY to $KWIN_DIR/display. Nothing appears on the user's desktop.
. "$(dirname "$0")/env.sh"
case "${1:-start}" in
start)
  mkdir -p "$KWIN_DIR"/{cfg,data}; rm -f "$KWIN_DIR/display"
  printf '#!/bin/sh\necho "$DISPLAY" > %s/display\nexec sleep infinity\n' "$KWIN_DIR" > "$KWIN_DIR/session.sh"
  chmod +x "$KWIN_DIR/session.sh"
  cd "$KWIN_DIR"
  setsid dbus-run-session -- env -u DISPLAY -u WAYLAND_DISPLAY XDG_CONFIG_HOME=$KWIN_DIR/cfg XDG_DATA_HOME=$KWIN_DIR/data \
    kwin_wayland --virtual --xwayland --width ${KW:-1280} --height ${KH:-1024} --scale 1 \
    --socket hr-ref-private --no-lockscreen --no-global-shortcuts --no-kactivities \
    --exit-with-session "$KWIN_DIR/session.sh" > "$KWIN_DIR/kwin.log" 2>&1 &
  echo $! > "$KWIN_DIR/pid"
  for i in $(seq 50); do [ -s "$KWIN_DIR/display" ] && break; sleep 0.2; done
  cat "$KWIN_DIR/display";;
stop)
  [ -f "$KWIN_DIR/pid" ] && kill -- -$(cat "$KWIN_DIR/pid") 2>/dev/null; pkill -f 'socket hr-ref-private'; rm -f "$KWIN_DIR/display" "$KWIN_DIR/pid";;
esac
