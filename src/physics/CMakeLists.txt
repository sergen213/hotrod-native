add_library(hr_physics STATIC
    stats.cpp
    vehicle.cpp)
target_include_directories(hr_physics PUBLIC ${PROJECT_SOURCE_DIR}/src)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_physics)
