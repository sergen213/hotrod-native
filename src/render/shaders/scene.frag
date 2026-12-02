#version 450
// Shared by both backends (Vulkan: glslc --target-env=vulkan1.3 predefines VULKAN).
// Equations are specified in docs/RENDERING.md; keep both in sync.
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

layout(BIND(1, 1, 0)) uniform sampler2D baseTex;
layout(BIND(1, 2, 1)) uniform sampler2D secondTex;
layout(BIND(1, 3, 2)) uniform sampler2D envTex;
layout(BIND(0, 1, 3)) uniform sampler2DShadow shadowMap;

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv0;
layout(location = 3) in vec2 vUv1;
layout(location = 4) in vec4 vColor;
layout(location = 5) in float vViewDepth;
layout(location = 6) in vec2 vEnvUv;

layout(location = 0) out vec4 outColor;

const int BLEND_ADDITIVE = 3;
const int BLEND_MODULATE = 4;

float sunShadow(vec3 N, vec3 L)
{
    if (frame.sunColor.w < 0.5 || draw.flags1.w == 0)
        return 1.0;
    vec4 c = frame.lightViewProj * vec4(vWorld, 1.0);
    vec3 p = c.xyz / c.w * 0.5 + 0.5;
#ifdef VULKAN
    p.y = 1.0 - p.y; // the shadow pass was rasterised with the Vulkan y flip
#endif
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0))))
        return 1.0;
    float bias = frame.shadowParams.y + frame.shadowParams.z * (1.0 - clamp(dot(N, L), 0.0, 1.0));
    float texel = frame.shadowParams.x;
    float s = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            s += textureLod(shadowMap, vec3(p.xy + vec2(x, y) * texel, p.z - bias), 0.0);
    return s / 9.0;
}

// D3D8 mip selection (Material::mipFilter): Point = nearest level of lod + bias, None = one fixed level;
// both clamped to minMipLevel (D3DTSS_MAXMIPLEVEL). Linear = the sampler's own trilinear filtering.
vec4 sampleMip(sampler2D t, vec2 uv)
{
    int mode = int(draw.params2.z + 0.5);
    if (mode == 0)
        return texture(t, uv);
    float lod = draw.params2.y;
    if (mode == 1)
        lod = max(floor(textureQueryLod(t, uv).y + draw.params2.x + 0.5), lod);
    return textureLod(t, uv, lod);
}

void main()
{
    vec4 tex = sampleMip(baseTex, vUv0) * draw.color;
    vec4 base = tex * vColor;
    if (draw.flags1.x != 0) {
        vec4 s = sampleMip(secondTex, vUv1);
        if (draw.flags1.y == 0)
            tex *= s;
        if (draw.flags1.y != 0)
            base.rgb = mix(base.rgb, s.rgb, s.a);
        else
            base *= s;
    }
    if (draw.flags0.x != 0 && base.a < draw.params.y)
        discard;

    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing)
        N = -N;
    vec3 V = normalize(frame.cameraPos.xyz - vWorld);
    vec3 rgb = base.rgb;

    if (draw.flags0.y != 0) {
        vec3 L = -frame.sunDir.xyz;
        float ndl = dot(N, L);
        float power = max(draw.specular.w, 1.0);
        vec3 diffuse = frame.ambient.rgb;
        vec3 spec = vec3(0.0);
        if (ndl > 0.0) {
            float sh = sunShadow(N, L);
            diffuse += frame.sunColor.rgb * ndl * sh;
            spec += frame.sunColor.rgb * pow(max(dot(N, normalize(L + V)), 0.0), power) * sh;
        }
        for (int i = 0; i < frame.counts.x; ++i) {
            vec3 d = frame.pointPos[i].xyz - vWorld;
            float dist = length(d);
            vec3 Lp = d / max(dist, 1e-4);
            float att = clamp(1.0 - dist / frame.pointPos[i].w, 0.0, 1.0);
            att *= att;
            float nl = dot(N, Lp);
            if (nl > 0.0) {
                diffuse += frame.pointColor[i].rgb * att * nl;
                spec += frame.pointColor[i].rgb * att * pow(max(dot(N, normalize(Lp + V)), 0.0), power);
            }
        }
        if (draw.params2.w > 0.5) // pre-lit + lights: emissive = diffuse = vertex colour, no ambient
            rgb = tex.rgb * min(vColor.rgb * (vec3(1.0) + diffuse - frame.ambient.rgb), vec3(1.0));
        else
            rgb = rgb * min(diffuse, vec3(1.0));
        rgb += draw.specular.rgb * spec;
    }

    if (draw.flags1.z != 0) {
        vec3 R = mat3(frame.view) * reflect(-V, N);
        if (draw.params.z > 0.5) {
            // D3D camera-space reflection vector (per vertex, vEnvUv) used directly as (u, v); the sampler wraps.
            rgb = mix(rgb, textureLod(envTex, vEnvUv, 0.0).rgb, draw.params.x);
        } else {
            // Sphere map lookup with the view-space reflection vector (classic GL_SPHERE_MAP, v = 0 at top).
            float m = max(2.0 * sqrt(R.x * R.x + R.y * R.y + (R.z + 1.0) * (R.z + 1.0)), 1e-5);
            vec2 euv = vec2(R.x / m + 0.5, 0.5 - R.y / m);
            rgb += textureLod(envTex, euv, 0.0).rgb * draw.params.x;
        }
    }

    if (draw.flags0.z != 0 && frame.fogParams.z > 0.5) {
        float f = clamp((frame.fogParams.y - vViewDepth) / (frame.fogParams.y - frame.fogParams.x), 0.0, 1.0);
        if (draw.flags0.w == BLEND_ADDITIVE)
            rgb *= f;
        else if (draw.flags0.w == BLEND_MODULATE)
            rgb = mix(vec3(1.0), rgb, f);
        else
            rgb = mix(frame.fogColor.rgb, rgb, f);
    }
    outColor = vec4(rgb, base.a);
}
