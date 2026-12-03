cmake_minimum_required(VERSION 3.30)

project(hotrod_native
    VERSION 0.4.1
    DESCRIPTION "Native Linux and Windows reimplementation of Hot Rod: American Street Drag (2003)"
    LANGUAGES C CXX)

# C++26 is a hard requirement (GCC >= 14 / Clang >= 18 with -std=c++26). Never downgrade.
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(HR_BUILD_TESTS "Build automated tests" ${PROJECT_IS_TOP_LEVEL})
option(HR_WERROR "Treat warnings as errors" ON)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
if(WIN32) # executables next to SDL3.dll
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()
include(HrDependencies)

add_compile_options(-Wall -Wextra)
if(HR_WERROR)
    add_compile_options(-Werror)
endif()
if(WIN32) # Windows 10+; windows.h without min/max macros
    add_compile_definitions(_WIN32_WINNT=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN)
    link_libraries(stdc++exp) # MinGW libstdc++ keeps std::print's console output there
endif()

add_subdirectory(third_party)
add_subdirectory(src)
add_subdirectory(tools)

if(HR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(HrPackaging) # install rules + CPack (.deb)
