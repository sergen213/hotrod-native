add_library(hr_input STATIC
    actions.cpp
    input_system.cpp
    classic.cpp
    selftest_ops.cpp)
target_include_directories(hr_input PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_input PUBLIC hr_core SDL3::SDL3 PRIVATE hr_devtools nlohmann_json::nlohmann_json)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_input)
