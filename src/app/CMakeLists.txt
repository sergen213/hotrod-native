add_executable(hotrod main.cpp)
target_link_libraries(hotrod PRIVATE hr_core hr_platform hr_devtools hr_audio)
# The backends are developed in parallel; build a renderer-less app until both exist.
if(TARGET hr_render AND TARGET hr_render_gl AND TARGET hr_render_vk)
    target_link_libraries(hotrod PRIVATE hr_render)
    target_compile_definitions(hotrod PRIVATE HR_HAVE_RENDERERS=1)
endif()
target_compile_definitions(hotrod PRIVATE HR_VERSION="${PROJECT_VERSION}")
