// OpenGL 4.5 core backend (DSA). Spec: docs/RENDERING.md. Shading lives in the shared GLSL
// (src/render/shaders), uniform contents and draw order in src/render/shader_interface.
#include "render_gl/gl_renderer.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <map>
#include <vector>

#include <GL/glcorearb.h>
#include <SDL3/SDL.h>

#include "render/canvas.h"
#include "render/shader_interface.h"

extern const char* const hr_gl_shader_scene_vert;
extern const char* const hr_gl_shader_scene_frag;
extern const char* const hr_gl_shader_shadow_vert;
extern const char* const hr_gl_shader_shadow_frag;
extern const char* const hr_gl_shader_sprite_vert;
extern const char* const hr_gl_shader_sprite_frag;

#ifndef GL_TEXTURE_MAX_ANISOTROPY
#define GL_TEXTURE_MAX_ANISOTROPY 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY 0x84FF
#endif

namespace hr::render::gl {
namespace {

#define HR_GL_FN(type, name) type name = nullptr;
#include "gl_functions.inc"
#undef HR_GL_FN

// Returns the first entry point the current context lacks, or nullptr.
const char* loadGlFunctions()
{
    const char* missing = nullptr;
#define HR_GL_FN(type, name) \
    if (!(name = reinterpret_cast<type>(SDL_GL_GetProcAddress(#name))) && !missing) missing = #name;
#include "gl_functions.inc"
#undef HR_GL_FN
    return missing;
}

constexpr GLuint kUboFrame = 0, kUboDraw = 1, kUboSprite = 2;
constexpr GLuint kUnitBase = 0, kUnitSecond = 1, kUnitEnv = 2, kUnitShadow = 3;
constexpr int kTimerQueries = 4;

struct GlTexture {
    GLuint id = 0;
    std::uint32_t w = 0, h = 0, levels = 1;
    GLuint iso = 0; // sampler object with the same filtering minus anisotropy; 0 = the texture is isotropic
};

struct GlMesh {
    GLuint vao = 0, vbo = 0, ibo = 0;
    std::uint32_t vertexCount = 0, indexCount = 0;
    GLenum mode = GL_TRIANGLES;
    GLenum usage = GL_STATIC_DRAW;
};

struct SpriteBatch {
    std::uint32_t first = 0, count = 0;
    TextureHandle texture = 0;
    BlendMode blend = BlendMode::AlphaBlend;
};

std::atomic<std::uint32_t> g_debugMessages{0};

void APIENTRY debugCallback(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* msg, const void*)
{
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION)
        return;
    if (type == GL_DEBUG_TYPE_ERROR || type == GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR || type == GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR)
        ++g_debugMessages;
    SDL_LogMessage(SDL_LOG_CATEGORY_RENDER,
                   type == GL_DEBUG_TYPE_ERROR ? SDL_LOG_PRIORITY_ERROR : SDL_LOG_PRIORITY_WARN, "GL: %s", msg);
}

GLuint compileProgram(const char* vs, const char* fs, std::string& error)
{
    auto stage = [&](GLenum type, const char* src) -> GLuint {
        const GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[4096] = {};
            glGetShaderInfoLog(s, sizeof log, nullptr, log);
            error += std::string("GLSL compile error: ") + log;
            glDeleteShader(s);
            return 0;
        }
        return s;
    };
    const GLuint v = stage(GL_VERTEX_SHADER, vs), f = stage(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) {
        glDeleteShader(v);
        glDeleteShader(f);
        return 0;
    }
    const GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096] = {};
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        error += std::string("GLSL link error: ") + log;
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

GLenum glWrap(Wrap w)
{
    return w == Wrap::Clamp ? GL_CLAMP_TO_EDGE : w == Wrap::Mirror ? GL_MIRRORED_REPEAT : GL_REPEAT;
}

GLenum glTopology(PrimitiveTopology t)
{
    return t == PrimitiveTopology::TriangleStrip ? GL_TRIANGLE_STRIP
         : t == PrimitiveTopology::Lines         ? GL_LINES
                                                 : GL_TRIANGLES;
}

void applyBlend(BlendMode b)
{
    switch (b) {
    case BlendMode::Opaque:
    case BlendMode::AlphaTest: glDisable(GL_BLEND); return;
    case BlendMode::AlphaBlend: glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); break;
    case BlendMode::Additive: glBlendFunc(GL_SRC_ALPHA, GL_ONE); break;
    case BlendMode::Modulate: glBlendFunc(GL_DST_COLOR, GL_ZERO); break;
    }
    glEnable(GL_BLEND);
}

class GlRenderer final : public IRenderer {
public:
    GlRenderer(SDL_Window* window, const InitOptions& opts) : window_(window), opts_(opts) {}
    ~GlRenderer() override;

    bool init(std::string& error);

    Backend backend() const override { return Backend::OpenGL; }
    const Capabilities& capabilities() const override { return caps_; }

    TextureHandle createTexture(const TextureDesc& desc) override;
    void updateTexture(TextureHandle h, std::span<const std::uint8_t> rgba) override;
    void destroyTexture(TextureHandle h) override;
    MeshHandle createMesh(const MeshDesc& desc) override;
    void updateMesh(MeshHandle h, std::span<const Vertex> vertices, std::span<const std::uint32_t> indices) override;
    void destroyMesh(MeshHandle h) override;

    bool beginFrame(const glm::vec4& clearColor) override;
    void setViewport(const Rect& r) override;
    void setScene(const SceneParams& p) override;
    void draw(const DrawItem& item) override;
    void setCanvas(glm::vec2 canvasSize, const Rect& windowRect) override;
    void sprite(const Sprite& s) override;
    void endFrame() override;
    bool readback(std::vector<std::uint8_t>& rgba, int& width, int& height) override;
    void resize(int width, int height) override;
    void setVsync(bool on) override;
    FrameStats stats() const override { return lastStats_; }
    bool deviceLost() const override { return lost_; }

private:
    void flush();
    void flushScene();
    void flushSprites();
    bool ensureTargets(int w, int h);
    void destroyTargets();
    void bindMainTarget();
    void setScissorRect(const Rect& r) const; // window pixels, top-left origin
    void drawMesh(const DrawItem& item);
    GLuint textureId(TextureHandle h) const;
    // Binds texture + sampler to a unit; aniso=false samples an anisotropic texture through its isotropic sampler.
    void bindTexture(GLuint unit, TextureHandle h, bool aniso) const;
    void uploadMesh(GlMesh& m, std::span<const Vertex> v, std::span<const std::uint32_t> i);

    SDL_Window* window_;
    InitOptions opts_;
    SDL_GLContext ctx_ = nullptr;
    Capabilities caps_;

    GLuint sceneProg_ = 0, shadowProg_ = 0, spriteProg_ = 0;
    GLuint whiteTex_ = 0;
    GLuint frameUbo_ = 0, drawUbo_ = 0, spriteUbo_ = 0;
    GLint uboAlign_ = 256;

    // Offscreen targets: colourTex_/depthRb_ on fbo_; msaa adds msFbo_ resolved into fbo_ at endFrame.
    int width_ = 0, height_ = 0;
    GLuint fbo_ = 0, colorTex_ = 0, depthRb_ = 0;
    GLuint msFbo_ = 0, msColorRb_ = 0, msDepthRb_ = 0;
    GLuint shadowFbo_ = 0, shadowTex_ = 0;

    GLuint spriteVao_ = 0, spriteVbo_ = 0;
    std::array<GLuint, kTimerQueries> queries_{};
    std::array<bool, kTimerQueries> queryPending_{};
    int queryIndex_ = 0;
    double lastGpuMs_ = -1.0;

    std::vector<GlTexture> textures_;
    std::map<std::uint32_t, GLuint> isoSamplers_; // by mag filter / wrap
    std::vector<GlMesh> meshes_;
    std::vector<std::uint32_t> freeTextures_, freeMeshes_;

    enum class Pass { None, Scene, Sprites } pass_ = Pass::None;
    bool inFrame_ = false;
    SceneParams scene_;
    Rect viewport_;
    std::vector<DrawItem> queue_;
    std::vector<std::uint8_t> drawData_;
    glm::vec2 canvasSize_{800, 600};
    Rect canvasRect_;
    std::vector<SpriteVertex> spriteVerts_;
    std::vector<SpriteBatch> spriteBatches_;
    FrameStats stats_, lastStats_;
    bool hasFrame_ = false;
    bool robust_ = false; // context created with LOSE_CONTEXT_ON_RESET: glGetGraphicsResetStatus is meaningful
    bool lost_ = false;
};

bool GlRenderer::init(std::string& error)
{
    // Robust context first (GPU resets become detectable); drivers without robustness get a plain one.
    const int flags = opts_.validation ? SDL_GL_CONTEXT_DEBUG_FLAG : 0;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, flags | SDL_GL_CONTEXT_ROBUST_ACCESS_FLAG);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_RESET_NOTIFICATION, SDL_GL_CONTEXT_RESET_LOSE_CONTEXT);
    ctx_ = SDL_GL_CreateContext(window_);
    robust_ = ctx_ != nullptr;
    if (!ctx_) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, flags);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_RESET_NOTIFICATION, SDL_GL_CONTEXT_RESET_NO_NOTIFICATION);
        ctx_ = SDL_GL_CreateContext(window_);
    }
    if (!ctx_) {
        error = std::string("SDL_GL_CreateContext: ") + SDL_GetError();
        return false;
    }
    SDL_GL_MakeCurrent(window_, ctx_);
    const char* missingFn = loadGlFunctions();
    if (!glGetIntegerv) {
        error = "OpenGL: glGetIntegerv not found";
        return false;
    }
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    if (major * 10 + minor < 45) {
        error = "OpenGL 4.5 core required, got " + std::to_string(major) + "." + std::to_string(minor);
        return false;
    }
    if (missingFn) {
        error = std::string("OpenGL: driver lacks ") + missingFn;
        return false;
    }
    caps_.deviceName = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    caps_.driverVersion = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    GLint maxTex = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    caps_.maxTextureSize = std::uint32_t(maxTex);
    bool aniso = major * 10 + minor >= 46;
    GLint extCount = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &extCount);
    for (GLint i = 0; i < extCount && !aniso; ++i) {
        const char* e = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, GLuint(i)));
        aniso = !std::strcmp(e, "GL_ARB_texture_filter_anisotropic") || !std::strcmp(e, "GL_EXT_texture_filter_anisotropic");
    }
    if (aniso)
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &caps_.maxAnisotropy);

    if (opts_.validation) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(debugCallback, nullptr);
    }
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &uboAlign_);
    SDL_GL_SetSwapInterval(opts_.vsync ? 1 : 0);

    sceneProg_ = compileProgram(hr_gl_shader_scene_vert, hr_gl_shader_scene_frag, error);
    shadowProg_ = compileProgram(hr_gl_shader_shadow_vert, hr_gl_shader_shadow_frag, error);
    spriteProg_ = compileProgram(hr_gl_shader_sprite_vert, hr_gl_shader_sprite_frag, error);
    if (!sceneProg_ || !shadowProg_ || !spriteProg_)
        return false;

    glCreateTextures(GL_TEXTURE_2D, 1, &whiteTex_);
    glTextureStorage2D(whiteTex_, 1, GL_RGBA8, 1, 1);
    const std::uint32_t white = 0xFFFFFFFFu;
    glTextureSubImage2D(whiteTex_, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &white);

    glCreateBuffers(1, &frameUbo_);
    glNamedBufferData(frameUbo_, sizeof(FrameUBO), nullptr, GL_DYNAMIC_DRAW);
    glCreateBuffers(1, &drawUbo_);
    glCreateBuffers(1, &spriteUbo_);
    glNamedBufferData(spriteUbo_, sizeof(SpritePC), nullptr, GL_DYNAMIC_DRAW);

    glCreateTextures(GL_TEXTURE_2D, 1, &shadowTex_);
    glTextureStorage2D(shadowTex_, 1, GL_DEPTH_COMPONENT32F, kShadowMapSize, kShadowMapSize);
    glTextureParameteri(shadowTex_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(shadowTex_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(shadowTex_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(shadowTex_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(shadowTex_, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTextureParameteri(shadowTex_, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glCreateFramebuffers(1, &shadowFbo_);
    glNamedFramebufferTexture(shadowFbo_, GL_DEPTH_ATTACHMENT, shadowTex_, 0);
    glNamedFramebufferDrawBuffer(shadowFbo_, GL_NONE);
    glNamedFramebufferReadBuffer(shadowFbo_, GL_NONE);

    glCreateVertexArrays(1, &spriteVao_);
    glCreateBuffers(1, &spriteVbo_);
    glVertexArrayVertexBuffer(spriteVao_, 0, spriteVbo_, 0, sizeof(SpriteVertex));
    glEnableVertexArrayAttrib(spriteVao_, 0);
    glEnableVertexArrayAttrib(spriteVao_, 1);
    glEnableVertexArrayAttrib(spriteVao_, 2);
    glVertexArrayAttribFormat(spriteVao_, 0, 2, GL_FLOAT, GL_FALSE, offsetof(SpriteVertex, x));
    glVertexArrayAttribFormat(spriteVao_, 1, 2, GL_FLOAT, GL_FALSE, offsetof(SpriteVertex, u));
    glVertexArrayAttribFormat(spriteVao_, 2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(SpriteVertex, color));
    for (GLuint a = 0; a < 3; ++a)
        glVertexArrayAttribBinding(spriteVao_, a, 0);

    glCreateQueries(GL_TIME_ELAPSED, kTimerQueries, queries_.data());
    glFrontFace(GL_CCW);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_DITHER);
    return true;
}

GlRenderer::~GlRenderer()
{
    if (!ctx_)
        return;
    SDL_GL_MakeCurrent(window_, ctx_);
    for (auto& t : textures_)
        glDeleteTextures(1, &t.id);
    for (auto& m : meshes_) {
        glDeleteVertexArrays(1, &m.vao);
        glDeleteBuffers(1, &m.vbo);
        glDeleteBuffers(1, &m.ibo);
    }
    destroyTargets();
    glDeleteQueries(kTimerQueries, queries_.data());
    const GLuint bufs[] = {frameUbo_, drawUbo_, spriteUbo_, spriteVbo_};
    glDeleteBuffers(4, bufs);
    glDeleteVertexArrays(1, &spriteVao_);
    glDeleteFramebuffers(1, &shadowFbo_);
    const GLuint texs[] = {shadowTex_, whiteTex_};
    glDeleteTextures(2, texs);
    glDeleteProgram(sceneProg_);
    glDeleteProgram(shadowProg_);
    glDeleteProgram(spriteProg_);
    for (const auto& [k, s] : isoSamplers_)
        glDeleteSamplers(1, &s);
    SDL_GL_DestroyContext(ctx_);
}

// ---- resources ------------------------------------------------------------------------------------

TextureHandle GlRenderer::createTexture(const TextureDesc& d)
{
    if (!d.width || !d.height || d.pixels.size() < std::size_t(d.width) * d.height * 4)
        return 0;
    GlTexture t;
    t.w = d.width;
    t.h = d.height;
    const auto mips = d.generateMips ? buildMipChain(d.width, d.height, d.pixels)
                                     : std::vector<std::vector<std::uint8_t>>{};
    t.levels = std::uint32_t(mips.size()) + 1;
    glCreateTextures(GL_TEXTURE_2D, 1, &t.id);
    glTextureStorage2D(t.id, GLsizei(t.levels), GL_RGBA8, GLsizei(t.w), GLsizei(t.h));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(t.id, 0, 0, 0, GLsizei(t.w), GLsizei(t.h), GL_RGBA, GL_UNSIGNED_BYTE, d.pixels.data());
    for (std::uint32_t l = 1; l < t.levels; ++l)
        glTextureSubImage2D(t.id, GLint(l), 0, 0, GLsizei(std::max(1u, t.w >> l)), GLsizei(std::max(1u, t.h >> l)),
                            GL_RGBA, GL_UNSIGNED_BYTE, mips[l - 1].data());
    const bool tri = d.filter == Filter::Trilinear && t.levels > 1;
    const GLenum mag = d.filter == Filter::Nearest ? GL_NEAREST : GL_LINEAR;
    glTextureParameteri(t.id, GL_TEXTURE_MIN_FILTER, GLint(tri ? GL_LINEAR_MIPMAP_LINEAR : mag));
    glTextureParameteri(t.id, GL_TEXTURE_MAG_FILTER, GLint(mag));
    glTextureParameteri(t.id, GL_TEXTURE_WRAP_S, GLint(glWrap(d.wrapU)));
    glTextureParameteri(t.id, GL_TEXTURE_WRAP_T, GLint(glWrap(d.wrapV)));
    glTextureParameteri(t.id, GL_TEXTURE_MAX_LEVEL, GLint(t.levels - 1));
    if (tri && caps_.maxAnisotropy > 1.0f && opts_.anisotropy > 1.0f) {
        glTextureParameterf(t.id, GL_TEXTURE_MAX_ANISOTROPY, std::clamp(opts_.anisotropy, 1.0f, caps_.maxAnisotropy));
        const std::uint32_t key = mag | std::uint32_t(d.wrapU) << 16 | std::uint32_t(d.wrapV) << 20;
        GLuint& s = isoSamplers_[key];
        if (!s) {
            glCreateSamplers(1, &s);
            glSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, GLint(mag));
            glSamplerParameteri(s, GL_TEXTURE_WRAP_S, GLint(glWrap(d.wrapU)));
            glSamplerParameteri(s, GL_TEXTURE_WRAP_T, GLint(glWrap(d.wrapV)));
        }
        t.iso = s;
    }
    if (opts_.validation && !d.debugName.empty())
        glObjectLabel(GL_TEXTURE, t.id, GLsizei(d.debugName.size()), d.debugName.data());

    if (!freeTextures_.empty()) {
        const std::uint32_t slot = freeTextures_.back();
        freeTextures_.pop_back();
        textures_[slot] = t;
        return slot + 1;
    }
    textures_.push_back(t);
    return TextureHandle(textures_.size());
}

void GlRenderer::updateTexture(TextureHandle h, std::span<const std::uint8_t> rgba)
{
    if (!h || h > textures_.size() || !textures_[h - 1].id)
        return;
    GlTexture& t = textures_[h - 1];
    if (rgba.size() < std::size_t(t.w) * t.h * 4)
        return;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(t.id, 0, 0, 0, GLsizei(t.w), GLsizei(t.h), GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    if (t.levels > 1) {
        const auto mips = buildMipChain(t.w, t.h, rgba);
        for (std::uint32_t l = 1; l < t.levels; ++l)
            glTextureSubImage2D(t.id, GLint(l), 0, 0, GLsizei(std::max(1u, t.w >> l)),
                                GLsizei(std::max(1u, t.h >> l)), GL_RGBA, GL_UNSIGNED_BYTE, mips[l - 1].data());
    }
}

void GlRenderer::destroyTexture(TextureHandle h)
{
    if (!h || h > textures_.size() || !textures_[h - 1].id)
        return;
    flush(); // queued draws may still reference it
    glDeleteTextures(1, &textures_[h - 1].id);
    textures_[h - 1] = {};
    freeTextures_.push_back(h - 1);
}

GLuint GlRenderer::textureId(TextureHandle h) const
{
    return h && h <= textures_.size() && textures_[h - 1].id ? textures_[h - 1].id : whiteTex_;
}

void GlRenderer::bindTexture(GLuint unit, TextureHandle h, bool aniso) const
{
    glBindTextureUnit(unit, textureId(h));
    const GLuint s = !aniso && h && h <= textures_.size() ? textures_[h - 1].iso : 0;
    glBindSampler(unit, s);
}

void GlRenderer::uploadMesh(GlMesh& m, std::span<const Vertex> v, std::span<const std::uint32_t> i)
{
    glNamedBufferData(m.vbo, GLsizeiptr(std::max<std::size_t>(v.size_bytes(), 4)), v.data(), m.usage);
    glNamedBufferData(m.ibo, GLsizeiptr(std::max<std::size_t>(i.size_bytes(), 4)), i.data(), m.usage);
    m.vertexCount = std::uint32_t(v.size());
    m.indexCount = std::uint32_t(i.size());
}

MeshHandle GlRenderer::createMesh(const MeshDesc& d)
{
    GlMesh m;
    m.mode = glTopology(d.topology);
    m.usage = d.dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
    glCreateVertexArrays(1, &m.vao);
    glCreateBuffers(1, &m.vbo);
    glCreateBuffers(1, &m.ibo);
    uploadMesh(m, d.vertices, d.indices);
    glVertexArrayVertexBuffer(m.vao, 0, m.vbo, 0, sizeof(Vertex));
    glVertexArrayElementBuffer(m.vao, m.ibo);
    struct Attr {
        GLuint loc;
        GLint n;
        GLenum type;
        GLboolean norm;
        GLuint off;
    };
    const Attr attrs[] = {{0, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, position)},
                          {1, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, normal)},
                          {2, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, uv0)},
                          {3, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, uv1)},
                          {4, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Vertex, color)}};
    for (const Attr& a : attrs) {
        glEnableVertexArrayAttrib(m.vao, a.loc);
        glVertexArrayAttribFormat(m.vao, a.loc, a.n, a.type, a.norm, a.off);
        glVertexArrayAttribBinding(m.vao, a.loc, 0);
    }
    if (opts_.validation && !d.debugName.empty())
        glObjectLabel(GL_VERTEX_ARRAY, m.vao, GLsizei(d.debugName.size()), d.debugName.data());

    if (!freeMeshes_.empty()) {
        const std::uint32_t slot = freeMeshes_.back();
        freeMeshes_.pop_back();
        meshes_[slot] = m;
        return slot + 1;
    }
    meshes_.push_back(m);
    return MeshHandle(meshes_.size());
}

