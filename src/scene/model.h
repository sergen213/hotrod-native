// CMX scenes on the GPU (Model) and their placed, animated, styled instances (ModelInstance).
//
// Shading reproduces the original pipeline (Cine3D cpModelInstance::process @100144c0 -> dx.dll
// srD3DTriMeshPipeline::renderMeshModel @1001c920 -> cpD3D8 extCommand cpD3D8_extCommand (0x100014d0)), per submesh chosen by
// the ORIGINAL texture name (case-sensitive strstr, like dx.dll):
//  - "CANDYCOAT_" (car paint, rims, low-poly parked cars): extCommand 0x99999992
//      stage0 = BLENDTEXTUREALPHA(texture, TFACTOR)  => mix(TFACTOR.rgb, tex.rgb, tex.a)   (vertex colour ignored)
//      stage1 = BLENDFACTORALPHA(envMap @ camera-space reflection vector, current) => mix(cur, env, TFACTOR.a)
//      + D3D specular lighting (SPECULARENABLE=1, material specular = cfg/Specularity.ini of the level)
//    TFACTOR = (instance envFactor & 0xff000000) | (instance vertexColor & 0xffffff) (dx @1001c98d).
//  - "CHROMEEFFECT_": extCommand 0x99999991 => the texture sampled with the camera-space reflection vector.
//  - anything else: srShader state of the mesh (texture * vertex colour when gradient=MODULATE), unlit
//    (VertexDIG/VertexDCG carry the baked lighting; docs/re/levels.md §7).
// When an instance has its texture-override flag set (cpModelInstance +0x15c, set on player/opponent cars by
// cpHierController::setTextureOverride(tex, 1)) the override replaces CANDYCOAT_ textures only and the other
// textures are drawn full-bright (extCommand 0x99999996: TFACTOR white as COLORARG2).
// Mapping onto render::Material: candy = white base * TFACTOR colour, candy texture as decal layer (uv1 = uv0),
// env via EnvMapping::ReflectionLerp, plus a second additive lit pass with black base for the specular term.
//
// Animation time is in key units = frames at 30 Hz: Cineplay cpCMXEntity/cpDetailEntity drive the hierarchy
// with seconds * 30.0 (Cineplay @10022930 region, _DAT_1003cd70 = 30.0); menus set frame 1.0.
// LOD: cpModelInstance::process thresholds on the eye-space distance of the instance origin (see model.cpp).
#pragma once

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "formats/cmx.h"
#include "render/renderer.h"
#include "scene/texture_cache.h"

namespace hr::scene {

inline constexpr double kKeyFramesPerSecond = 30.0;

enum class SurfaceKind : std::uint8_t { Normal, CandyCoat, Chrome };
SurfaceKind classifyTexture(std::string_view textureName);

// srShader dword -> renderer state.
struct ShaderMapping {
    render::BlendMode blend = render::BlendMode::Opaque;
    render::CullMode cull = render::CullMode::Back;
    bool depthTest = true, depthWrite = true, fog = true, textured = true, vertexColor = true;
};
ShaderMapping mapShader(const formats::cmx::ShaderState& s, const formats::cmx::Mesh& mesh);

// Per-level state used by candy-coat surfaces (cfg/Specularity.ini, Level_GetSpecularityRow (0x424cf0) / Race_LoadRace (0x46d380)).
struct Environment {
    render::TextureHandle envMap = 0;
    glm::vec3 specular{0.0f};
    float specularPower = 0.0f;
};

// dx.dll srModelInstance +0x178 envFactor / +0x17c vertexColor, Cine3D cpModelInstance +0x27c/+0x15c.
// Defaults are the srModelInstance constructor's (@1004c1d0): both 0x00ffffff, no override.
struct InstanceStyle {
    glm::vec3 vertexColor{1.0f}; // TFACTOR rgb (paint colour)
    float envFactor = 0.0f;      // TFACTOR alpha (paint gloss: 0, 0x10, 0x30, 0x60 / 255)
    render::TextureHandle textureOverride = 0;
    bool overrideFlag = false;
};

struct DrawContext {
    render::IRenderer* renderer = nullptr;
    glm::mat4 view{1.0f};
    glm::vec3 eye{0.0f};
    const Environment* env = nullptr;
    int lodOverride = 0; // cpModelInstance::m_lodOverride: 0 automatic, n => LODMODEL(n-1)
    // D3DTSS_MAXMIPLEVEL: 1 with Display > Texture Detail Low (HotRod FUN_0041fxxx extCommand 0x11111111), else 0.
    float maxMipLevel = 0.0f;
    // D3D specular uses the light's Specular (1.0 for retail lights), the renderer the sun colour: per-channel
    // light.specular / sun colour, so specularColor * sunColor == material specular (LevelScene fills it).
    glm::vec3 specularScale{1.0f};
    // Port option renderer.anisotropy applies to this draw (false: screen-facing overlays such as the race HUD).
    bool anisotropic = true;
};

class Model {
public:
    struct Part {
        std::uint32_t firstIndex = 0, indexCount = 0;
        int texture = -1, material = -1; // Scene indices
        render::TextureHandle tex = 0;
        SurfaceKind kind = SurfaceKind::Normal;
        ShaderMapping state;
        glm::vec3 center{0.0f}; // render space, mesh local
    };
    struct GpuMesh {
        render::MeshHandle handle = 0;
        std::vector<Part> parts;
        glm::vec3 center{0.0f}; // render space, mesh local
        float radius = 0.0f;
        // Vertex/UV animated meshes (cpMeshModel keys): CPU copy + source (VertexLoc, UV) index per vertex.
        bool prelit = false; // has vertex colours (dx.dll cpSound3D::update_3d_effect (0x10004680) flag 2) => lighting = vertex colour
        bool animated = false;
        std::vector<render::Vertex> vertices;
        std::vector<std::uint32_t> indices;
        std::vector<glm::ivec2> source;
    };

