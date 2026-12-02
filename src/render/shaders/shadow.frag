#version 450
// Sun shadow-map depth pass: only alpha-tested casters discard. Shared by both backends.
#ifdef VULKAN
#define BIND(s, b, g) set = s, binding = b
#else
#define BIND(s, b, g) binding = g
#endif

layout(std140, BIND(1, 0, 1)) uniform DrawUBO {
    mat4 model;
    mat4 normalMat;
    vec4 color;
    vec4 specular;
    vec4 params;
    ivec4 flags0;
    ivec4 flags1;
    vec4 params2;
} draw;

layout(BIND(1, 1, 0)) uniform sampler2D baseTex;

layout(location = 0) in vec2 vUv0;
layout(location = 1) in float vAlpha;

void main()
{
    if (draw.flags0.x != 0 && texture(baseTex, vUv0).a * vAlpha < draw.params.y)
        discard;
}
