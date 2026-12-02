#!/bin/bash
# Build the mingw helpers into analysis/reference/bin/{wkey,memlog}.exe
. "$(dirname "$0")/env.sh"
mkdir -p "$HR_REF/bin"
i686-w64-mingw32-gcc -O2 -Wall -o "$HR_REF/bin/wkey.exe" "$HR_ROOT/tools/wine-reference/wkey.c" -luser32 -lwinmm
i686-w64-mingw32-gcc -O2 -Wall -o "$HR_REF/bin/memlog.exe" "$HR_ROOT/tools/wine-reference/memlog.c"
