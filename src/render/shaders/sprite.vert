#version 450
// 2D canvas sprites; positions arrive in window pixels (top-left origin). Shared by both backends.
#ifdef VULKAN
layout(push_constant) uniform SpritePC {
#else
layout(std140, binding = 2) uniform SpritePC {
#endif
    vec4 target; // x,y = render target size in pixels, z = 1 for alpha test (ref 0.5), w = 1 sharp filtering
} pc;

layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor; // RGBA8 UNORM

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vColor;

void main()
{
    vUv = inUv;
    vColor = inColor;
    gl_Position = vec4(inPos.x / pc.target.x * 2.0 - 1.0, 1.0 - inPos.y / pc.target.y * 2.0, 0.0, 1.0);
#ifdef VULKAN
    gl_Position.y = -gl_Position.y;
#endif
}
