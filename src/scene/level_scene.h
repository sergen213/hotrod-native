// A loaded LVL as drawn by HotRod.exe (race loader Level_LoadRace (0x41fdf0), showroom Level_LoadShowroom (0x41f540)):
//  - the cpLevelEntity graphic hierarchy (static + vertex/UV-animated meshes, looping level time),
//  - SKYBOX_<LEVEL> reparented into its own "sky Scene" (camera clip 0.05..10000, no fog), drawn first,
//  - cpCMXEntity models (start flares RACE_3/2/1/GO) are not drawn: no original race capture shows them,
//  - linear fog from cpFog + root FogColor, clear colour = root BackgroundColor,
//  - per-level car paint environment / specular (cfg/Specularity.ini) and ambient (cfg/ambients.ini, same row),
//  - srLights (directional => sun, others => points) feeding the candy-coat specular term.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "formats/level.h"
#include "scene/camera.h"
#include "scene/model.h"

namespace hr::scene {

// cfg/Specularity.ini + cfg/ambients.ini row for a level file name (case-insensitive token 0).
struct LevelLook {
    bool found = false;
    glm::vec3 specular{0.0f};
    float specularPower = 0.0f;
    std::string envMap; // VFS path, e.g. "IMAGES\\Candycoat_Showroom.tga"
    glm::vec3 ambient{0.0f};
};
LevelLook readLevelLook(const core::Vfs& vfs, std::string_view levelFile);

class LevelScene {
public:
    // "TRACK_01.LVL", "levels/TRACK_01.LVL"
    static std::unique_ptr<LevelScene> load(SceneContext& ctx, std::string_view levelFile, std::string& error);

    const std::string& name() const { return name_; } // "TRACK_01"
    const formats::level::Level& level() const { return level_; }
    const formats::level::TrackInfo& track() const { return track_; }
    ModelInstance& graphic() { return *graphic_; }
    const Environment& environment() const { return env_; }
    const LevelLook& look() const { return look_; }
    glm::vec4 clearColor() const;

    void update(double seconds); // level animation (water etc.), looping
    // Animation time between the last two update() calls (alpha in [0,1]) for frames drawn between sim ticks.
    void interpolate(double alpha);
    // settings.json renderer.fogDistance: fog start/end multiplier (1 = original).
    void setFogScale(float s) { fogScale_ = s > 0 ? s : 1.0f; }
    // Display > Texture Detail: Low => D3DTSS_MAXMIPLEVEL 1 (half-resolution textures), High => 0.
    void setTextureDetailLow(bool low) { maxMipLevel_ = low ? 1.0f : 0.0f; }
    // Port lighting (settings.json renderer.shadows / renderer.timeOfDay): shadow-mapped sun shadows (the original
    // only has Car_Shadow.CMX blobs) and the hour of day (nullopt = the level's own daylight, as the original).
    void setSunShadows(bool on) { sunShadows_ = on; }
    void setTimeOfDay(std::optional<double> hours) { hours_ = hours; }
    float nightAmount() const; // 0 in daylight .. 1 at night (sunset band around 18:00)
    void setSpots(std::vector<render::SpotLight> spots) { spots_ = std::move(spots); } // car lights of the next render
    // Street-lamp heads (render space, port night lighting): the light ends of every lamp post model
    // (STREETLIGHT, LAMPPOST, LIGHTPOST, LAMP_PARKINGLOT, LIGHT_BANNER_LAMP). At night the nearest light the road.
    const std::vector<glm::vec3>& streetLights() const { return streetLights_; }

    // Render-space transforms / cameras.
    std::optional<glm::mat4> spawn(int lane) const; // SPAWNPOINT01/02 (lane 0/1)
    std::vector<Camera> replayCameras() const;      // CAMERA_REPLAY_OBJ cpCameraEntities
    std::optional<Camera> nodeCamera(std::string_view node, double frames) const; // STARTCAM / ENDCAM at a key time

    // The level's lights and fog with the port lighting applied.
    render::SceneParams sceneParams(const Camera& cam, float aspect) const;
    // Queues the sky pass and the level pass into `viewport` (between beginFrame and endFrame). `extra` draws
    // more objects (cars, particles) into the level pass with the level's DrawContext.
    void render(render::IRenderer& r, const Camera& cam, const render::Rect& viewport,
                const std::function<void(const DrawContext&)>& extra = {});

private:
    render::SceneParams levelParams(const Camera& cam, float aspect) const; // as the original lights the level
    std::string name_;
    formats::level::Level level_;
    formats::level::TrackInfo track_;
    std::unique_ptr<ModelInstance> graphic_;
    LevelLook look_;
    Environment env_;
    int skyNode_ = -1;
    float maxMipLevel_ = 0.0f;
    double time_ = 0, prevTime_ = 0;
    float fogScale_ = 1.0f;
    bool sunShadows_ = false;
    std::optional<double> hours_;
    std::vector<render::SpotLight> spots_;
    std::vector<glm::vec3> streetLights_;
};

} // namespace hr::scene
