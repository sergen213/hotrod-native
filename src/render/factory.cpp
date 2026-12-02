#include "render/renderer.h"

#include <SDL3/SDL_video.h>

#include "render_gl/gl_renderer.h"
#include "render_vk/vk_renderer.h"

namespace hr::render {

std::string_view backendName(Backend b)
{
    return b == Backend::OpenGL ? "opengl" : "vulkan";
}

std::uint64_t requiredWindowFlags(Backend b)
{
    return b == Backend::OpenGL ? SDL_WINDOW_OPENGL : SDL_WINDOW_VULKAN;
}

void prepareWindowHints(Backend b, const InitOptions& opts)
{
    if (b == Backend::OpenGL)
        gl::prepareWindowHints(opts);
}

std::unique_ptr<IRenderer> createRenderer(Backend b, SDL_Window* window, const InitOptions& opts,
                                          std::string& error)
{
    return b == Backend::OpenGL ? gl::createRenderer(window, opts, error)
                                : vk::createRenderer(window, opts, error);
}

} // namespace hr::render
