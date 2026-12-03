#!/usr/bin/env bash
# Cross-builds the Windows dependencies that have no FetchContent fallback into build-windows-deps/prefix:
#   zlib (static) and a minimal static FFmpeg (AVI demuxer + MS-MPEG4 decoders + swscale, for videos/title.avi).
# Needs the x86_64-w64-mingw32 GCC toolchain, make and curl. Idempotent: skips what is already installed.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
out=${HR_WIN_DEPS:-$root/build-windows-deps/prefix}
src=$(dirname "$out")/src
triple=x86_64-w64-mingw32
zlib_ver=1.3.1
ffmpeg_ver=7.1.1
jobs=$(nproc)
mkdir -p "$out" "$src"

fetch() { # url dest
    [[ -f $2 ]] && return
    curl -fsSL --retry 3 -o "$2.part" "$1"
    mv -f "$2.part" "$2"
}

if [[ ! -f $out/lib/libz.a ]]; then
    fetch "https://github.com/madler/zlib/releases/download/v$zlib_ver/zlib-$zlib_ver.tar.gz" "$src/zlib.tar.gz"
    rm -rf "$src/zlib-$zlib_ver" && tar -xzf "$src/zlib.tar.gz" -C "$src"
    make -C "$src/zlib-$zlib_ver" -f win32/Makefile.gcc -j"$jobs" PREFIX=$triple- libz.a
    install -Dm644 "$src/zlib-$zlib_ver/libz.a" "$out/lib/libz.a"
    install -Dm644 -t "$out/include" "$src/zlib-$zlib_ver/zlib.h" "$src/zlib-$zlib_ver/zconf.h"
fi

if [[ ! -f $out/lib/pkgconfig/libavformat.pc ]]; then
    fetch "https://ffmpeg.org/releases/ffmpeg-$ffmpeg_ver.tar.xz" "$src/ffmpeg.tar.xz"
    rm -rf "$src/ffmpeg-$ffmpeg_ver" && tar -xJf "$src/ffmpeg.tar.xz" -C "$src"
    (cd "$src/ffmpeg-$ffmpeg_ver" &&
        ./configure --prefix="$out" --target-os=mingw32 --arch=x86_64 --cross-prefix=$triple- \
            --enable-static --disable-shared --disable-programs --disable-doc --disable-network --disable-autodetect \
            --disable-x86asm --disable-debug --disable-everything --disable-avdevice --disable-avfilter --disable-swresample \
            --enable-protocol=file --enable-demuxer=avi --enable-decoder=msmpeg4v1,msmpeg4v2,msmpeg4v3 &&
        make -j"$jobs" && make install)
fi
echo "Windows dependencies in $out"
