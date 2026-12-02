// rendercompare: renders src/render/test_scene with each backend into a hidden window, writes PNGs and
// compares the backends. Exit 0 = rendered (and PSNR >= --min-psnr when two backends are compared).
//   rendercompare [--size 1024x576] [--out dir] [--backends opengl,vulkan] [--min-psnr 35] [--time 0]
//                 [--validation] [--frames 3] [--msaa 1]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <stb_image_write.h>

#include "render/renderer.h"
#include "render/test_scene.h"

namespace {

using namespace hr::render;

struct Image {
    std::string name;
    std::vector<std::uint8_t> rgba;
    int w = 0, h = 0;
    FrameStats stats;
};

bool renderWith(Backend b, int w, int h, float t, int frames, bool validation, int msaa, Image& out,
                std::string& err)
{
    InitOptions opts;
    opts.vsync = false; // hidden windows never get frame callbacks on Wayland
    opts.validation = validation;
    opts.msaaSamples = msaa;
    prepareWindowHints(b, opts);
    SDL_Window* win = SDL_CreateWindow("rendercompare", w, h, requiredWindowFlags(b) | SDL_WINDOW_HIDDEN);
    if (!win) {
        err = std::string("SDL_CreateWindow: ") + SDL_GetError();
        return false;
    }
    bool ok = false;
    {
        auto r = createRenderer(b, win, opts, err);
        if (r) {
            TestScene scene;
            if (scene.create(*r, err)) {
                ok = true;
                for (int i = 0; i < frames && ok; ++i) {
                    ok = scene.renderFrame(w, h, t);
                    SDL_Delay(20); // let the GPU retire the frame so timer queries report gpuMs
                }
                if (!ok)
                    err = "beginFrame refused the frame";
                else if (!r->readback(out.rgba, out.w, out.h) || out.w != w || out.h != h) {
                    ok = false;
                    err = "readback failed (" + std::to_string(out.w) + "x" + std::to_string(out.h) + ")";
                }
                out.stats = r->stats();
                std::printf("%s: %s | %s | draws %u tris %u gpu %.3f ms\n", std::string(backendName(b)).c_str(),
                            r->capabilities().deviceName.c_str(), r->capabilities().driverVersion.c_str(),
                            out.stats.drawCalls, out.stats.triangles, out.stats.gpuMs);
            }
        }
    }
    SDL_DestroyWindow(win);
    return ok;
}

} // namespace

int main(int argc, char** argv)
{
    int w = 1024, h = 576, frames = 3;
    float t = 0.0f, minPsnr = 35.0f;
    bool validation = false;
    int msaa = 1;
    std::string outDir = "rendercompare-out", backends = "opengl,vulkan";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--size") {
            if (std::sscanf(next().c_str(), "%dx%d", &w, &h) != 2 || w <= 0 || h <= 0) {
                std::fprintf(stderr, "bad --size\n");
                return 2;
            }
        } else if (a == "--out")
            outDir = next();
        else if (a == "--backends")
            backends = next();
        else if (a == "--min-psnr")
            minPsnr = std::strtof(next().c_str(), nullptr);
        else if (a == "--time")
            t = std::strtof(next().c_str(), nullptr);
        else if (a == "--msaa")
            msaa = std::max(1, std::atoi(next().c_str()));
        else if (a == "--frames")
            frames = std::max(1, std::atoi(next().c_str()));
        else if (a == "--validation") {
            validation = true;
            SDL_SetLogPriorities(SDL_LOG_PRIORITY_WARN); // surface GL debug warnings too
        }
        else {
            std::fprintf(stderr, "usage: %s [--size WxH] [--out dir] [--backends opengl,vulkan] [--min-psnr dB] "
                                 "[--time s] [--frames n] [--msaa n] [--validation]\n", argv[0]);
            return 2;
        }
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 3;
    }
    std::filesystem::create_directories(outDir);
    std::vector<Image> images;
    int rc = 0;
    for (const char* name : {"opengl", "vulkan"}) {
        if (backends.find(name) == std::string::npos)
            continue;
        const Backend b = std::string(name) == "opengl" ? Backend::OpenGL : Backend::Vulkan;
        Image img;
        img.name = name;
        std::string err;
        if (!renderWith(b, w, h, t, frames, validation, msaa, img, err)) {
            std::fprintf(stderr, "%s: FAILED: %s\n", name, err.c_str());
            rc = 1;
            continue;
        }
        const std::string path = outDir + "/" + name + ".png";
        stbi_write_png(path.c_str(), img.w, img.h, 4, img.rgba.data(), img.w * 4);
        std::printf("wrote %s\n", path.c_str());
        images.push_back(std::move(img));
    }
    SDL_Quit();

    if (images.size() == 2) {
        const Image &a = images[0], &b = images[1];
        double sse = 0;
        int maxDiff = 0;
        std::size_t over8 = 0;
        std::vector<std::uint8_t> diff(a.rgba.size());
        for (std::size_t p = 0; p < a.rgba.size(); p += 4) {
            int m = 0;
            for (int c = 0; c < 3; ++c) {
                const int d = std::abs(int(a.rgba[p + c]) - int(b.rgba[p + c]));
                sse += double(d) * d;
                m = std::max(m, d);
            }
            maxDiff = std::max(maxDiff, m);
            over8 += m > 8;
            const auto v = std::uint8_t(std::min(255, m * 8));
            diff[p] = diff[p + 1] = diff[p + 2] = v;
            diff[p + 3] = 255;
        }
        const double mse = sse / (double(a.w) * a.h * 3);
        const double rmse = std::sqrt(mse);
        const double psnr = mse > 0 ? 10.0 * std::log10(255.0 * 255.0 / mse) : 99.0;
        const std::string path = outDir + "/diff.png";
        stbi_write_png(path.c_str(), a.w, a.h, 4, diff.data(), a.w * 4);
        std::printf("%s vs %s: RMSE %.3f  PSNR %.2f dB  max-diff %d  pixels>8: %zu (%.3f%%)  (diff x8: %s)\n",
                    a.name.c_str(), b.name.c_str(), rmse, psnr, maxDiff, over8,
                    100.0 * double(over8) / (double(a.w) * a.h), path.c_str());
        if (psnr < minPsnr) {
            std::fprintf(stderr, "PSNR %.2f dB below tolerance %.2f dB\n", psnr, minPsnr);
            rc = 1;
        }
    }
    return rc;
}
