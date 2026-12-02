# hr_render_api: header-only contract used by everything that draws.
add_library(hr_render_api INTERFACE)
target_include_directories(hr_render_api INTERFACE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(hr_render_api INTERFACE glm::glm SDL3::SDL3)

# hr_render: backend factory + backend-neutral helpers. Links both backends (defined in
# src/render_gl and src/render_vk, which only depend on hr_render_api).
file(GLOB HR_RENDER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(hr_render STATIC ${HR_RENDER_SOURCES})
target_link_libraries(hr_render PUBLIC hr_render_api)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_render)
