#version 450
// 2D canvas sprites. Shared by both backends (Vulkan predefines VULKAN).
#ifdef VULKAN
#define BIND(s, b, g) set = s, binding = b
layout(push_constant) uniform SpritePC {
#else
#define BIND(s, b, g) binding = g
layout(std140, binding = 2) uniform SpritePC {
#endif
    vec4 target;
} pc;

layout(BIND(1, 1, 0)) uniform sampler2D tex;

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vColor;

layout(location = 0) out vec4 outColor;

void main()
{
    vec2 uv = vUv;
    if (pc.target.w > 0.5) { // sharp bilinear: nearest texel centres, linear only across the 1-pixel seam between texels
        vec2 size = vec2(textureSize(tex, 0));
        vec2 t = uv * size;
        vec2 seam = floor(t + 0.5);
        t = seam + clamp((t - seam) / max(fwidth(t), vec2(1e-5)), -0.5, 0.5);
        uv = t / size;
    }
    vec4 c = texture(tex, uv) * vColor;
    if (pc.target.z > 0.5 && c.a < 0.5)
        discard;
    outColor = c;
}
