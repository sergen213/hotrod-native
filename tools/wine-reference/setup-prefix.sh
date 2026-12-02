#!/bin/bash
# One-time: create the prefix, run the ORIGINAL InstallShield setup unattended (driving its dialogs with wkey.exe),
# install DXVK and set windowed mode. Requires kwin.sh start first.
set -e
H=$(dirname "$0"); . "$H/env.sh"
[ -n "$DISPLAY" ] || { echo "run kwin.sh start first"; exit 1; }
"$H/build.sh"
mkdir -p "$HR_REF/logs"
wineboot -u >"$HR_REF/logs/wineboot.log" 2>&1; wineserver -w
cp "$WINEPREFIX/system.reg" "$HR_REF/logs/system_before.reg"; cp "$WINEPREFIX/user.reg" "$HR_REF/logs/user_before.reg"
if [ ! -f "$HR_GAMEDIR/HotRod.exe" ]; then
  (cd "$HR_ROOT/_orig/iso" && setsid wine Setup.exe >"$HR_REF/logs/setup.log" 2>&1 </dev/null &)
  W="$H/w.sh"
  waitbtn() { for i in $(seq 120); do "$W" children "$1" | grep -q "Button \"[^\"]*$2" && return 0; sleep 2; done; echo "timeout $1/$2"; return 1; }
  waitbtn "InstallShield Wizard" "Next";   "$W" btn "InstallShield Wizard" "Next"     # welcome
  waitbtn "InstallShield Wizard" "&Yes";   "$W" btn "InstallShield Wizard" "&Yes"     # licence
  waitbtn "InstallShield Wizard" "Next";   sleep 2; "$W" btn "InstallShield Wizard" "Next"  # system info
  waitbtn "InstallShield Wizard" "Disk";   "$W" btn "InstallShield Wizard" "Next"     # components + destination
  sleep 3;                                 "$W" btn "InstallShield Wizard" "Next"     # program folder
  waitbtn "GameSpy Arcade" "No, install";  "$W" btn "GameSpy Arcade" "No, install"; "$W" btn "GameSpy Arcade" "Next"
  waitbtn "Question" "&No"; "$W" btn "Question" "&No"     # Acrobat Reader 5.05
  sleep 3; waitbtn "Question" "&No"; "$W" btn "Question" "&No"     # DirectX 8.1
  waitbtn "InstallShield Wizard" "Finish"; "$W" btn "InstallShield Wizard" "No, I will"; "$W" btn "InstallShield Wizard" "Finish"
  wineserver -w
fi
cp "$HR_DXVK"/x32/d3d8.dll "$HR_DXVK"/x32/d3d9.dll "$WINEPREFIX/drive_c/windows/syswow64/"
r() { wine reg add "$@" /f >/dev/null 2>&1; }
r 'HKCU\Software\Wine\DllOverrides' /v d3d8 /d native
r 'HKCU\Software\Wine\DllOverrides' /v d3d9 /d native
r 'HKCU\Software\Wine\DllOverrides' /v winemenubuilder.exe /d ''
# no host HID devices as DirectInput joysticks (a USB keyboard showed up as a joystick and stole Accelerate)
r 'HKLM\System\CurrentControlSet\Services\WineBus' /v DisableHidraw /t REG_DWORD /d 1
r 'HKLM\System\CurrentControlSet\Services\WineBus' /v DisableInput /t REG_DWORD /d 1
r 'HKLM\System\CurrentControlSet\Services\WineBus' /v 'Enable SDL' /t REG_DWORD /d 0
# no pointer acceleration: the menu cursor integrates relative DirectInput deltas
r 'HKCU\Control Panel\Mouse' /v MouseSpeed /d 0
cp -n "$HR_GAMEDIR/cfg/gameoptions.ini" "$HR_REF/logs/gameoptions.orig.ini"
sed -i 's/^FULL_SCREEN\t1/FULL_SCREEN\t0/; s/^CONTROLLER\t-1/CONTROLLER\t0/' "$HR_GAMEDIR/cfg/gameoptions.ini"
echo "installed: $HR_GAMEDIR"
