#!/usr/bin/env bash
# Builds the Windows setup .exe from the portable zip with NSIS (makensis runs natively on Linux):
#   scripts/windows/build-installer.sh dist/HotRod-<version>-windows-x64.zip   # -> dist/HotRod-<version>-windows-x64-setup.exe
set -euo pipefail
zip=$(realpath "${1:?Windows zip from cpack}")
root=$(cd "$(dirname "$0")/../.." && pwd)
name=$(basename "$zip" .zip)                 # HotRod-<version>-windows-x64
version=${name#HotRod-}; version=${version%-windows-x64}
out=$(dirname "$zip")/$name-setup.exe
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

unzip -q "$zip" -d "$work"
stage=$work/$name
[[ -f $stage/hotrod.exe ]] || { echo "no hotrod.exe in $zip" >&2; exit 1; }
# Every file of the zip is installed and removed again by name (the uninstaller never deletes the folder recursively).
# shortcut: flat zip only (true today); nested files would need CreateDirectory/RMDir lines here.
(cd "$stage" && find . -type f | sed 's|^\./||' | sort) > "$work/files"
if grep -q / "$work/files"; then echo "build-installer: subfolders in the zip are not supported" >&2; exit 1; fi
: > "$stage/install-files.nsh"
: > "$stage/uninstall-files.nsh"
while IFS= read -r f; do
    printf 'File "%s"\n' "$stage/$f" >> "$stage/install-files.nsh"
    printf 'Delete "$INSTDIR\\%s"\n' "$f" >> "$stage/uninstall-files.nsh"
done < "$work/files"
size_kb=$(du -sk --exclude='*.nsh' "$stage" | cut -f1)

makensis -V2 -DVERSION="$version" -DSTAGE="$stage" -DOUTFILE="$out" -DSIZE_KB="$size_kb" "$root/packaging/windows/hotrod.nsi"
echo "$out"
