// Vulkan 1.3 backend (dynamic rendering + synchronization2). Implements hr::render::IRenderer.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "render/renderer.h"

namespace hr::render::vk {

std::unique_ptr<IRenderer> createRenderer(SDL_Window* window, const InitOptions& opts, std::string& error);

// Number of validation-layer / debug-utils messages (warning or error severity) reported since process
// start. Tests and rendercompare assert this stays 0.
std::uint32_t validationMessageCount();

} // namespace hr::render::vk