void GlRenderer::updateMesh(MeshHandle h, std::span<const Vertex> v, std::span<const std::uint32_t> i)
{
    if (!h || h > meshes_.size() || !meshes_[h - 1].vao)
        return;
    flush(); // queued draws must see the old contents
    uploadMesh(meshes_[h - 1], v, i);
}

void GlRenderer::destroyMesh(MeshHandle h)
{
    if (!h || h > meshes_.size() || !meshes_[h - 1].vao)
        return;
    flush();
    GlMesh& m = meshes_[h - 1];
    glDeleteVertexArrays(1, &m.vao);
    glDeleteBuffers(1, &m.vbo);
    glDeleteBuffers(1, &m.ibo);
    m = {};
    freeMeshes_.push_back(h - 1);
}

// ---- targets --------------------------------------------------------------------------------------

void GlRenderer::destroyTargets()
{
    const GLuint fbos[] = {fbo_, msFbo_};
    glDeleteFramebuffers(2, fbos);
    glDeleteTextures(1, &colorTex_);
    const GLuint rbs[] = {depthRb_, msColorRb_, msDepthRb_};
    glDeleteRenderbuffers(3, rbs);
    fbo_ = msFbo_ = colorTex_ = depthRb_ = msColorRb_ = msDepthRb_ = 0;
    width_ = height_ = 0;
}

