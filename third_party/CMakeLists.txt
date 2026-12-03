# Header-only public-domain stb (image decode/encode, vorbis). Compiled once in hr_stb.
add_library(hr_stb STATIC stb_impl.c)
target_include_directories(hr_stb SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/stb)
target_compile_options(hr_stb PRIVATE -w)

# libunshield 1.6.2 (MIT, github.com/twogood/unshield, lib/ only): InstallShield cabinets of the original CD.
set(PROJECT_NAME unshield)
set(PROJECT_VERSION 1.6.2)
foreach(v HAVE_INTTYPES_H HAVE_STDBOOL_H HAVE_STDINT_H HAVE_STDLIB_H HAVE_STRINGS_H HAVE_STRING_H HAVE_SYS_STAT_H
          HAVE_SYS_TYPES_H HAVE_UNISTD_H HAVE_FNMATCH USE_OUR_OWN_MD5)
    set(${v} 1)
endforeach()
set(SIZE_FORMAT zi)
configure_file(unshield/unshield_config.h.in ${CMAKE_CURRENT_BINARY_DIR}/unshield/lib/unshield_config.h)
add_library(hr_unshield STATIC unshield/component.c unshield/converter.c unshield/directory.c unshield/file.c
    unshield/file_group.c unshield/helper.c unshield/libunshield.c unshield/log.c unshield/md5/md5c.c)
target_include_directories(hr_unshield SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/unshield
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/unshield)
target_compile_definitions(hr_unshield PRIVATE HAVE_CONFIG_H)
target_link_libraries(hr_unshield PRIVATE ZLIB::ZLIB)
target_compile_options(hr_unshield PRIVATE -w)
set_target_properties(hr_unshield PROPERTIES C_STANDARD 17) # K&R md5c.c: C23 () means (void)

# volk (MIT, github.com/zeux/volk): loads Vulkan at runtime, so the game starts on machines without a Vulkan driver.
add_library(hr_volk STATIC volk/volk.c)
target_include_directories(hr_volk SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/volk)
target_compile_definitions(hr_volk PUBLIC VK_NO_PROTOTYPES)
target_link_libraries(hr_volk PUBLIC Vulkan::Headers ${CMAKE_DL_LIBS})
target_compile_options(hr_volk PRIVATE -w)
