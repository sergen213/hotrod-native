# Launcher window (hotrod --launcher): settings/graphics/audio/controller/saves through IRenderer.
add_library(hr_launcher STATIC model.cpp launcher.cpp game_screens.cpp selftest_ops.cpp)
target_include_directories(hr_launcher PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_launcher PUBLIC hr_core hr_install hr_formats hr_render_api hr_ui hr_save hr_input hr_platform SDL3::SDL3
    PRIVATE hr_render hr_devtools nlohmann_json::nlohmann_json)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_launcher)
