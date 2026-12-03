#version 450
// Sun shadow-map depth pass. Shared by both backends (Vulkan predefines VULKAN).
#ifdef VULKAN
#define BIND(s, b, g) set = s, binding = b
#else
#define BIND(s, b, g) binding = g
#endif

layout(std140, BIND(0, 0, 0)) uniform FrameUBO {
    mat4 view;
    mat4 proj;
    mat4 lightViewProj;
    vec4 cameraPos;
    vec4 ambient;
    vec4 sunDir;
    vec4 sunColor;
    vec4 fogColor;
    vec4 fogParams;
    vec4 shadowParams;
    ivec4 counts;
    vec4 pointPos[8];
    vec4 pointColor[8];
    vec4 tint;
    vec4 spotPos[16];
    vec4 spotDir[16];
    vec4 spotColor[16];
} frame;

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

layout(location = 0) in vec3 inPos;
layout(location = 2) in vec2 inUv0;
layout(location = 4) in vec4 inColor;

layout(location = 0) out vec2 vUv0;
layout(location = 1) out float vAlpha;

void main()
{
    vUv0 = inUv0;
    vAlpha = inColor.a * draw.color.a;
    gl_Position = frame.lightViewProj * draw.model * vec4(inPos, 1.0);
#ifdef VULKAN
    gl_Position.y = -gl_Position.y;
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
#endif
}
