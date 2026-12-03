# Cross-compile for 64-bit Windows with MinGW-w64 (UCRT) from Linux.
#   scripts/windows/build-deps.sh            # zlib + FFmpeg into build-windows-deps/prefix (once)
#   cmake -S . -B build-windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake
# HR_WIN_DEPS (env) overrides the dependency prefix.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(_hr_triple x86_64-w64-mingw32)
set(CMAKE_C_COMPILER ${_hr_triple}-gcc)
set(CMAKE_CXX_COMPILER ${_hr_triple}-g++)
set(CMAKE_RC_COMPILER ${_hr_triple}-windres)

if(DEFINED ENV{HR_WIN_DEPS})
    set(HR_WIN_DEPS $ENV{HR_WIN_DEPS})
else()
    get_filename_component(HR_WIN_DEPS ${CMAKE_CURRENT_LIST_DIR}/../../build-windows-deps/prefix ABSOLUTE)
endif()

set(CMAKE_FIND_ROOT_PATH /usr/${_hr_triple} ${HR_WIN_DEPS})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER) # glslc, pkg-config run on the host
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

set(ENV{PKG_CONFIG_LIBDIR} ${HR_WIN_DEPS}/lib/pkgconfig)
set(ENV{PKG_CONFIG_PATH} "")

# ctest runs the tests through Wine; set WINEPREFIX to keep them out of ~/.wine.
find_program(HR_WINE wine)
if(HR_WINE)
    set(CMAKE_CROSSCOMPILING_EMULATOR ${HR_WINE})
endif()

# No libstdc++/libgcc/winpthread DLLs to ship.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-static-libgcc -static-libstdc++")
