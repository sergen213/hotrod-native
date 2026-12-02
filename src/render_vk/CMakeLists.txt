# Vulkan 1.3 backend. Shaders are the GLSL 450 sources shared with the GL backend (src/render/shaders),
# compiled here with glslc -DVULKAN into SPIR-V word lists embedded in the library.
set(HR_VK_SHADER_DIR ${PROJECT_SOURCE_DIR}/src/render/shaders)
set(HR_VK_SPV_DIR ${CMAKE_CURRENT_BINARY_DIR}/spv)
file(MAKE_DIRECTORY ${HR_VK_SPV_DIR})
set(HR_VK_SPV)
foreach(stage scene.vert scene.frag shadow.vert shadow.frag sprite.vert sprite.frag)
    set(out ${HR_VK_SPV_DIR}/${stage}.spv.inc)
    add_custom_command(
        OUTPUT ${out}
        COMMAND ${HR_GLSLC} --target-env=vulkan1.3 -O -Werror -mfmt=num -MD -MF ${out}.d
                -o ${out} ${HR_VK_SHADER_DIR}/${stage}
        DEPENDS ${HR_VK_SHADER_DIR}/${stage}
        DEPFILE ${out}.d
        COMMENT "glslc ${stage} (Vulkan)"
        VERBATIM)
    list(APPEND HR_VK_SPV ${out})
endforeach()

add_library(hr_render_vk STATIC vk_renderer.cpp vk_alloc.cpp ${HR_VK_SPV})
target_include_directories(hr_render_vk PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
# Vulkan idiom `VkFooInfo ci{VK_STRUCTURE_TYPE_...}` zero-fills the rest on purpose.
target_compile_options(hr_render_vk PRIVATE -Wno-missing-field-initializers)
# hr_render provides canvas.h helpers (cyclic static dependency with hr_render is fine in CMake).
target_link_libraries(hr_render_vk PUBLIC hr_render_api PRIVATE hr_render Vulkan::Vulkan)
set_property(GLOBAL APPEND PROPERTY HR_TEST_LIBS hr_render_vk)
