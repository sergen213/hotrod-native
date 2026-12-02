add_library(hr_platform STATIC platform.cpp)
target_include_directories(hr_platform PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_platform PUBLIC hr_core SDL3::SDL3)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_platform)
