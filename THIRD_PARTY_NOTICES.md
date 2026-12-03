# Third-party notices

This project (GPL-3.0-or-later) uses the following components. Their licenses permit combination with GPL-3.0.

| Component | Use | License | Where |
|---|---|---|---|
| [stb_image, stb_image_write, stb_vorbis](https://github.com/nothings/stb) (Sean Barrett) | image and Ogg Vorbis decoding, PNG writing | Public domain (Unlicense) or MIT | vendored in `third_party/stb/`; `stb_vorbis.c` carries local robustness fixes marked `hr:` |
| [SDL 3](https://libsdl.org) | windows, input, audio, dialogs | zlib | system library or fetched at build time; bundled in the AppImage; `SDL3.dll` in the Windows zip |
| [GLM](https://github.com/g-truc/glm) | math | MIT (Happy Bunny / MIT) | header-only, build time |
| [nlohmann/json](https://github.com/nlohmann/json) | settings, self-test scenarios | MIT | header-only, build time |
| [libunshield 1.6.2](https://github.com/twogood/unshield) (David Eriksson et al.), with the RSA Data Security, Inc. MD5 Message-Digest Algorithm (`md5/md5c.c`) | InstallShield cabinets of the original CD (`--import-game`) | MIT (`third_party/unshield/LICENSE`); MD5: RSA license in `md5/md5c.c` | vendored in `third_party/unshield/` (library sources only, unmodified) |
| [zlib](https://zlib.net) | `resource.rod` (ZIP) decompression | zlib | system library; statically linked into the Windows build |
| [FFmpeg](https://ffmpeg.org) (libavformat, libavcodec, libswscale, libavutil) | title video decoding (optional) | LGPL-2.1-or-later (GPL when built with GPL parts) | system library; bundled in the AppImage when present at build time; the Windows build statically links FFmpeg 7.1.1 configured with only the AVI demuxer and MS-MPEG4 decoders (LGPL, `scripts/windows/build-deps.sh` rebuilds it from the ffmpeg.org source) |
| [volk](https://github.com/zeux/volk) (Arseny Kapoulkine) | loads Vulkan at run time | MIT (`third_party/volk/LICENSE.md`) | vendored in `third_party/volk/` |
| [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers) | Vulkan renderer | Apache-2.0 / MIT | build time; the Vulkan loader is the system's, opened at run time |
| [MinGW-w64](https://www.mingw-w64.org) runtime, GCC libstdc++/libgcc | Windows build runtime | MinGW-w64 runtime licenses (ZPL/MIT/BSD), GPL-3.0 with the GCC Runtime Library Exception | statically linked into the Windows build |
| [GoogleTest](https://github.com/google/googletest) | tests only | BSD-3-Clause | not shipped |
| [linuxdeploy](https://github.com/linuxdeploy/linuxdeploy), AppImage runtime | AppImage packaging | MIT | build tool; the AppImage runtime is embedded in the AppImage |

## Original game

*Hot Rod: American Street Drag* (© 2003 Canopy Games / ValuSoft) and all its files are not part of this project,
not covered by its license and never distributed with it. You must supply them from your own copy.
