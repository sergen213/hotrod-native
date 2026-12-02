// CMX: Cine engine "chunk stream" model files (cmx/*.CMX in resource.rod). Byte-level spec: docs/re/cmx.md.
//
// Two layers:
//  1. parse(): generic, lossless decode of the container (chunk directory, per-chunk 128-byte name,
//     cpParamBlock field stream, cpPBAnimation keyframes). Independent of class semantics.
//  2. buildScene(): typed model (scene graph nodes, meshes, materials, textures, lights, detail entities)
//     plus buildRenderMesh() which expands a mesh into renderer-ready vertices (hr::render::Vertex layout).
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

namespace hr::formats::cmx {

inline constexpr std::uint32_t kStreamFooterMagic = 0xBABEBABEu; // cpChunkIFStream::readChunkDir
inline constexpr std::uint32_t kParamBlockMagic = 0x648D9409u;   // cpParamBlock::importData
inline constexpr std::uint32_t kAnimMagic = 0xBABEBABEu;         // cpPBAnimation::importPBAnimationData
inline constexpr std::size_t kChunkNameSize = 0x80;               // cpClassIOHandler::importClassData

// srRegistry class IDs (Cine3D / Cineplay registerClass calls).
enum class ClassId : std::uint32_t {
    Light = 0x20000,          // srLight
    Fog = 0x20001,            // cpFog
    ModelInstance = 0x20002,  // cpModelInstance (node that draws a cpMeshModel)
    HierController = 0x20003, // cpHierController (root of every CMX)
    Node = 0x20004,           // cpNode (dummy / attach point)
    Camera = 0x20005,         // cpCamera (fields 0x1701..0x170c, seen in LVL files)
    Scene = 0x20006,          // cpScene
    MeshModel = 0x20100,      // cpMeshModel
    Material = 0x20200,       // cpMaterial
    TextureFile = 0x20300,    // cpTextureFile (name only => images/<name>)
    DetailEntity = 0x50021,   // cpDetailEntity (Cineplay)
};
std::string_view className(std::uint32_t classId);

// cpParamBlock::e_fieldType values as stored in the file.
enum class FieldType : std::uint32_t {
    Bool = 1, Char = 2, Short = 3, Int = 4, Byte = 5, Word = 6, DWord = 7, Float = 8, Double = 9,
    Vec2 = 10, Vec3 = 11, Vec4 = 12, Vec3i = 14, Vec4i = 15, String = 16, Parser = 17, Flag = 18,
    BoolArray = 0x65, CharArray = 0x66, ShortArray = 0x67, IntArray = 0x68, ByteArray = 0x69, WordArray = 0x6a,
    DWordArray = 0x6b, FloatArray = 0x6c, DoubleArray = 0x6d, Vec2Array = 0x6e, Vec3Array = 0x6f,
    Vec4Array = 0x70, Vec3iArray = 0x72, Vec4iArray = 0x73,
    IntRange = 0xc9, CharRange = 0xca, ShortRange = 0xcb, IntRange2 = 0xcc, ByteRange = 0xcd, WordRange = 0xce,
    DWordRange = 0xcf, FloatRange = 0xd0, DoubleRange = 0xd1,
    ArrayPtr = 0x12e, Pointer = 0x130, PointerAlt = 0x131, PointerArray = 0x259,
};
// Byte size of a tag-200 value / tag-0x12e element; 0 when the type has none.
std::size_t scalarValueSize(std::uint32_t type);
std::size_t arrayElementSize(std::uint32_t type);

struct RawTag {
    std::uint32_t tag = 0;
    std::vector<std::uint8_t> bytes;
};

struct Field {
    std::uint32_t id = 0;     // tag 2 (class field ID, e.g. 0x1001 Location)
    std::uint32_t type = 0;   // FieldType
    std::uint32_t tag1 = 0;   // tag 1 value (exporter garbage / flags; unused by loader)
    std::string name;         // tag 7
    std::uint32_t flags = 0;  // tag 3
    std::uint32_t tag5 = 0, tag6 = 0, tag100 = 0, tag110 = 0;
    bool hasValue = false;
    std::vector<std::uint8_t> value; // tag 200 scalar bytes, tag 0x12e array bytes, tag 0xd2 string bytes
    std::uint32_t count = 0;         // array element count (tag 0x12e)
    std::uint32_t stringTag = 0;     // tag 0xd3
    std::vector<std::uint8_t> rangeMin, rangeMax; // tags 400 / 401 (range types)
    std::uint32_t rangeTag = 0;                    // tag 402
    std::uint32_t enumValue = 0;                   // Enum (17) tag 2001: selected entry
    std::uint32_t flagMask = 0, flagValue = 0;     // Flag (18) tags 2021 / 2022
    // Pointer (0x130) / pointer array (0x259)
    std::uint32_t ptrMode = 0;  // tag 500
    std::uint32_t ptrClass = 0; // tag 501
    std::uint32_t ptrChunk = 0; // tag 502 (Pointer: target chunk ID, 0 = null). PointerArray: element count
    std::uint32_t ptrUnique = 0;                // PointerArray tag 503: number of distinct targets
    std::vector<std::uint32_t> ptrIndex;        // PointerArray tag 504: per element index into unique lists
    std::vector<std::uint32_t> ptrUniqueClass;  // tag 505
    std::vector<std::uint32_t> ptrUniqueChunk;  // tag 506
    std::vector<RawTag> unknownTags;            // length-prefixed tags the loader would skip

