add_library(hr_ui STATIC
    keyboard.cpp
    painter.cpp
    text.cpp
    menu.cpp
    registry.cpp
    loading.cpp
    selftest_ops.cpp
    screens/basic.cpp
    screens/main.cpp
    screens/sound.cpp
    screens/controls.cpp
    screens/calibration.cpp
    screens/profile.cpp)
target_include_directories(hr_ui PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_ui PUBLIC hr_core hr_formats hr_render hr_save hr_game hr_input hr_audio hr_platform SDL3::SDL3
    PRIVATE hr_devtools nlohmann_json::nlohmann_json)
if(TARGET hr_media)
    target_link_libraries(hr_ui PRIVATE hr_media)
endif()
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_ui)
