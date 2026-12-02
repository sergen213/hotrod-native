# hr_render_gl: OpenGL 4.5 core backend. Shaders are the shared GLSL in src/render/shaders, embedded as strings.
set(HR_SHADER_DIR ${PROJECT_SOURCE_DIR}/src/render/shaders)
set(HR_GL_SHADERS scene.vert scene.frag shadow.vert shadow.frag sprite.vert sprite.frag)
list(TRANSFORM HR_GL_SHADERS PREPEND ${HR_SHADER_DIR}/ OUTPUT_VARIABLE HR_GL_SHADER_PATHS)
set(HR_GL_SHADER_CPP ${CMAKE_CURRENT_BINARY_DIR}/gl_shaders.cpp)
add_custom_command(
    OUTPUT ${HR_GL_SHADER_CPP}
    COMMAND ${CMAKE_COMMAND} -DOUT=${HR_GL_SHADER_CPP} -DDIR=${HR_SHADER_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/embed_shaders.cmake
    DEPENDS ${HR_GL_SHADER_PATHS} ${CMAKE_CURRENT_SOURCE_DIR}/embed_shaders.cmake
    COMMENT "Embedding GLSL shaders for OpenGL"
    VERBATIM)

add_library(hr_render_gl STATIC gl_renderer.cpp ${HR_GL_SHADER_CPP})
target_include_directories(hr_render_gl PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(hr_render_gl PUBLIC hr_render_api PRIVATE hr_render OpenGL::OpenGL)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_render_gl)