    std::int32_t asInt() const;
    std::uint32_t asUInt() const;
    float asFloat() const;
    double asDouble() const; // Double or Float
    bool asBool() const { return asInt() != 0; }
    glm::vec3 asVec3() const;
    glm::vec4 asVec4() const;
    std::string asString() const;
    std::vector<std::uint32_t> uintArray() const;
    std::vector<glm::vec2> vec2Array() const;
    std::vector<glm::vec3> vec3Array() const;
    std::vector<glm::vec4> vec4Array() const;
    std::vector<glm::ivec3> ivec3Array() const;
    // PointerArray resolved to one chunk ID per element (0 = null).
    std::vector<std::uint32_t> pointerTargets() const;
};

struct ParamBlock {
    std::vector<std::uint32_t> header; // [0x100, 0x012a0209] in every retail file
    std::vector<Field> fields;
    const Field* find(std::uint32_t id) const;
    const Field* find(std::string_view name) const;
};

struct AnimKey {
    double time = 0;
    ParamBlock params; // overriding subset of the chunk's fields
};

struct Chunk {
    std::uint32_t id = 0;
    std::uint32_t classId = 0;
    std::uint32_t offset = 0;
    std::uint32_t end = 0; // directory field 4 (end offset; see docs for the root quirk)
    std::string name;      // 128-byte NUL-terminated buffer, garbage after NUL
    std::optional<ParamBlock> params;
    bool hasAnimation = false;
    double animLength = 0;
    std::vector<AnimKey> keys;
};

struct File {
    std::vector<Chunk> chunks; // directory order
    std::unordered_map<std::uint32_t, std::size_t> byId;
    std::size_t unknownTagCount = 0;
    const Chunk* find(std::uint32_t id) const;
};

// Bounds-checked decode. Returns nullopt and sets error on any structural violation.
std::optional<File> parse(std::span<const std::uint8_t> data, std::string& error);

// ---- typed scene ---------------------------------------------------------------------------------------

// srShader dword (dx.dll operator<<(ostream&, srShader const&) @1005fc90).
struct ShaderState {
    std::uint32_t raw = 0;
    std::uint32_t depthFunc() const { return raw & 7; } // 0 NEVER..3 LEQUAL..7 ALWAYS
    bool depthWrite() const { return raw >> 3 & 1; }
    bool colorWrite() const { return raw >> 4 & 1; }
    std::uint32_t dstBlend() const { return raw >> 5 & 7; } // ZERO,ONE,SRC_COLOR,1-SRC_COLOR,SRC_ALPHA,1-SRC_ALPHA
    std::uint32_t fog() const { return raw >> 8 & 3; }      // DISABLE,ENABLE,SCALE_FRAGMENT,WHITE
    std::uint32_t gradient() const { return raw >> 10 & 3; } // DISABLE,MODULATE,ADD (vertex colour)
    bool secondaryGradient() const { return raw >> 12 & 1; }
    std::uint32_t srcBlend() const { return raw >> 13 & 3; } // ZERO,ONE,SRC_ALPHA,1-SRC_ALPHA
    bool texturing() const { return raw >> 15 & 1; }
    std::uint32_t detailColor() const { return raw >> 16 & 15; }
    std::uint32_t detailAlpha() const { return raw >> 20 & 7; }
    bool alphaTest() const { return raw >> 23 & 1; }
    bool dither() const { return raw >> 24 & 1; }
    std::uint32_t detailColor2() const { return raw >> 25 & 15; }
    std::uint32_t detailAlpha2() const { return raw >> 29; }
    bool blended() const { return !(srcBlend() == 1 && dstBlend() == 0); }
    std::string describe() const;
};

struct Texture {
    std::uint32_t chunk = 0;
    std::string name;     // e.g. "CANDYCOAT_CARA_BODY00.TGA"
    std::string vfsPath() const { return "images/" + name; } // cpTextureFileIOHandler::import @Cine3D 10017660
};

struct MaterialKey {
    double time = 0;
    glm::vec4 diffuse{1};
    double opacity = 1;
};

struct Material {
    std::uint32_t chunk = 0;
    std::string name;
    glm::vec4 ambient{0}, diffuse{1}, emissive{0}, specular{0};
    double opacity = 1, shininess = 0, translucency = 0;
    bool environmentMap = false;
    std::vector<MaterialKey> keys;
    double animLength = 0;
};

struct MeshKey {
    double time = 0;
    std::vector<glm::vec3> positions; // empty = unchanged
    std::vector<glm::vec2> uvs;
};

struct Mesh {
    std::uint32_t chunk = 0;
    std::string name;
    std::vector<glm::vec3> positions;     // VertexLoc
    std::vector<glm::ivec3> triangles;    // PolyVertex
    std::vector<glm::ivec3> uvTriangles;  // PolyUVIndexPass1
    std::vector<glm::vec2> uvs;           // VertexTexCoordsPass1Stage1
    std::vector<glm::vec3> vertexIntensity; // VertexDIGPass1 (per-vertex RGB, may be empty)
    std::vector<glm::vec4> vertexColor;     // VertexDCGPass1 (per-vertex RGBA, may be empty)
    std::vector<std::uint32_t> shadeIndex;  // VertexShadeIndex: vertices sharing a value share a normal
    std::uint32_t passCount = 1;
    ShaderState shader;                      // ShaderPass1
    std::vector<std::uint32_t> polyShader;   // PolyShaderPass1 (per polygon override, may be empty)
    int texture = -1;                        // TexturePass1Stage1 (Scene::textures index)
    std::vector<int> polyTexture;            // PolyTexturePass1Stage1 (per polygon, may be empty)
    int material = -1;                       // MaterialPass1Front
    std::vector<int> vertexMaterial;         // VertexMaterialPass1Front (per vertex, may be empty)
    bool frontFaces = true, backFaces = false, useFrontAsTwoSided = false, sortEnabled = false;
    float sortBias = 0;
    int lods[4] = {-1, -1, -1, -1}; // LODMODEL0..3 (Scene::meshes index)
    double clipFarOverride = -1;
    double animLength = 0;
    std::vector<MeshKey> keys;
};

struct NodeKey {
    double time = 0;
    glm::mat4 local{1};
};

struct Light {
    glm::vec3 ambient{0}, diffuse{1}, specular{0}, attenuation{0}, spotDirection{0, 0, 1};
    float intensity = 1, spotAngle = 0, spotExponent = 0, range = 0;
    double nearStart = 0, nearEnd = 0, farStart = 0, farEnd = 0;
    std::uint32_t attenuationModel = 0;
    bool spot = false, directional = false;
};

struct Node {
    std::uint32_t chunk = 0;
    std::uint32_t classId = 0;
    std::string name;
    int parent = -1;              // Scene::nodes index
    glm::mat4 local{1};           // Location + RotColumn0..2 (column vectors)
    int mesh = -1;                // ModelInstance.Model / DetailEntity.MeshModel
    glm::mat4 meshOffset{1};      // ModelInstance LocalLocation + LocalRotCol0..2
    bool aligned = false;         // ModelInstance.Alignment (billboard)
    glm::vec3 alignAxis{0, 0, 1};
    double alignAngle = 0;
    std::uint32_t exclusionMask = 0;
    std::optional<Light> light;
    double animLength = 0;
    std::vector<NodeKey> keys;
};

struct Scene {
    std::vector<Node> nodes; // nodes[0] is the cpHierController root
    std::vector<Mesh> meshes;
    std::vector<Material> materials;
    std::vector<Texture> textures;
    glm::vec3 fogColor{0}, backgroundColor{0};
    std::vector<std::string> warnings;

