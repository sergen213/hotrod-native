#!/bin/bash
# Start HotRod.exe (DXVK d3d8->d3d9->Vulkan) in the private compositor, inside a Wine virtual desktop
# (HotRodRef, 1024x768 = the game window size) so X focus changes never deactivate it (it freezes when inactive). Log: $HR_REF/logs/game.log
#   run.sh [stop]     env: HR_D3D=dxvk|wined3d, HR_APITRACE=<file>, HR_CPUS (taskset list, default 0-3), HR_WINEDEBUG, HR_RENDERDOC=<out prefix> to capture with renderdoccmd
H=$(dirname "$0"); . "$H/env.sh"
if [ "${1:-}" = stop ]; then wineserver -k; exit 0; fi  # only this WINEPREFIX (other harness copies may run)
[ -n "$DISPLAY" ] || { echo "run kwin.sh start first"; exit 1; }
cd "$HR_GAMEDIR"
# HR_D3D=dxvk (default: d3d8->d3d9->Vulkan) or wined3d (Wine builtin d3d8 -> OpenGL)
if [ "${HR_D3D:-dxvk}" = wined3d ]; then export WINEDLLOVERRIDES="$WINEDLLOVERRIDES_BASE;d3d8,d3d9=b"
else export WINEDLLOVERRIDES="$WINEDLLOVERRIDES_BASE;d3d8,d3d9=n,b"; fi
export DXVK_LOG_PATH="$HR_REF/logs" DXVK_LOG_LEVEL=${DXVK_LOG_LEVEL:-info}
export WINEDEBUG=${HR_WINEDEBUG:-err+all,fixme-all}
# HR_APITRACE=<file.trace>: put the apitrace 14.0 win32 d3d8 wrapper (analysis/reference/tools, see
# docs/re/reference-harness.md) next to HotRod.exe; it records every Direct3D 8 call, then forwards to DXVK.
rm -f "$HR_GAMEDIR/d3d8.dll"
if [ -n "${HR_APITRACE:-}" ]; then
  cp "$HR_REF/tools/apitrace-14.0-win32/lib/wrappers/d3d8.dll" "$HR_GAMEDIR/d3d8.dll"
  export TRACE_FILE=$(winepath -w "$HR_APITRACE" 2>/dev/null)
fi
pre=(taskset -c "${HR_CPUS:-0-3}")
[ -n "${HR_RENDERDOC:-}" ] && pre+=(renderdoccmd capture -w -c "$HR_RENDERDOC" --opt-hook-children)
setsid "${pre[@]}" wine explorer /desktop=HotRodRef,1024x768 HotRod.exe "$@" >"$HR_REF/logs/game.log" 2>&1 </dev/null &
echo $! > "$HR_REF/logs/game.pid"
for i in $(seq 60); do xdotool search --onlyvisible --name '^HotRod$' >/dev/null 2>&1 && break; sleep 1; done
xdotool search --onlyvisible --name '^HotRod' getwindowname %@
