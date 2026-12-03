add_executable(hotrod main.cpp first_launch.cpp launcher_entry.cpp game_app.cpp session.cpp display_ops.cpp)
target_link_libraries(hotrod PRIVATE hr_core hr_install hr_platform hr_devtools hr_audio hr_scene hr_input hr_ui hr_save hr_game hr_race hr_career_ui hr_net_ui hr_launcher)
# The backends are developed in parallel; build a renderer-less app until both exist.
if(TARGET hr_render AND TARGET hr_render_gl AND TARGET hr_render_vk)
    target_link_libraries(hotrod PRIVATE hr_render)
    target_compile_definitions(hotrod PRIVATE HR_HAVE_RENDERERS=1)
endif()
target_compile_definitions(hotrod PRIVATE HR_VERSION="${PROJECT_VERSION}")
