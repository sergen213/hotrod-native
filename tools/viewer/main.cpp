// viewer: interactive / hidden model and level viewer built on hr_scene (scene::SceneView).
//   viewer [--game-dir D] [--renderer gl|vk] (--model cmx/CARA_01.CMX | --level levels/TRACK_01.LVL [--car CARA_01])
//          [--paint N] [--color r,g,b] [--gloss 0..3] [--rims Hub_01] [--disks] [--flames] [--brake]
//          [--camera orbit|start|end|chase|replayN] [--yaw deg] [--pitch deg] [--dist d] [--time s] [--lod n]
//          [--pkg FX_PEELOUTSMOKE_01_PKG.PKG] [--size WxH] [--frames n] [--screenshot out.png]
// --paint N: 0 = the CMX's stock CANDYCOAT_<CAR>_BODY00 texture, N > 0 = paint-shop decal N (paintshop/<CAR>/,
// name order); --gloss 0 = no paint job (rusty CandyCoat_<CAR>_Body.tga).
// Without --screenshot a window opens: left drag orbits, wheel zooms, Esc quits.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <SDL3/SDL.h>

#include "core/image.h"
#include "core/paths.h"
#include "core/vfs.h"
#include "render/renderer.h"
#include "scene/view.h"

namespace {

using namespace hr;

void usage()
{
    std::fprintf(stderr,
                 "usage: viewer [--game-dir D] [--renderer gl|vk] (--model CMX | --level LVL [--car NAME])\n"
                 "              [--paint N] [--color r,g,b] [--gloss 0..3] [--rims NAME] [--disks] [--flames] [--brake]\n"
                 "              [--camera orbit|start|end|chase|replayN] [--yaw deg] [--pitch deg] [--dist d]\n"
                 "              [--time s] [--lod n] [--pkg NAME.PKG] [--texture-detail high|low] [--size WxH]\n"
                 "              [--d3d-view M16] [--d3d-world M16] [--fov deg]\n"
                 "              [--frames n] [--screenshot PNG]\n");
}

} // namespace

