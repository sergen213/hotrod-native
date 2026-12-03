# Building

## Toolchain

- C++26: **GCC ≥ 14** or **Clang ≥ 18** (with libstdc++ ≥ 14). Clang needs `clang-scan-deps` (Ubuntu:
  `clang-tools-18`) because CMake scans C++20+ sources for modules.
- **CMake ≥ 3.30** (older CMake does not know GCC's C++26 flags even when the project configures).
- Ninja, `glslc` (shaderc), Vulkan headers + loader, OpenGL (libglvnd: `libOpenGL.so`), zlib.
- Libraries: SDL3 (system package, else fetched and built by CMake — needs network and the X11/Wayland/audio
  development headers), glm, nlohmann-json ≥ 3.11 (fetched when missing), GoogleTest (tests).
- Optional: FFmpeg (`libavformat libavcodec libswscale libavutil`) for the title video; without it `hr_media` is
  skipped.

### Arch Linux

```sh
scripts/ci/install-deps-arch.sh        # pacman: cmake ninja sdl3 glm nlohmann-json gtest vulkan-headers shaderc ffmpeg ...
```

### Ubuntu 24.04

```sh
scripts/ci/install-deps-ubuntu.sh      # apt packages + gcc-14, and CMake 3.31 from Kitware into /usr/local
export CC=gcc-14 CXX=g++-14            # or: CC=clang-18 CXX=clang++-18 (apt install clang-18 clang-tools-18)
```

SDL3 is not packaged on Ubuntu 24.04; the first configure downloads and builds it (release-3.2.26).

## Configure, build, test

```sh
cmake --preset release                 # build/release (also: debug, ci)
cmake --build --preset release
ctest --preset release
```

Or by hand: `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build`.

Options: `-DHR_BUILD_TESTS=OFF`, `-DHR_WERROR=OFF` (warnings are errors by default).

### Tests and game data

- Unit tests (`hr_unit_tests`, GoogleTest) that need original data look in `$HR_GAME_DIR`, else `_orig/game`
  in the source tree, and are reported as skipped when neither exists.
- Self-tests (`ctest -L selftest`) run `hotrod --self-test tests/selftest/*.json`; they open hidden windows, so
  they need a display and a GPU, and exit 77 (skipped) without game data. The `ci` preset excludes them.
- Renderer tests skip when no Vulkan/OpenGL device is available.

### Sanitizers and fuzzing

```sh
cmake --preset asan && cmake --build --preset asan
scripts/test-private.sh build/asan ctest --preset asan   # ASan + UBSan, leak detection on
tools/fuzz/run.sh 600                                     # libFuzzer harnesses (clang), 10 min each
```

The `asan` test preset preloads `tools/fuzz/keep_loaded.c` (`dlclose()` becomes a no-op so unloaded GPU drivers do
not show up as unattributable leaks) and applies `tests/lsan.supp` (system libraries only, never project frames).
`tools/fuzz/run.sh` builds `build-fuzz` with clang, seeds corpora under `analysis/fuzz/` (gitignored) from the
original game files and runs every parser harness; findings land in `analysis/fuzz/out/<name>/`.

## AppImage

```sh
scripts/build-appimage.sh              # -> dist/HotRod-<version>-x86_64.AppImage
```

Builds a Release `hotrod` in `build-appimage/` and packages it with a pinned, checksum-verified linuxdeploy
(downloaded to `~/.cache/hotrod-appimage`; override with `HR_LINUXDEPLOY=/path/to/linuxdeploy`). Bundled:
`hotrod`, SDL3, FFmpeg and other non-base libraries. Not bundled: libGL/libEGL/libvulkan and GPU drivers, so the
host's Vulkan and OpenGL drivers (ICDs) are used unchanged. Options: `--build-dir DIR`, `--skip-build`;
extra configure arguments via `CMAKE_ARGS`. Uses `rsvg-convert` (librsvg) for the PNG icon when available.

Build on the oldest distribution you want to support (CI uses Ubuntu 24.04, glibc 2.39): an AppImage built on
a rolling distribution needs an equally new glibc.

Smoke test: `./dist/HotRod-*.AppImage --version`, and with game data in a hidden window:
`HR_GAME_DIR=/path/to/game ./dist/HotRod-*.AppImage --self-test tests/selftest/startup_both.json`.

## Native packages

Install rules (component `hotrod`: `/usr/bin/hotrod`, desktop file with a
"Hot Rod Launcher" action, icon, AppStream metainfo, docs) live in `cmake/HrPackaging.cmake`.
A SDL3 built from source (Ubuntu 24.04 has no package) is installed privately to `/usr/lib/hotrod/` (RPATH).

```sh
# .deb (Ubuntu 24.04 / Debian); dependencies are computed with dpkg-shlibdeps
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DHR_BUILD_TESTS=OFF
cmake --build build && cpack --config build/CPackConfig.cmake     # -> dist/hotrod-native_<ver>_amd64.deb
sudo apt install ./dist/hotrod-native_*_amd64.deb

# Arch Linux: builds tag v$pkgver; HOTROD_GIT=git+file:///path/to/checkout overrides the source (private forks)
cd packaging/arch && makepkg -si

# Any distribution: install into a prefix
DESTDIR=/tmp/stage cmake --install build --component hotrod
```

## Windows

Cross-compiled from Linux with MinGW-w64 GCC (Arch: `mingw-w64-gcc`; 14 or newer for C++26), into a
portable zip:

```sh
scripts/windows/build-deps.sh          # zlib + minimal static FFmpeg -> build-windows-deps/prefix (once, ~20 s)
cmake -S . -B build-windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake \
      -DCMAKE_BUILD_TYPE=Release
cmake --build build-windows            # -> build-windows/bin/hotrod.exe + SDL3.dll
cpack --config build-windows/CPackConfig.cmake   # -> dist/HotRod-<version>-windows-x64.zip
scripts/windows/build-installer.sh dist/HotRod-<version>-windows-x64.zip   # NSIS (makensis) -> ...-setup.exe
```

SDL3, glm, nlohmann-json, Vulkan-Headers and GoogleTest come from FetchContent. libstdc++, libgcc, winpthread,
zlib and FFmpeg are linked statically, so the zip holds only `hotrod.exe` and `SDL3.dll`. OpenGL and Vulkan
are loaded at run time (SDL / volk), so the game starts with either driver missing. The executable is a
GUI-subsystem program with an embedded manifest (UTF-8 code page, per-monitor DPI) and icon
(`packaging/windows/`); `--help` and `--version` print to the console it was started from.

Test under Wine with a private prefix (ctest runs the `.exe`s through Wine, set as the cross-compiling emulator;
`SDL_VIDEODRIVER` must not name a Linux driver):

```sh
export WINEPREFIX=~/.cache/hotrod-wine/prefix WINEDLLOVERRIDES=winemenubuilder.exe=d WINEDEBUG=-all
HR_DISPLAY=x11 scripts/test-private.sh build-windows env -u SDL_VIDEODRIVER ctest --test-dir build-windows -j6
```

On Windows, settings live in `%APPDATA%\hotrod\settings.json`; saves, logs and an imported CD in
`%LOCALAPPDATA%\hotrod\`. The original install under `<SystemDrive>\Program Files (x86)\ValuSoft\Canopy Games\`
is found automatically.

The setup (`packaging/windows/hotrod.nsi`) installs per user into `%LOCALAPPDATA%\Programs\Hot Rod` without
administrator rights, adds Start menu entries ("Hot Rod", "Hot Rod Launcher"), an optional desktop shortcut and an
entry under Settings → Apps. Its "Game files" page takes the CD image, an installed game folder or the CD and runs
`hotrod.exe --import-game` on it after installing (or leaves it to the first start). The uninstaller removes the
installed files by name and never touches saves, settings or imported game files. Unattended:
`setup.exe /S [/GAME=<iso|zip|folder>]`, `uninstall.exe /S`.

## Continuous integration

`.github/workflows/ci.yml`:

| Job | What |
|---|---|
| `ubuntu` | Ubuntu 24.04, GCC 14 and Clang 18: `cmake --preset ci`, build, `ctest --preset ci` |
| `arch` | `archlinux:latest` container, system GCC and packages |
| `appimage` | builds the AppImage, runs `--version`, uploads it as the `HotRod-AppImage` artifact |
| `deb` | builds the `.deb` with CPack, installs it with apt and runs `hotrod --version`; artifact `HotRod-deb` |
| `windows` | `archlinux:latest` container, MinGW-w64 cross build and Windows zip; artifact `HotRod-windows` |
| `windows-setup` | builds the NSIS setup `.exe` from that zip; artifact `HotRod-windows-setup` |
| `release` | on `v*` tags: publishes the AppImage, the `.deb`, the Windows zip and setup as a GitHub release |

No original game data exists in CI; every data-dependent test skips.

## Game data from the CD

`hotrod --import-game <iso|zip|cd-dir> [--game-dir dest]` (`src/install/`: native ZIP and ISO9660 readers, vendored
libunshield in `third_party/unshield/`) rebuilds the retail install layout
(InstallShield file groups → install folders: `Program Files` → root, `configs` → `cfg/`, `Candycoats` →
`Images/`, `Paint Shop` → `paintshop/`, `covers` → root (`menu/magazine/`), `Manual` → root, `ogg/`, `videos/`,
`modding/`, `web/` unchanged; the MPEG-4 codec and InstallShield engine files are skipped).
