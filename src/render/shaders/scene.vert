#version 450
// Shared by both backends: OpenGL compiles it as-is, Vulkan with glslc --target-env=vulkan1.3
// (which predefines VULKAN). Math is in GL clip conventions; the VULKAN block adapts clip space.
// Equations/layouts: docs/RENDERING.md.
#ifdef VULKAN
#define BIND(s, b, g) set = s, binding = b
#else
#define BIND(s, b, g) binding = g
#endif

layout(std140, BIND(0, 0, 0)) uniform FrameUBO {
    mat4 view;
    mat4 proj;
    mat4 lightViewProj;
    vec4 cameraPos;    // xyz
    vec4 ambient;      // rgb
    vec4 sunDir;       // xyz normalised, pointing away from the light
    vec4 sunColor;     // rgb, w = 1 when the shadow map is valid
    vec4 fogColor;     // rgb
    vec4 fogParams;    // x start, y end, z = 1 when fog enabled (end > start)
    vec4 shadowParams; // x 1/shadowMapSize, y constant bias, z slope bias (map depth), w normal offset (world)
    ivec4 counts;      // x number of point lights (<= 8), y spot lights (<= 4)
    vec4 pointPos[8];  // xyz position, w range
    vec4 pointColor[8];
    vec4 tint;         // rgb time-of-day tint of pre-lit colours, w shadow strength on pre-lit receivers
    vec4 spotPos[16];   // xyz position, w range
    vec4 spotDir[16];   // xyz direction, w cos outer
    vec4 spotColor[16]; // rgb, w cos inner
} frame;

layout(std140, BIND(1, 0, 1)) uniform DrawUBO {
    mat4 model;
    mat4 normalMat;  // transpose(inverse(model)), upper 3x3 used
    vec4 color;
    vec4 specular;   // rgb colour, w power
    vec4 params;     // x envAmount, y alphaRef, z 1 = ReflectionLerp env mapping
    ivec4 flags0;    // x alphaTest, y lit, z fog, w BlendMode
    ivec4 flags1;    // x hasSecond, y decalBlend, z hasEnv, w receiveShadow
    vec4 params2;    // mipBias, minMipLevel, mipFilter (0 Linear, 1 Point, 2 None), vertexColorLit
} draw;

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv0;
layout(location = 3) in vec2 inUv1;
layout(location = 4) in vec4 inColor; // RGBA8 UNORM

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUv0;
layout(location = 3) out vec2 vUv1;
layout(location = 4) out vec4 vColor;
layout(location = 5) out float vViewDepth;
layout(location = 6) out vec2 vEnvUv; // ReflectionLerp: per-vertex camera-space reflection (D3D TCI), xy

void main()
{
    vec4 world = draw.model * vec4(inPos, 1.0);
    vec4 viewPos = frame.view * world;
    vWorld = world.xyz;
    vNormal = mat3(draw.normalMat) * inNormal;
    vUv0 = inUv0;
    vUv1 = inUv1;
    vColor = inColor;
    vViewDepth = -viewPos.z;
    // D3D computes TCI_CAMERASPACEREFLECTIONVECTOR per vertex and interpolates the coordinates.
    vec3 n = normalize(vNormal);
    vec3 r = mat3(frame.view) * reflect(normalize(world.xyz - frame.cameraPos.xyz), n);
    vEnvUv = r.xy;
    gl_Position = frame.proj * viewPos;
#ifdef VULKAN
    gl_Position.y = -gl_Position.y;
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
#endif
}
