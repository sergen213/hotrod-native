add_library(hr_game STATIC
    data.cpp
    profile.cpp
    career.cpp
    selftest_ops.cpp)
target_include_directories(hr_game PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_game PUBLIC hr_core hr_physics PRIVATE hr_devtools)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_game)
