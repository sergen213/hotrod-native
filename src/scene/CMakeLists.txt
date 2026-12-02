# hr_scene: CMX/LVL/PKG -> IRenderer (textures, models, cars, levels, cameras, animation, particles).
file(GLOB HR_SCENE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(hr_scene STATIC ${HR_SCENE_SOURCES})
target_include_directories(hr_scene PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_scene PUBLIC hr_formats hr_core hr_render_api hr_devtools)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_scene)
