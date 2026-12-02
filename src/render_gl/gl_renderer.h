// OpenGL 4.5 core backend for hr::render::IRenderer (spec: docs/RENDERING.md).
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "render/renderer.h"

namespace hr::render::gl {

// Sets SDL GL attributes (4.5 core, debug context when opts.validation). Call before window creation.
void prepareWindowHints(const InitOptions& opts);
// Creates a context on an SDL_WINDOW_OPENGL window. Returns nullptr and fills error on failure.
std::unique_ptr<IRenderer> createRenderer(SDL_Window* window, const InitOptions& opts, std::string& error);

// Number of GL debug-output errors / undefined / deprecated-behaviour messages since process start (validation
// contexts only). Tests assert this stays 0.
std::uint32_t debugMessageCount();

} // namespace hr::render::gl
