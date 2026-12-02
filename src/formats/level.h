// LVL levels and PKG effect packages: Cine "chunk stream" files (same container as CMX, see cmx.h) whose
// root chunk is a cpLevelEntity (LVL) or cpPackageEntity (PKG) owning Cineplay entities, a cpHierController
// graphic hierarchy, CinePhysics collision objects (Ipion IVP_Compact_Surface) and CineBSP clip volumes.
// Byte-level spec, class IDs and HotRod.exe semantics: docs/re/levels.md.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "formats/cmx.h"

namespace hr::formats::level {

// srRegistry class IDs beyond cmx::ClassId (registerClass calls in CinePhysics/CineSound/Cineplay/CineBSP).
enum class ClassId : std::uint32_t {
    PhyEnvironment = 0x30000,       // cpPhyEnvironment (CinePhysics)
    PhyRealObject = 0x30001,        // cpPhyRealObject
    PhyMaterial = 0x30002,          // cpPhyMaterial
    Sound3D = 0x40000,              // cpSound3D (CineSound)
    CMXEntity = 0x50001,            // Cineplay entities ...
    GraphicEntity = 0x50002,
    SoundEntity = 0x50003,
    Entity = 0x50004,
    ClipEntity = 0x50005,
    LevelEntity = 0x50006,
    ParticleSystemEntity = 0x50007,
    ZoneEntity = 0x50010,
    PackageEntity = 0x50011,
    CameraEntity = 0x50012,
    PhysicsEntity = 0x50013,
    ClipBSP = 0x60000,              // cpClipBSP (CineBSP)
};
// Name for any class ID that appears in LVL/PKG/CMX files ("unknown" otherwise).
std::string_view className(std::uint32_t classId);

// Ipion IVP_Compact_Surface (cpPhyRealObject.CompactSurface byte array). Triangles index `points`.
struct CompactSurface {
    glm::vec3 massCenter{0}, rotationInertia{0};
    float upperLimitRadius = 0;
    std::uint32_t maxDeviation = 0, byteSize = 0, ledgetreeRoot = 0;
    struct Triangle {
        std::array<std::uint16_t, 3> v{};
        std::uint32_t material = 0; // 7-bit IVP material index
    };
    std::vector<glm::vec3> points;
    std::vector<Triangle> triangles;
    std::uint32_t ledgeCount = 0;
};
std::optional<CompactSurface> parseCompactSurface(std::span<const std::uint8_t> data, std::string& error);

struct PhysicsObject { // cpPhyRealObject
    std::uint32_t chunk = 0;
    std::string name;
    glm::mat4 local{1};
    std::string noCollisionGroup;
    bool unmoveable = false, ball = false, startsAlive = true, collisionEnabled = true, phantom = false;
    double ballRadius = 0, mass = 1, speedDamping = 0, extraRadius = 0;
    glm::vec3 rotationInertia{1}, rotationSpeedDamping{0};
    double friction = 1, elasticity = 0; // cpPhyMaterial
    std::optional<CompactSurface> surface;
};

// cpClipBSP: solid-leaf BSP trigger volume. Child index < 0 is a leaf (contents code).
struct ClipBSP {
    std::uint32_t chunk = 0;
    std::uint32_t contents = 0;
    glm::vec3 mins{0}, maxs{0};
    struct Node { std::int32_t plane, front, back; };
    struct Plane { std::uint32_t type; glm::vec3 normal; float dist; };
    std::vector<Node> nodes;
    std::vector<Plane> planes;
    // cpClipBSP::pointInfo @CineBSP 10001177: walk from node 0, front when dot(n,p)-d >= 0.
    std::int32_t pointInfo(const glm::vec3& p) const;
};

struct Camera { // cpCamera 0x20005 (used by cpCameraEntity)
    std::uint32_t chunk = 0;
    glm::mat4 local{1};
    double nearClip = 0.1, farClip = 1000;
    double umin = -1, umax = 1, vmin = -1, vmax = 1, dist = 1;
    std::uint32_t projection = 0;
};

struct Sound3D { // cpSound3D
    std::uint32_t chunk = 0;
    std::string name, wav;
    glm::mat4 local{1};
    float volume = 1;
    double range = 0;
    std::uint32_t type = 0;
};

struct ParticleSystem { // cpParticleSystemEntity fields
    std::string cmx; // "CXMFile" (sic)
    std::uint32_t maxParticles = 0;
    float emitRate = 0, emitTimeVar = 0, ejectForce = 0, maxVelocity = 0, chaos = 0;
    glm::vec3 emitVariance{0}, gravity{0};
};

// Every Cineplay entity (cpEntity base fields 0x5001..0x501f) plus the class-specific payload.
struct Entity {
    std::uint32_t chunk = 0, classId = 0;
    std::string name;       // EntityName
    std::string targetName; // TargetName
    int node = -1;          // Node -> Scene::nodes index (-1 none / not a scene node)
    std::uint32_t nodeChunk = 0;
    // CameraEntity
    std::optional<Camera> camera;
    bool dynamicFov = false;
    // PhysicsEntity
    int physicsObject = -1; // Level::physicsObjects index
    std::string cmxGraphic, collisionWav;
    bool useMeshAsGraphic = false, occluder = false, keyframed = false;
    double wavVolume = 1, wavRange = 0, maxTransForce = 0;
    // ClipEntity
    int clip = -1; // Level::clips index
    std::uint32_t contents = 0;
    bool exportGraphic = false, animatedClip = false;
    // SoundEntity
    std::optional<Sound3D> sound;
    // ParticleSystemEntity
    std::optional<ParticleSystem> particles;
};

struct Fog { // cpFog "EXPORT FOG" + root FogColor
    bool present = false;
    float density = 0;
    double start = 0, end = 0;
    glm::vec3 color{0};
};

struct Level {
    cmx::File file;
    cmx::Scene scene;   // graphic hierarchy (GraphicHier / Graphic) and every node/mesh/material/texture
    std::uint32_t rootClass = 0; // LevelEntity (LVL) or PackageEntity (PKG)
    std::uint32_t rootChunk = 0;
    std::uint32_t cdTrack = 0;   // cpLevelEntity.CDTrack
    std::string packageName;     // cpPackageEntity.PackageName
    std::vector<Entity> entities;          // in root Entities order
    std::vector<PhysicsObject> physicsObjects;
    std::vector<ClipBSP> clips;
    Fog fog;
    glm::vec3 gravity{0, -9.81f, 0}; // cpPhyEnvironment
    std::vector<std::string> warnings;

