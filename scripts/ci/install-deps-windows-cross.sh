#!/usr/bin/env bash
# Windows cross-build dependencies on Arch Linux: MinGW-w64 GCC plus host tools (glslc, pkg-config, make for
# scripts/windows/build-deps.sh). SDL3, glm, nlohmann-json and Vulkan-Headers come from FetchContent.
set -euo pipefail
SUDO=""; [ "$(id -u)" -eq 0 ] || SUDO=sudo
$SUDO pacman -Syu --noconfirm --needed base-devel git cmake ninja pkgconf curl mingw-w64-gcc shaderc
