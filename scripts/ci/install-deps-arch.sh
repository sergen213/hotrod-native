#!/usr/bin/env bash
# Build dependencies on Arch Linux (all from the official repositories, SDL3 included).
set -euo pipefail
SUDO=""; [ "$(id -u)" -eq 0 ] || SUDO=sudo
$SUDO pacman -Syu --noconfirm --needed base-devel git cmake ninja pkgconf sdl3 glm nlohmann-json gtest \
    vulkan-headers vulkan-icd-loader shaderc mesa libglvnd zlib ffmpeg
