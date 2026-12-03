# Install rules (component "hotrod") and CPack .deb settings. Only component "hotrod" is packaged, so libraries
# fetched by FetchContent (SDL3 on Ubuntu) do not leak their headers/CMake files into packages.
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DHR_BUILD_TESTS=OFF
#   cmake --build build && cpack --config build/CPackConfig.cmake -G DEB        (or: cmake --install build --component hotrod)
# Windows (cross build): portable folder zip with hotrod.exe, SDL3.dll and the docs:
#   cmake --build build-windows && cpack --config build-windows/CPackConfig.cmake
if(WIN32)
    if(TARGET hotrod)
        install(TARGETS hotrod RUNTIME DESTINATION . COMPONENT hotrod)
        install(FILES $<TARGET_FILE:SDL3::SDL3-shared> DESTINATION . COMPONENT hotrod)
    endif()
    install(FILES ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
        ${PROJECT_SOURCE_DIR}/README.md DESTINATION . COMPONENT hotrod)
    set(CPACK_PACKAGE_NAME HotRod)
    set(CPACK_PACKAGE_FILE_NAME HotRod-${PROJECT_VERSION}-windows-x64)
    set(CPACK_PACKAGE_DIRECTORY ${PROJECT_SOURCE_DIR}/dist)
    set(CPACK_STRIP_FILES ON)
    set(CPACK_COMPONENTS_ALL hotrod)
    set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
    set(CPACK_COMPONENTS_ALL_IN_ONE_PACKAGE ON)
    set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY ON)
    set(CPACK_GENERATOR ZIP)
    include(CPack)
    return()
endif()
include(GNUInstallDirs)

set(HR_APP_ID io.github.sergen213.HotRodNative)
set(HR_PKG_DIR ${PROJECT_SOURCE_DIR}/packaging)

if(TARGET hotrod)
    install(TARGETS hotrod RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT hotrod)
    # SDL3 built from source (no distro package, e.g. Ubuntu 24.04): ship it privately next to the game.
    if(TARGET SDL3-shared)
        get_target_property(_hr_sdl_imported SDL3-shared IMPORTED)
        if(NOT _hr_sdl_imported)
            set(HR_PRIVATE_LIBDIR ${CMAKE_INSTALL_LIBDIR}/hotrod)
            install(FILES $<TARGET_FILE:SDL3-shared> DESTINATION ${HR_PRIVATE_LIBDIR} RENAME $<TARGET_SONAME_FILE_NAME:SDL3-shared>
                COMPONENT hotrod)
            set_target_properties(hotrod PROPERTIES INSTALL_RPATH "$ORIGIN/../${HR_PRIVATE_LIBDIR}")
        endif()
    endif()
endif()
install(FILES ${HR_PKG_DIR}/${HR_APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications COMPONENT hotrod)
install(FILES ${HR_PKG_DIR}/${HR_APP_ID}.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    COMPONENT hotrod)
install(FILES ${HR_PKG_DIR}/${HR_APP_ID}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo COMPONENT hotrod)
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md ${PROJECT_SOURCE_DIR}/README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/hotrod-native COMPONENT hotrod)

# ---- CPack (.deb) -----------------------------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME hotrod-native)
set(CPACK_PACKAGE_VENDOR "Hot Rod native port contributors")
set(CPACK_PACKAGE_CONTACT "https://github.com/sergen213/hotrod-native/issues")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native reimplementation of Hot Rod: American Street Drag (needs the original game files)")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/sergen213/hotrod-native")
set(CPACK_RESOURCE_FILE_LICENSE ${PROJECT_SOURCE_DIR}/LICENSE)
set(CPACK_PACKAGE_DIRECTORY ${PROJECT_SOURCE_DIR}/dist)
set(CPACK_STRIP_FILES ON)
set(CPACK_COMPONENTS_ALL hotrod)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION games)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON) # libavcodec, libstdc++ ... from the binary (Vulkan/GL are opened at run time)
if(HR_PRIVATE_LIBDIR)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS ${CMAKE_BINARY_DIR}/_deps/sdl3-build)
endif()
# SDL3 loads its video/audio backends at run time; the GPU driver (ICD) is the user's.
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS
    "libvulkan1, libgl1, libx11-6, libxext6, libxcursor1, libxi6, libxrandr2, libxss1, libwayland-client0, libwayland-cursor0, libwayland-egl1, libxkbcommon0, libdecor-0-0, libpulse0 | libpipewire-0.3-0, mesa-vulkan-drivers | vulkan-icd, libgl1-mesa-dri")
set(CPACK_GENERATOR DEB)
include(CPack)
