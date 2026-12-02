// LVL/PKG levels (formats/level.cpp) and the Ipion compact surface; first byte selects the entry point.
#include "formats/level.h"
#include "fuzz_common.h"

using namespace hr::formats;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    if (size < 1) return 0;
    std::string err;
    const auto in = hr::fuzz::bytes(data + 1, size - 1);
    if (data[0] & 1) {
        (void)level::parseCompactSurface(in, err);
        return 0;
    }
    auto lvl = level::parse(in, err);
    if (!lvl) return 0;
    (void)level::trackInfo(*lvl, "TRACK_01");
    for (const auto& p : lvl->physicsObjects) (void)level::collisionTriangles(p);
    for (const auto& c : lvl->clips) (void)c.pointInfo({1, 2, 3});
    for (const auto& m : lvl->scene.meshes) (void)cmx::buildRenderMesh(lvl->scene, m);
    return 0;
}
