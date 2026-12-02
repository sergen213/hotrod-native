# hr_race: drag race session (rules, AI, timing), HUD, cameras, effects, sounds, quick race and result screens.
file(GLOB HR_RACE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(hr_race STATIC ${HR_RACE_SOURCES})
target_include_directories(hr_race PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_race PUBLIC hr_physics hr_game hr_scene hr_audio hr_input hr_ui hr_core hr_render_api hr_net
    PRIVATE hr_devtools nlohmann_json::nlohmann_json SDL3::SDL3)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_race)
