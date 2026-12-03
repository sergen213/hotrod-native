# System packages first; FetchContent fallback keeps CI (Ubuntu) building without distro SDL3/glm.
include(FetchContent)

find_package(SDL3 CONFIG QUIET)
if(NOT SDL3_FOUND)
    FetchContent_Declare(SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-3.2.26 GIT_SHALLOW TRUE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(SDL3)
endif()

find_package(glm CONFIG QUIET)
if(NOT glm_FOUND)
    FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.1 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(glm)
endif()

find_package(nlohmann_json 3.11 CONFIG QUIET)
if(NOT nlohmann_json_FOUND)
    FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz SYSTEM)
    FetchContent_MakeAvailable(json)
endif()

find_package(ZLIB REQUIRED)
# Headers only: volk opens the Vulkan loader at runtime and SDL provides GL entry points.
find_package(Vulkan QUIET)
if(NOT TARGET Vulkan::Headers)
    FetchContent_Declare(VulkanHeaders GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
        GIT_TAG vulkan-sdk-1.4.363.0 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(VulkanHeaders)
endif()
find_program(HR_GLSLC glslc REQUIRED)
