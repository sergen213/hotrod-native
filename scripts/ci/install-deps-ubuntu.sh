#!/usr/bin/env bash
# Build dependencies on Ubuntu 24.04 (CI and local containers), with GCC 14 and CMake >= 3.30. SDL3 is not packaged there: CMake fetches and builds
# it, so its X11/Wayland/audio development headers are installed here.
set -euo pipefail
SUDO=""; [ "$(id -u)" -eq 0 ] || SUDO=sudo
export DEBIAN_FRONTEND=noninteractive
$SUDO apt-get update -qq
$SUDO apt-get install -y -qq --no-install-recommends \
    ca-certificates git file curl xz-utils dpkg-dev pkg-config ninja-build gcc-14 g++-14 \
    glslc libvulkan-dev libgl-dev libopengl-dev libegl-dev libgles-dev zlib1g-dev \
    libgtest-dev nlohmann-json3-dev libglm-dev \
    libavformat-dev libavcodec-dev libswscale-dev libavutil-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev \
    libwayland-dev libxkbcommon-dev wayland-protocols libdecor-0-dev libdrm-dev libgbm-dev \
    libpulse-dev libpipewire-0.3-dev libasound2-dev libdbus-1-dev libudev-dev

# GCC's C++26 dialect needs CMake >= 3.30 (Ubuntu 24.04 ships 3.28): use Kitware's binary unless one is on PATH.
CMAKE_VER=3.31.10
if ! cmake --version 2>/dev/null | awk 'NR==1{split($3,v,"."); exit !(v[1]>3 || (v[1]==3 && v[2]>=30))}'; then
    curl -sSLf "https://github.com/Kitware/CMake/releases/download/v$CMAKE_VER/cmake-$CMAKE_VER-linux-x86_64.tar.gz" \
        | $SUDO tar -xz -C /opt
    $SUDO ln -sf /opt/cmake-$CMAKE_VER-linux-x86_64/bin/* /usr/local/bin/
fi
cmake --version | head -1
