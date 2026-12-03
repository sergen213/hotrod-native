// World side of the race: the LVL scene, both assembled cars placed from the physics state, cpHarleyCam
// (HotRod.exe cpHarleyCam.cpp: chase sub-mode 0 cpHarleyCam::updateChase (0x41a650), car cams 1/2 Camera_SetCarCamSubMode (0x41b3e0) from Car_Cam.cmx,
// STARTCAM flyover / ENDCAM Camera_UpdateFlyover (0x41c330), replay camera entities Camera_UpdateReplay (0x41b230)), the effect packages of
// Race_LoadEffectPackages (0x45b9f0) (peel-out smoke, tail-pipe flame smoke, black breakdown smoke), the skid marks (Skid_AddMark (0x467c30)
// pool) and the start-line flare entities.
// Simulation-rate state advances in tick(); draw() interpolates between the last two ticks.
#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "race/session.h"
#include "scene/camera.h"
#include "scene/car.h"
#include "scene/level_scene.h"
#include "scene/particles.h"

namespace hr::race {

class RaceView {
public:
    static std::unique_ptr<RaceView> create(scene::SceneContext& ctx, const RaceSetup& setup, std::string& error);
    ~RaceView();

    TrackFacts trackFacts() const;
    void restart(bool replay); // race start / replay start (cpHarleyCam::toggleReplay (0x41b140) replay camera mode)
    void switchCamera();       // Switch Cam (Race_HandleMiscKeys (0x420dc0)): sub mode (m + 1) % 5, >2 => 0
    int cameraSubMode() const { return sub_; }
    // Showroom (race type 4) orbit camera (Showroom_Update (0x41dce0)): azimuth/polar in degrees on a 1.65-unit sphere around
    // SPAWNPOINT01, looking at it.
    void setOrbit(double azimuthDeg, double polarDeg = 60.0)
    {
        orbitPrev_ = orbit_.value_or(glm::dvec2(azimuthDeg, polarDeg));
        orbit_ = glm::dvec2(azimuthDeg, polarDeg);
    }
    // remoteEvents: physics::Event bits of the MP remote car this tick (RaceLink::takeRemoteEvents).
    void tick(const RaceSession& s, double dt, std::uint32_t remoteEvents = 0);
    // World pass into `viewport` at interpolation factor alpha in [0,1].
    void draw(render::IRenderer& r, const render::Rect& viewport, const RaceSession& s, double alpha);
    glm::vec4 clearColor() const { return level_->clearColor(); }
    void setTextureDetailLow(bool low) { level_->setTextureDetailLow(low); } // Display > Texture Detail (option 8)
    void setFogScale(float s) { level_->setFogScale(s); }                    // settings.json renderer.fogDistance
    // settings.json renderer.shadows ("sun": shadow maps instead of the Car_Shadow.CMX blobs) and renderer.timeOfDay
    // ("day" = the original, "dusk", "night", "cycle": a 12-minute day running while racing). Headlights at night.
    void setLighting(bool sunShadows, std::string_view timeOfDay);
    float nightAmount() const { return level_->nightAmount(); }

    scene::Camera camera(const RaceSession& s, double alpha) const;
    // Microphone (set_microphone_location): camera position and right axis in Cine coordinates.
    glm::vec3 listenerPos() const { return micPos_; }
    // Self-tests: the effect particles as last drawn (position sum, count) and the flyover -> chase hand-off glide.
    glm::vec4 smokeProbe() const
    {
        glm::vec4 p{0};
        for (const auto& f : fx_)
            if (f) p += f->drawnProbe();
        return p;
    }
    bool handoff() const { return handoff_; }
    glm::vec3 listenerRight() const { return micRight_; }
    glm::vec3 carPosCine(int car) const; // car root, Cine coordinates (sound positions)

private:
    RaceView() = default;
    struct Pose {
        double dist = 0, lat = 0, heading = 0, pitch = 0, wheel = 0, steer = 0;
        double y = 0, slope = 0; // road height under the car root and road pitch along the car (render space)
    };
    struct Car {
        std::unique_ptr<scene::CarVisual> visual;
        glm::mat4 spawn{1};
        Pose prev, cur;
        double fxTimer = 0; // effect emit timer (vehicle +0x1b8)
        std::array<glm::vec3, 2> skidLast{}; // last laid skid mark per rear tyre, render space (vehicle +0x32c)
        bool skidPrev = false;               // skid flag of the previous frame (vehicle +0x348)
        bool present = false;
        bool grounded = false; // races: the car rests on the level's floor collision (Showroom: spawn height)
    };
    // Skid-mark pool g_SkidMarkPool (0x4a2f88) (Skid_CreatePool (0x467d80)): 2048 entries of position, rotation, age (s; < 0 free).
    struct SkidMark {
        glm::vec3 pos{0}; // render space
        glm::mat3 rot{1};
        float age = -1;
    };
    void laySkid(Car& c, bool skid);
    void addSkid(const glm::vec3& pos, const glm::mat3& rot);
    glm::mat4 carMatrix(const Car& c, double alpha) const;
    // IVP dropped the car onto the level's collision floor; the port's physics is one-dimensional, so the root
    // follows the floor under the car (TRACK_TEST_00 / TRACK_DRAG_01 spawns sit ~0.57 units above the road).
    void settle(const Car& c, Pose& p) const;
    float floorY(const glm::vec3& p, float below) const; // highest floor point under p.xz below `below`; NaN none
    void emitAt(int pkg, const Car& c, std::string_view node, double alpha);
    void effects(Car& c, std::uint32_t events, bool nitro, bool peel, bool skid, bool broken, double dt);

    scene::SceneContext* ctx_ = nullptr;
    std::unique_ptr<scene::LevelScene> level_;
    std::array<Car, 2> cars_;
    std::array<std::unique_ptr<scene::ParticlePackage>, 4> fx_;
    struct CarCam {
        double dist = 0, scale = 0;
        glm::vec3 offset{0}; // render space
    };
    std::array<CarCam, 4> carCams_{};
    int sub_ = 0;
    bool replay_ = false;
    // Chase camera (render space): camera position, look target (+0x3e0), roll (g_ChaseCamRoll (0x4a08a0)), flyover hand-off (+0x2d8).
    // Drawn values keep the previous and the current tick, so frames between ticks interpolate at any frame rate.
    glm::vec3 camPrev_{0}, camCur_{0}, target_{0}, targetPrev_{0}, saved_{0}, savedPrev_{0};
    double roll_ = 0, rollPrev_ = 0, camTimePrev_ = 0, camTimeCur_ = 0;
    bool handoff_ = false;
    glm::vec3 micPos_{0}, micRight_{1, 0, 0};
    std::string timeOfDay_ = "day";
    // Headlight glow billboard (radial texture on a unit quad), drawn additive at night.
    render::TextureHandle glowTex_ = 0;
    render::MeshHandle glowMesh_ = 0;
    std::vector<SkidMark> skids_;
    std::vector<glm::vec3> floor_; // floor collision triangles (3 points each, render space, normal.y > 0.7)
    std::unique_ptr<scene::ModelInstance> skidModel_; // FX_Skidmark.CMX
    double skidMax_ = 0;                              // getMaxTime: animation length
    std::optional<glm::dvec2> orbit_; // showroom azimuth, polar (deg)
    glm::dvec2 orbitPrev_{0};
};

} // namespace hr::race