    const Node* findNode(std::string_view name) const;
    glm::mat4 worldTransform(int node) const; // product of locals up to the root
};

std::optional<Scene> buildScene(const File& file, std::string& error);

// Linear keyframe sampling (cpPBAnimation::interpolateVector3 @CineCore 10017d70 lerps per component).
glm::mat4 sampleNode(const Node& n, double time);

// Same memory layout as hr::render::Vertex (src/render/renderer.h).
struct RenderVertex {
    glm::vec3 position{};
    glm::vec3 normal{0, 0, 1};
    glm::vec2 uv0{};
    glm::vec2 uv1{};
    std::uint32_t color = 0xFFFFFFFFu; // RGBA8, R in low byte
};

struct Submesh {
    int texture = -1;  // Scene::textures index
    int material = -1; // Scene::materials index
    ShaderState shader;
    std::vector<RenderVertex> vertices;
    std::vector<std::uint32_t> indices; // triangle list
};

// Expands corners (vertex index, UV index) into unique render vertices, computes smooth normals grouped by
// VertexShadeIndex, colours from VertexDIG/VertexDCG and groups triangles by (texture, material, shader).
// Material colour is NOT baked in. Triangles keep file winding.
std::vector<Submesh> buildRenderMesh(const Scene& scene, const Mesh& mesh);

} // namespace hr::formats::cmx
