add_library(hr_devtools STATIC selftest.cpp)
target_include_directories(hr_devtools PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_devtools PUBLIC hr_core hr_render_api nlohmann_json::nlohmann_json PRIVATE ZLIB::ZLIB)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_devtools)