bool GlRenderer::ensureTargets(int w, int h)
{
    if (w == width_ && h == height_ && fbo_)
        return true;
    destroyTargets();
    width_ = w;
    height_ = h;
    glCreateTextures(GL_TEXTURE_2D, 1, &colorTex_);
    glTextureStorage2D(colorTex_, 1, GL_RGBA8, w, h);
    glCreateRenderbuffers(1, &depthRb_);
    glNamedRenderbufferStorage(depthRb_, GL_DEPTH24_STENCIL8, w, h);
    glCreateFramebuffers(1, &fbo_);
    glNamedFramebufferTexture(fbo_, GL_COLOR_ATTACHMENT0, colorTex_, 0);
    glNamedFramebufferRenderbuffer(fbo_, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRb_);
    if (opts_.msaaSamples > 1) {
        glCreateRenderbuffers(1, &msColorRb_);
        glNamedRenderbufferStorageMultisample(msColorRb_, opts_.msaaSamples, GL_RGBA8, w, h);
        glCreateRenderbuffers(1, &msDepthRb_);
        glNamedRenderbufferStorageMultisample(msDepthRb_, opts_.msaaSamples, GL_DEPTH24_STENCIL8, w, h);
        glCreateFramebuffers(1, &msFbo_);
        glNamedFramebufferRenderbuffer(msFbo_, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColorRb_);
        glNamedFramebufferRenderbuffer(msFbo_, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, msDepthRb_);
    }
    const GLuint target = msFbo_ ? msFbo_ : fbo_;
    return glCheckNamedFramebufferStatus(target, GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE &&
           glCheckNamedFramebufferStatus(fbo_, GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void GlRenderer::bindMainTarget()
{
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo_ ? msFbo_ : fbo_);
}

void GlRenderer::setScissorRect(const Rect& r) const
{
    glViewport(r.x, height_ - r.y - r.h, r.w, r.h);
    glScissor(r.x, height_ - r.y - r.h, r.w, r.h);
}

// ---- frame ----------------------------------------------------------------------------------------

bool GlRenderer::beginFrame(const glm::vec4& clearColor)
{
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    if (lost_ || w <= 0 || h <= 0 || (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED))
        return false;
    SDL_GL_MakeCurrent(window_, ctx_);
    if (robust_ && glGetGraphicsResetStatus() != GL_NO_ERROR) {
        lost_ = true;
        return false;
    }
    if (!ensureTargets(w, h))
        return false;

    // Collect the oldest finished timer query.
    for (int k = 0; k < kTimerQueries; ++k) {
        const int q = (queryIndex_ + k) % kTimerQueries;
        if (!queryPending_[q])
            continue;
        GLint avail = 0;
        glGetQueryObjectiv(queries_[q], GL_QUERY_RESULT_AVAILABLE, &avail);
        if (!avail)
            continue;
        GLuint64 ns = 0;
        glGetQueryObjectui64v(queries_[q], GL_QUERY_RESULT, &ns);
        lastGpuMs_ = double(ns) / 1e6;
        queryPending_[q] = false;
    }
    // A still-pending query in this slot is simply restarted (its result is dropped).
    glBeginQuery(GL_TIME_ELAPSED, queries_[queryIndex_]);
    queryPending_[queryIndex_] = true;

    stats_ = {};
    inFrame_ = true;
    pass_ = Pass::None;
    scene_ = {};
    bindMainTarget();
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    viewport_ = {0, 0, w, h};
    return true;
}

void GlRenderer::setViewport(const Rect& r)
{
    flush();
    viewport_ = r;
    bindMainTarget();
    glEnable(GL_SCISSOR_TEST);
    setScissorRect(r);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void GlRenderer::setScene(const SceneParams& p)
{
    flush();
    scene_ = p;
    pass_ = Pass::Scene;
}

void GlRenderer::draw(const DrawItem& item)
{
    if (pass_ != Pass::Scene) {
        flush();
        pass_ = Pass::Scene;
    }
    if (item.mesh && item.mesh <= meshes_.size() && meshes_[item.mesh - 1].vao)
        queue_.push_back(item);
}

void GlRenderer::setCanvas(glm::vec2 canvasSize, const Rect& windowRect)
{
    flush();
    canvasSize_ = canvasSize;
    canvasRect_ = windowRect;
    pass_ = Pass::Sprites;
}

void GlRenderer::sprite(const Sprite& s)
{
    if (pass_ != Pass::Sprites)
        setCanvas(canvasSize_, fitCanvas(canvasSize_, width_, height_));
    const auto first = std::uint32_t(spriteVerts_.size());
    appendSpriteQuad(spriteVerts_, s, canvasSize_, canvasRect_);
    if (!spriteBatches_.empty() && spriteBatches_.back().texture == s.texture && spriteBatches_.back().blend == s.blend)
        spriteBatches_.back().count += 6;
    else
        spriteBatches_.push_back({first, 6, s.texture, s.blend});
}

void GlRenderer::flush()
{
    if (!inFrame_)
        return;
    if (pass_ == Pass::Scene)
        flushScene();
    else if (pass_ == Pass::Sprites)
        flushSprites();
    pass_ = Pass::None;
}

void GlRenderer::drawMesh(const DrawItem& item)
{
    const GlMesh& m = meshes_[item.mesh - 1];
    glBindVertexArray(m.vao);
    const bool indexed = m.indexCount > 0;
    const std::uint32_t total = indexed ? m.indexCount : m.vertexCount;
    if (item.firstIndex >= total)
        return;
    const std::uint32_t count = std::min(item.indexCount ? item.indexCount : total - item.firstIndex, total - item.firstIndex);
    if (indexed)
        glDrawElements(m.mode, GLsizei(count), GL_UNSIGNED_INT,
                       reinterpret_cast<const void*>(std::uintptr_t(item.firstIndex) * 4));
    else
        glDrawArrays(m.mode, GLint(item.firstIndex), GLsizei(count));
    ++stats_.drawCalls;
    stats_.triangles += m.mode == GL_TRIANGLES ? count / 3 : m.mode == GL_TRIANGLE_STRIP && count >= 3 ? count - 2 : 0;
}

void GlRenderer::flushScene()
{
    if (queue_.empty())
        return;
    const bool shadow = sceneNeedsShadowMap(scene_, queue_);
    const FrameUBO frame = makeFrameUBO(scene_, shadow);
    glNamedBufferData(frameUbo_, sizeof frame, &frame, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, kUboFrame, frameUbo_);

    const std::size_t stride = (sizeof(DrawUBO) + std::size_t(uboAlign_) - 1) / std::size_t(uboAlign_) * std::size_t(uboAlign_);
    drawData_.assign(stride * queue_.size(), 0);
    for (std::size_t i = 0; i < queue_.size(); ++i) {
        const DrawUBO d = makeDrawUBO(queue_[i]);
        std::memcpy(drawData_.data() + i * stride, &d, sizeof d);
    }
    glNamedBufferData(drawUbo_, GLsizeiptr(drawData_.size()), drawData_.data(), GL_STREAM_DRAW);
    auto bindDraw = [&](std::size_t i) {
        glBindBufferRange(GL_UNIFORM_BUFFER, kUboDraw, drawUbo_, GLintptr(i * stride), sizeof(DrawUBO));
    };

    if (shadow) {
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, kShadowMapSize, kShadowMapSize);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glUseProgram(shadowProg_);
        for (std::size_t i = 0; i < queue_.size(); ++i) {
            const DrawItem& it = queue_[i];
            if (!castsShadow(it.material))
                continue;
            bindDraw(i);
            bindTexture(kUnitBase, it.material.baseTexture, true);
            drawMesh(it);
        }
        bindMainTarget();
    }

    glEnable(GL_SCISSOR_TEST);
    setScissorRect(viewport_);
    glUseProgram(sceneProg_);
    glBindTextureUnit(kUnitShadow, shadowTex_);
    glEnable(GL_DEPTH_TEST);
    for (const std::uint32_t i : drawOrder(queue_)) {
        const DrawItem& it = queue_[i];
        const Material& m = it.material;
        applyBlend(m.blend);
        glDepthFunc(m.depthTest ? GL_LEQUAL : GL_ALWAYS);
        glDepthMask(m.depthWrite && blendWritesDepth(m.blend) ? GL_TRUE : GL_FALSE);
        if (m.cull == CullMode::None)
            glDisable(GL_CULL_FACE);
        else {
            glEnable(GL_CULL_FACE);
            glCullFace(m.cull == CullMode::Back ? GL_BACK : GL_FRONT);
        }
        bindTexture(kUnitBase, m.baseTexture, m.anisotropic);
        bindTexture(kUnitSecond, m.secondTexture, m.anisotropic);
        bindTexture(kUnitEnv, m.envTexture, m.anisotropic);
        bindDraw(i);
        drawMesh(it);
    }
    glDepthMask(GL_TRUE);
    queue_.clear();
}

void GlRenderer::flushSprites()
{
    if (spriteBatches_.empty())
        return;
    glNamedBufferData(spriteVbo_, GLsizeiptr(spriteVerts_.size() * sizeof(SpriteVertex)), spriteVerts_.data(),
                      GL_STREAM_DRAW);
    bindMainTarget();
    glViewport(0, 0, width_, height_);
    glEnable(GL_SCISSOR_TEST);
    glScissor(canvasRect_.x, height_ - canvasRect_.y - canvasRect_.h, canvasRect_.w, canvasRect_.h);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glUseProgram(spriteProg_);
    glBindVertexArray(spriteVao_);
    glBindBufferBase(GL_UNIFORM_BUFFER, kUboSprite, spriteUbo_);
    float lastAlphaTest = -1.0f;
    for (const SpriteBatch& b : spriteBatches_) {
        const float alphaTest = b.blend == BlendMode::AlphaTest ? 1.0f : 0.0f;
        if (alphaTest != lastAlphaTest) {
            const SpritePC pc{glm::vec4(float(width_), float(height_), alphaTest, opts_.uiSharp ? 1.0f : 0.0f)};
            glNamedBufferSubData(spriteUbo_, 0, sizeof pc, &pc);
            lastAlphaTest = alphaTest;
        }
        applyBlend(b.blend);
        bindTexture(kUnitBase, b.texture, false); // the 2D canvas is never anisotropic
        glDrawArrays(GL_TRIANGLES, GLint(b.first), GLsizei(b.count));
        ++stats_.drawCalls;
        stats_.triangles += b.count / 3;
    }
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    spriteVerts_.clear();
    spriteBatches_.clear();
}

void GlRenderer::endFrame()
{
    if (!inFrame_)
        return;
    flush();
    inFrame_ = false;
    glDisable(GL_SCISSOR_TEST);
    if (msFbo_)
        glBlitNamedFramebuffer(msFbo_, fbo_, 0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glEndQuery(GL_TIME_ELAPSED);
    glFlush(); // swaps of hidden windows may not flush, which would starve the timer queries
    queryIndex_ = (queryIndex_ + 1) % kTimerQueries;
    glBlitNamedFramebuffer(fbo_, 0, 0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    SDL_GL_SwapWindow(window_);
    stats_.gpuMs = lastGpuMs_;
    lastStats_ = stats_;
    hasFrame_ = true;
}

bool GlRenderer::readback(std::vector<std::uint8_t>& rgba, int& width, int& height)
{
    if (!hasFrame_)
        return false;
    width = width_;
    height = height_;
    const std::size_t row = std::size_t(width_) * 4;
    std::vector<std::uint8_t> tmp(row * std::size_t(height_));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTextureImage(colorTex_, 0, GL_RGBA, GL_UNSIGNED_BYTE, GLsizei(tmp.size()), tmp.data());
    rgba.resize(tmp.size());
    for (int y = 0; y < height_; ++y) // GL rows are bottom-up
        std::memcpy(&rgba[std::size_t(y) * row], &tmp[std::size_t(height_ - 1 - y) * row], row);
    for (std::size_t i = 3; i < rgba.size(); i += 4)
        rgba[i] = 255;
    return true;
}

void GlRenderer::resize(int, int)
{
    // Targets follow the window's pixel size at the next beginFrame.
}

void GlRenderer::setVsync(bool on)
{
    opts_.vsync = on;
    SDL_GL_SetSwapInterval(on ? 1 : 0);
}

} // namespace

void prepareWindowHints(const InitOptions& opts)
{
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, opts.validation ? SDL_GL_CONTEXT_DEBUG_FLAG : 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 0);
}

std::unique_ptr<IRenderer> createRenderer(SDL_Window* window, const InitOptions& opts, std::string& error)
{
    auto r = std::make_unique<GlRenderer>(window, opts);
    if (!r->init(error))
        return nullptr;
    return r;
}

std::uint32_t debugMessageCount()
{
    return g_debugMessages.load();
}

} // namespace hr::render::gl
