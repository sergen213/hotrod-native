// CMX chunk stream: container, param blocks, animation keys, typed scene and render-mesh expansion.
#include "formats/cmx.h"
#include "fuzz_common.h"

using namespace hr::formats;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    std::string err;
    auto file = cmx::parse(hr::fuzz::bytes(data, size), err);
    if (!file) return 0;
    for (const auto& c : file->chunks)
        if (c.params)
            for (const auto& f : c.params->fields) {
                (void)f.asDouble();
                (void)f.asVec4();
                (void)f.asString();
                (void)f.uintArray();
                (void)f.vec2Array();
                (void)f.vec3Array();
                (void)f.vec4Array();
                (void)f.ivec3Array();
                (void)f.pointerTargets();
            }
    auto scene = cmx::buildScene(*file, err);
    if (!scene) return 0;
    for (const auto& m : scene->meshes) (void)cmx::buildRenderMesh(*scene, m);
    for (int i = 0; i < int(scene->nodes.size()); ++i) {
        (void)scene->worldTransform(i);
        (void)cmx::sampleNode(scene->nodes[std::size_t(i)], 0.5);
    }
    return 0;
}