    // Uploads every mesh and resolves every texture. Never fails for retail data (missing textures => 0).
    Model(TextureCache& textures, formats::cmx::Scene scene, std::string name);
    ~Model();
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    const std::string& name() const { return name_; }
    const formats::cmx::Scene& scene() const { return scene_; }
    const std::vector<GpuMesh>& meshes() const { return meshes_; }
    const std::vector<render::TextureHandle>& textures() const { return textures_; }
    double animLength() const { return animLength_; }
    render::IRenderer& renderer() const { return r_; }

private:
    render::IRenderer& r_;
    std::string name_;
    formats::cmx::Scene scene_;
    std::vector<GpuMesh> meshes_;
    std::vector<render::TextureHandle> textures_;
    double animLength_ = 0;
};

// Shared GPU resources for one renderer: textures and models (by VFS path).
class SceneContext {
public:
    SceneContext(render::IRenderer& r, const core::Vfs& vfs) : textures(r, vfs) {}
    ~SceneContext() { clear(); }
    // "cmx/CARA_01.CMX" or a bare name resolved through the addPath dirs ("CARA_01.CMX").
    std::shared_ptr<const Model> model(std::string_view path, std::string* error = nullptr);
    // Already-parsed scene (levels, packages).
    std::shared_ptr<const Model> model(std::string key, formats::cmx::Scene scene);
    void clear() { models_.clear(); textures.clear(); }

    render::IRenderer& renderer() const { return textures.renderer(); }
    const core::Vfs& vfs() const { return textures.vfs(); }
    TextureCache textures;

private:
    std::map<std::string, std::shared_ptr<const Model>> models_;
};

class ModelInstance {
public:
    explicit ModelInstance(std::shared_ptr<const Model> model);
    ~ModelInstance();
    ModelInstance(const ModelInstance&) = delete;
    ModelInstance& operator=(const ModelInstance&) = delete;

    const Model& model() const { return *model_; }
    const std::shared_ptr<const Model>& modelPtr() const { return model_; }

    // Key time in frames (1/30 s). Looping instances wrap at the model's animation length.
    void setTime(double frames);
    void advance(double seconds) { setTime(time_ + seconds * kKeyFramesPerSecond); }
    double time() const { return time_; }
    void setLooping(bool on) { looping_ = on; }

    // World placement of the root (render space).
    void setTransform(const glm::mat4& m) { transform_ = m; }
    const glm::mat4& transform() const { return transform_; }

    int findNode(std::string_view name) const;
    // Render-space world matrix of a node at the current time (includes transform()).
    glm::mat4 nodeWorld(int node) const;

    void setHidden(bool h) { hidden_ = h; }
    bool hidden() const { return hidden_; }
    void setNodeHidden(int node, bool h);
    // cpDetailEntity meshes (node and descendants): drawn pre-lit + lights and without mipmaps (race trace).
    void setNodeDetail(int node, bool d);

    // Child drawn at a node: child.transform = nodeWorld(node) * local each draw (srNode::setParent).
    void attach(int node, ModelInstance* child, const glm::mat4& local = glm::mat4(1.0f));
    void detach(ModelInstance* child);
    void setAttachmentLocal(ModelInstance* child, const glm::mat4& local);

    // Grows lo/hi by the world-space bounding spheres of every mesh node (attachments excluded).
    void worldBounds(glm::vec3& lo, glm::vec3& hi) const;

    InstanceStyle style;

    // Queues this instance and its attachments (call between setScene and endFrame).
    void draw(const DrawContext& ctx);
    // Only the subtree of one node, ignoring its hidden flag (sky boxes).
    void drawNode(const DrawContext& ctx, int node);

private:
    void computeWorlds() const;
    void drawMeshNode(const DrawContext& ctx, int node);
    std::uint32_t meshFor(const DrawContext& ctx, int baseMesh, const glm::mat4& world) const;
    void updateAnimatedMeshes();

    std::shared_ptr<const Model> model_;
    double time_ = 0;
    bool looping_ = false;
    bool hidden_ = false;
    glm::mat4 transform_{1.0f};
    std::vector<char> nodeHidden_;
    std::vector<char> nodeDetail_;
    mutable std::vector<glm::mat4> worlds_; // render space, without transform_
    mutable bool worldsValid_ = false;
    struct Attachment {
        int node;
        ModelInstance* child;
        glm::mat4 local;
    };
    std::vector<Attachment> attachments_;
    std::vector<render::MeshHandle> dynamicMeshes_; // per Model mesh, animated ones only
    double meshesTime_ = -1;
};

} // namespace hr::scene
