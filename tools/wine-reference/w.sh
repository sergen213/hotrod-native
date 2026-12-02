#!/bin/bash
# Run the input helper: w.sh <wkey args...>
. "$(dirname "$0")/env.sh"
exec wine "$HR_REF/bin/wkey.exe" "$@" 2>/dev/null