    const Entity* findEntity(std::string_view name) const;
};

// Bounds-checked: container (cmx::parse), scene (cmx::buildScene) and every typed payload.
std::optional<Level> parse(std::span<const std::uint8_t> data, std::string& error);

// ---- drag-race track semantics (HotRod.exe) ------------------------------------------------------------
struct Placement {
    int node = -1;
    glm::vec3 position{0};
    glm::mat3 rotation{1};
};
struct TrackInfo {
    std::array<std::optional<Placement>, 2> spawn; // SPAWNPOINT01/02 (Level_FindSpawnPoints (0x41e460))
    std::optional<Placement> startCam, endCam;     // STARTCAM / ENDCAM (Level_LoadRace (0x41fdf0))
    std::optional<Placement> finishLine;           // FINISH_LINE_NEW_<LEVEL> graphic
    const ClipBSP* finishTrigger = nullptr;        // the level's cpClipEntity volume
    int skybox = -1;                               // SKYBOX_<LEVEL> model instance node
    std::vector<int> startLights;                  // RACE_3, RACE_2, RACE_1, RACE_GO entities (-1 missing)
    float raceLength = 0; // finish line z - spawn z (file units; see docs: 1 unit = 2.54 m [INFERENCE])
};
// `levelBase` is the file name without extension, e.g. "TRACK_01".
TrackInfo trackInfo(const Level& level, std::string_view levelBase);

// Collision triangles of a physics object in world space (object local transform applied).
std::vector<glm::vec3> collisionTriangles(const PhysicsObject& obj);

} // namespace hr::formats::level
