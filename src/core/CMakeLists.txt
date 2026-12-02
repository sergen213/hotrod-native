add_library(hr_core STATIC
    vfs.cpp
    log.cpp
    ini.cpp
    image.cpp
    paths.cpp
    settings.cpp)
target_include_directories(hr_core PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_core PUBLIC nlohmann_json::nlohmann_json PRIVATE ZLIB::ZLIB PUBLIC hr_stb)
target_compile_definitions(hr_core PRIVATE HR_VERSION="${PROJECT_VERSION}")
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_core)