int main(int argc, char** argv)
{
    std::optional<std::filesystem::path> gameDir;
    render::Backend backend = render::Backend::OpenGL;
    scene::ViewSpec spec;
    std::string screenshot;
    int frames = 3, width = 1024, height = 768;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        bool ok = true;
        if (a == "--game-dir") gameDir = next();
        else if (a == "--renderer") {
            const std::string b = next();
            if (b == "gl" || b == "opengl") backend = render::Backend::OpenGL;
            else if (b == "vk" || b == "vulkan") backend = render::Backend::Vulkan;
            else ok = false;
        } else if (a == "--model") spec.model = next();
        else if (a == "--level") spec.level = next();
        else if (a == "--car") spec.car = next();
        else if (a == "--rims") spec.rims = next();
        else if (a == "--camera") spec.camera = next();
        else if (a == "--pkg") spec.pkg = next();
        else if (a == "--screenshot") screenshot = next();
        else if (a == "--paint") spec.decal = std::atoi(next().c_str()) - 1;
        else if (a == "--gloss") spec.gloss = std::atoi(next().c_str());
        else if (a == "--lod") spec.lod = std::atoi(next().c_str());
        else if (a == "--frames") frames = std::max(1, std::atoi(next().c_str()));
        else if (a == "--yaw") spec.yaw = std::strtof(next().c_str(), nullptr);
        else if (a == "--pitch") spec.pitch = std::strtof(next().c_str(), nullptr);
        else if (a == "--dist") spec.dist = std::strtof(next().c_str(), nullptr);
        else if (a == "--time") spec.time = std::strtof(next().c_str(), nullptr);
        else if (a == "--disks") spec.disks = true;
        else if (a == "--flames") spec.flames = true;
        else if (a == "--brake") spec.brake = true;
        else if (a == "--texture-detail") spec.textureDetailLow = next() == "low";
        else if (a == "--bg") ok = std::sscanf(next().c_str(), "%f,%f,%f", &spec.background.r, &spec.background.g, &spec.background.b) == 3;
        else if (a == "--fov") spec.fovY = std::strtof(next().c_str(), nullptr);
        else if (a == "--d3d-view" || a == "--d3d-world") {
            // 16 numbers (any separators) as printed by apitrace for D3DTS_VIEW / the car's D3DTS_WORLD.
            const std::string s = next();
            float m[16];
            int n = 0;
            for (const char* p = s.c_str(); *p && n < 16;) {
                char* end = nullptr;
                const float f = std::strtof(p, &end);
                if (end == p) ++p;
                else {
                    m[n++] = f;
                    p = end;
                }
            }
            ok = n == 16;
            if (ok) (a == "--d3d-view" ? spec.cameraWorld : spec.carTransform) = scene::fromD3D(m, a == "--d3d-view");
        }
        else if (a == "--color") ok = std::sscanf(next().c_str(), "%f,%f,%f", &spec.color.r, &spec.color.g, &spec.color.b) == 3;
        else if (a == "--size") ok = std::sscanf(next().c_str(), "%dx%d", &width, &height) == 2 && width > 0 && height > 0;
        else ok = false;
        if (!ok) {
            usage();
            return 2;
        }
    }
    if (spec.model.empty() && spec.level.empty()) {
        usage();
        return 2;
    }
    const auto search = core::findGameDir(gameDir, std::nullopt);
    if (!search.found) {
        std::fprintf(stderr, "game data not found (--game-dir or HR_GAME_DIR)\n");
        return 3;
    }
    core::Vfs vfs;
    std::string err;
    if (!core::mountGameVfs(vfs, *search.found, {}, err)) {
        std::fprintf(stderr, "mount: %s\n", err.c_str());
        return 3;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 3;
    }
    const bool hidden = !screenshot.empty();
    render::InitOptions ro;
    ro.vsync = !hidden; // hidden windows never get frame callbacks on Wayland
    render::prepareWindowHints(backend, ro);
    SDL_Window* win = SDL_CreateWindow("hotrod viewer", width, height,
                                       render::requiredWindowFlags(backend) |
                                           (hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE));
    if (!win) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return 3;
    }
    int rc = 0;
    if (auto r = render::createRenderer(backend, win, ro, err)) {
        scene::SceneContext ctx(*r, vfs);
        auto view = scene::SceneView::create(ctx, spec, err);
        if (!view) {
            std::fprintf(stderr, "%s\n", err.c_str());
            rc = 1;
        } else if (hidden) {
            for (int i = 0; i < frames; ++i) view->renderFrame(*r, width, height);
            core::Image img;
            int w = 0, h = 0;
            if (!r->readback(img.rgba, w, h)) {
                std::fprintf(stderr, "readback failed\n");
                rc = 1;
            } else {
                img.width = static_cast<std::uint32_t>(w);
                img.height = static_cast<std::uint32_t>(h);
                if (!core::writePng(screenshot, img, err)) {
                    std::fprintf(stderr, "%s\n", err.c_str());
                    rc = 1;
                } else {
                    std::printf("wrote %s (%dx%d, %s)\n", screenshot.c_str(), w, h,
                                std::string(render::backendName(backend)).c_str());
                }
            }
        } else {
            bool run = true, drag = false;
            Uint64 last = SDL_GetTicksNS();
            while (run) {
                SDL_Event e;
                while (SDL_PollEvent(&e)) {
                    if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE)) run = false;
                    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) drag = true;
                    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) drag = false;
                    if (e.type == SDL_EVENT_MOUSE_MOTION && drag) view->orbitBy(-e.motion.xrel * 0.01f, e.motion.yrel * 0.01f);
                    if (e.type == SDL_EVENT_MOUSE_WHEEL) view->zoom(e.wheel.y > 0 ? 0.9f : 1.1f);
                    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) r->resize(e.window.data1, e.window.data2);
                }
                const Uint64 now = SDL_GetTicksNS();
                view->update(static_cast<double>(now - last) * 1e-9);
                last = now;
                int w = 0, h = 0;
                SDL_GetWindowSizeInPixels(win, &w, &h);
                view->renderFrame(*r, w, h);
            }
        }
    } else {
        std::fprintf(stderr, "renderer: %s\n", err.c_str());
        rc = 3;
    }
    SDL_DestroyWindow(win);
    SDL_Quit();
    return rc;
}
