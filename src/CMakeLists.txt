# Each module owns src/<module>/CMakeLists.txt and defines target hr_<module>.
# Order matters only for target references at configure time (all are libraries; app last).
foreach(mod core install formats render render_gl render_vk platform audio media input physics game save net ui devtools scene race career_ui net_ui launcher)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${mod}/CMakeLists.txt)
        add_subdirectory(${mod})
    endif()
endforeach()
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt)
    add_subdirectory(app)
endif()
if(TARGET hr_render AND TARGET hr_render_gl AND TARGET hr_render_vk)
    target_link_libraries(hr_render PUBLIC hr_render_gl hr_render_vk)
endif()
