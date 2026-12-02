#!/usr/bin/env bash
# Builds dist/HotRod-<version>-x86_64.AppImage with a pinned linuxdeploy.
# Bundles hotrod and its non-system libraries (SDL3 when CMake fetched it, FFmpeg, libstdc++ as needed); GPU driver
# libraries (libGL, libEGL, libvulkan, Mesa/NVIDIA ICDs) stay on the host via linuxdeploy's excludelist, and the
# default AppRun sets no environment, so the host's Vulkan/OpenGL ICD discovery is untouched.
#
# Usage: scripts/build-appimage.sh [--build-dir DIR] [--skip-build]
# Env:   HR_LINUXDEPLOY=/path/to/linuxdeploy (skip the download), CC/CXX, CMAKE_ARGS (extra configure args).
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD_DIR="$ROOT/build-appimage"
SKIP_BUILD=0
while [ $# -gt 0 ]; do
    case "$1" in
        --build-dir) BUILD_DIR=$(realpath -m "$2"); shift 2 ;;
        --skip-build) SKIP_BUILD=1; shift ;;
        -h|--help) sed -n '2,9p' "$0"; exit 0 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

LD_TAG=1-alpha-20251107-1
LD_SHA256=c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/hotrod-appimage"
APP_ID=io.github.sergen213.HotRodNative

if [ -z "${HR_LINUXDEPLOY:-}" ]; then
    HR_LINUXDEPLOY="$CACHE/linuxdeploy-$LD_TAG-x86_64.AppImage"
    if ! echo "$LD_SHA256  $HR_LINUXDEPLOY" | sha256sum -c --status 2>/dev/null; then
        mkdir -p "$CACHE"
        curl -sSLf -o "$HR_LINUXDEPLOY.part" \
            "https://github.com/linuxdeploy/linuxdeploy/releases/download/$LD_TAG/linuxdeploy-x86_64.AppImage"
        echo "$LD_SHA256  $HR_LINUXDEPLOY.part" | sha256sum -c --quiet
        mv "$HR_LINUXDEPLOY.part" "$HR_LINUXDEPLOY"
    fi
    chmod +x "$HR_LINUXDEPLOY"
fi
export APPIMAGE_EXTRACT_AND_RUN=1 # no FUSE needed (containers, CI)
export NO_STRIP=1 # Release binaries carry no debug info; linuxdeploy's bundled strip rejects newer ELF (.relr.dyn)

if [ "$SKIP_BUILD" = 0 ]; then
    # shellcheck disable=SC2086
    cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DHR_BUILD_TESTS=OFF ${CMAKE_ARGS:-}
    cmake --build "$BUILD_DIR" --target hotrod
fi
EXE="$BUILD_DIR/src/app/hotrod"
[ -x "$EXE" ] || { echo "missing $EXE" >&2; exit 1; }

VERSION=$("$EXE" --version | awk '{print $2}')
if GIT_REV=$(git -C "$ROOT" describe --tags --always --dirty 2>/dev/null); then
    case "$GIT_REV" in v"$VERSION") ;; *) VERSION="$VERSION+${GIT_REV#v}" ;; esac
fi

APPDIR="$BUILD_DIR/AppDir"
rm -rf "$APPDIR"
install -Dm644 "$ROOT/packaging/$APP_ID.metainfo.xml" "$APPDIR/usr/share/metainfo/$APP_ID.appdata.xml"
install -Dm644 "$ROOT/LICENSE" "$APPDIR/usr/share/doc/hotrod/LICENSE"
install -Dm644 "$ROOT/THIRD_PARTY_NOTICES.md" "$APPDIR/usr/share/doc/hotrod/THIRD_PARTY_NOTICES.md"
ICON="$ROOT/packaging/$APP_ID.svg"
if command -v rsvg-convert >/dev/null; then # PNG .DirIcon for file managers that ignore SVG
    rsvg-convert -w 256 -h 256 "$ICON" -o "$BUILD_DIR/$APP_ID.png"
    ICON="$BUILD_DIR/$APP_ID.png"
fi

# Validated offline here: appimagetool's own check needs the homepage reachable.
if command -v appstreamcli >/dev/null; then appstreamcli validate --no-net "$ROOT/packaging/$APP_ID.metainfo.xml"; fi
export LDAI_NO_APPSTREAM=1

mkdir -p "$ROOT/dist"
cd "$ROOT/dist"
OUT="HotRod-$VERSION-x86_64.AppImage"
LINUXDEPLOY_OUTPUT_VERSION="$VERSION" LDAI_OUTPUT="$OUT" "$HR_LINUXDEPLOY" \
    --appdir "$APPDIR" --executable "$EXE" --exclude-library 'libvulkan.so*' \
    --desktop-file "$ROOT/packaging/$APP_ID.desktop" --icon-file "$ICON" \
    --output appimage
echo "built dist/$OUT"
