#include "scene/level_scene.h"

#include <algorithm>
#include <cmath>

#include "core/ini.h"
#include "core/log.h"
#include "scene/space.h"

namespace hr::scene {

namespace lvl = formats::level;

namespace {

bool iequals(std::string_view a, std::string_view b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::toupper(static_cast<unsigned char>(x)) == std::toupper(static_cast<unsigned char>(y));
           });
}

std::string fileName(std::string_view p)
{
    if (auto s = p.find_last_of("/\\"); s != std::string_view::npos) p.remove_prefix(s + 1);
    return std::string(p);
}

} // namespace

LevelLook readLevelLook(const core::Vfs& vfs, std::string_view levelFile)
{
    LevelLook look;
    const std::string file = fileName(levelFile);
    // Row r of Specularity.ini selects row r of ambients.ini (Level_GetSpecularityRow (0x424cf0) / Level_LoadShowroom (0x41f540)).
    auto spec = vfs.readText("cfg/Specularity.ini");
    auto amb = vfs.readText("cfg/ambients.ini");
    if (!spec) return look;
    core::Tokenizer ts(*spec);
    for (std::size_t r = 0; r < ts.lineCount(); ++r) {
        if (!iequals(ts.token(r, 0), file)) continue;
        constexpr float k = 0.0039216f; // 0x479760
        look.found = true;
        look.specular = glm::vec3(ts.floatToken(r, 1), ts.floatToken(r, 2), ts.floatToken(r, 3)) * k;
        look.specularPower = ts.floatToken(r, 4);
        look.envMap = ts.token(r, 5);
        if (amb) {
            core::Tokenizer ta(*amb);
            look.ambient = glm::vec3(ta.floatToken(r, 1), ta.floatToken(r, 2), ta.floatToken(r, 3)) * k;
        }
        break;
    }
    return look;
}

std::unique_ptr<LevelScene> LevelScene::load(SceneContext& ctx, std::string_view levelFile, std::string& error)
{
    std::string file = fileName(levelFile);
    auto bytes = ctx.vfs().read(levelFile);
    if (!bytes) bytes = ctx.vfs().read("levels/" + file);
    if (!bytes) {
        error = file + ": not found";
        return nullptr;
    }
    auto level = lvl::parse(*bytes, error);
    if (!level) return nullptr;
    std::unique_ptr<LevelScene> s(new LevelScene);
    s->name_ = file.substr(0, file.find('.'));
    for (auto& c : s->name_) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    s->level_ = std::move(*level);
    s->track_ = lvl::trackInfo(s->level_, s->name_);
    s->graphic_ = std::make_unique<ModelInstance>(ctx.model("levels/" + s->name_, s->level_.scene));
    s->graphic_->setLooping(true);
    s->skyNode_ = s->track_.skybox;
    if (s->skyNode_ >= 0) s->graphic_->setNodeHidden(s->skyNode_, true);
    constexpr std::uint32_t kDetailEntity = 0x50021; // cpDetailEntity (docs/re/levels.md)
    for (const auto& e : s->level_.entities)
        if (e.classId == kDetailEntity && e.node >= 0) s->graphic_->setNodeDetail(e.node, true);
    error.clear();
    s->look_ = readLevelLook(ctx.vfs(), file);
    if (!s->look_.envMap.empty()) s->env_.envMap = ctx.textures.file(s->look_.envMap);
    s->env_.specular = s->look_.specular;
    s->env_.specularPower = s->look_.specularPower;
    return s;
}

glm::vec4 LevelScene::clearColor() const { return glm::vec4(level_.scene.backgroundColor, 1.0f); }

void LevelScene::update(double seconds)
{
    prevTime_ = time_;
    time_ += seconds * kKeyFramesPerSecond;
    interpolate(1.0);
}

void LevelScene::interpolate(double alpha)
{
    const double t = prevTime_ + (time_ - prevTime_) * alpha;
    graphic_->setTime(t);
}

std::optional<glm::mat4> LevelScene::spawn(int lane) const
{
    if (lane < 0 || lane > 1 || !track_.spawn[lane]) return std::nullopt;
    return graphic_->nodeWorld(track_.spawn[lane]->node);
}

std::vector<Camera> LevelScene::replayCameras() const
{
    std::vector<Camera> out;
    for (const auto& e : level_.entities) {
        if (!e.camera) continue;
        Camera c = Camera::fromNode(e.node >= 0 ? graphic_->nodeWorld(e.node) : toRender(e.camera->local));
        const double dist = e.camera->dist > 0 ? e.camera->dist : 1.0;
        c.fovY = 2.0f * static_cast<float>(std::atan((e.camera->vmax - e.camera->vmin) * 0.5 / dist));
        c.nearZ = static_cast<float>(e.camera->nearClip);
        c.farZ = static_cast<float>(e.camera->farClip);
        out.push_back(c);
    }
    return out;
}

std::optional<Camera> LevelScene::nodeCamera(std::string_view node, double frames) const
{
    const int n = graphic_->findNode(node);
    if (n < 0) return std::nullopt;
    const auto& scene = level_.scene;
    glm::mat4 m = formats::cmx::sampleNode(scene.nodes[n], frames);
    for (int p = scene.nodes[n].parent, guard = 0; p >= 0 && guard < 256; p = scene.nodes[p].parent, ++guard)
        m = formats::cmx::sampleNode(scene.nodes[p], frames) * m;
    return Camera::fromNode(graphic_->transform() * toRender(m));
}

namespace {

// Port time of day by sun elevation (degrees): tint of the pre-lit (baked daylight) colours and sun colour scale.
struct DayKey {
    float elevation;
    glm::vec3 tint, sun;
};
constexpr DayKey kDayKeys[] = {
    {-90.0f, {0.10f, 0.12f, 0.22f}, {0, 0, 0}},     {-8.0f, {0.12f, 0.14f, 0.26f}, {0, 0, 0}},
    {-2.0f, {0.32f, 0.27f, 0.38f}, {0, 0, 0}},      {3.0f, {0.85f, 0.58f, 0.45f}, {1.0f, 0.55f, 0.30f}},
    {12.0f, {1.0f, 0.88f, 0.78f}, {1.0f, 0.85f, 0.70f}}, {25.0f, {1, 1, 1}, {1, 1, 1}},
    {90.0f, {1, 1, 1}, {1, 1, 1}},
};

float sunElevation(double hours) // 65 degrees at noon, -65 at midnight, 0 at 6:00 and 18:00
{
    return 65.0f * static_cast<float>(std::sin((hours - 6.0) / 24.0 * 2.0 * 3.14159265358979));
}

} // namespace

float LevelScene::nightAmount() const
{
    if (!hours_) return 0.0f;
    const float e = sunElevation(*hours_);
    return 1.0f - glm::smoothstep(-6.0f, 6.0f, e);
}

render::SceneParams LevelScene::sceneParams(const Camera& cam, float aspect) const
{
    render::SceneParams p = levelParams(cam, aspect);
    p.spots = spots_;
    if (hours_ || sunShadows_) {
        // Port lighting aims the sun from where the level places it (far away, aimed at the level; TRACK_TEST_00: 19
        // degrees up, behind the start): the light node's -Y axis. levelParams keeps the original's light axis.
        const auto& nodes = level_.scene.nodes;
        for (std::size_t i = 0; i < nodes.size(); ++i)
            if (nodes[i].light && nodes[i].light->directional) {
                const glm::vec3 pos(graphic_->nodeWorld(static_cast<int>(i))[3]);
                if (glm::length(pos) > 1.0f) p.sun.direction = glm::normalize(-pos);
                break;
            }
    }
    if (hours_) {
        const float e = sunElevation(*hours_);
        std::size_t k = 1;
        while (k + 1 < std::size(kDayKeys) && kDayKeys[k].elevation < e) ++k;
        const DayKey &a = kDayKeys[k - 1], &b = kDayKeys[k];
        const float t = glm::clamp((e - a.elevation) / (b.elevation - a.elevation), 0.0f, 1.0f);
        p.tint = glm::mix(a.tint, b.tint, t);
        const glm::vec3 sunScale = glm::mix(a.sun, b.sun, t);
        // The level sun's compass direction, turning 7.5 degrees an hour around noon.
        glm::vec3 h(p.sun.direction.x, 0, p.sun.direction.z);
        h = glm::length(h) > 1e-4f ? glm::normalize(h) : glm::vec3(0, 0, -1);
        const float turn = glm::radians(static_cast<float>(*hours_ - 12.0) * 7.5f);
        h = glm::vec3(h.x * std::cos(turn) - h.z * std::sin(turn), 0, h.x * std::sin(turn) + h.z * std::cos(turn));
        const float er = glm::radians(std::max(e, 1.0f));
        p.sun.direction = glm::normalize(h * std::cos(er) - glm::vec3(0, std::sin(er), 0));
        p.sun.color *= sunScale;
        p.ambient *= p.tint;
        for (auto& pt : p.points) pt.color *= p.tint;
        p.fogColor *= p.tint;
    }
    if (sunShadows_) {
        p.shadows = true;
        p.shadowRadius = 32.0f;
        p.shadowCenter = cam.position() - glm::normalize(glm::vec3(cam.world[2])) * (p.shadowRadius * 0.6f);
        // Pre-lit shadow strength follows the sun's brightness (none once it has set).
        p.shadowStrength = 0.6f * glm::clamp(glm::dot(p.sun.color, glm::vec3(0.3f, 0.59f, 0.11f)), 0.0f, 1.0f);
    }
    return p;
}

render::SceneParams LevelScene::levelParams(const Camera& cam, float aspect) const
{
    render::SceneParams p;
    p.view = cam.view();
    p.projection = cam.projection(aspect);
    p.cameraPosition = cam.position();
    p.ambient = look_.ambient;
    p.shadows = false; // the original draws Car_Shadow.CMX blobs, no shadow maps
    p.sun.color = glm::vec3(0);
    bool haveSun = false;
    const auto& nodes = level_.scene.nodes;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (!nodes[i].light) continue;
        const auto& l = *nodes[i].light;
        const glm::mat4 w = graphic_->nodeWorld(static_cast<int>(i));
        const glm::vec3 color = l.diffuse * l.intensity;
        if (l.directional && !haveSun) {
            haveSun = true;
            p.sun.direction = glm::normalize(glm::vec3(w * glm::vec4(0, 0, -1, 0))); // Cine +Z
            p.sun.color = color;
        } else if (l.directional) {
            // D3D enables up to 8 lights of any type; the renderer has one sun, so further directional lights
            // become very distant point lights (attenuation ~1 over the level).
            if (p.points.size() < 8) {
                const glm::vec3 dir = glm::normalize(glm::vec3(w * glm::vec4(0, 0, -1, 0)));
                p.points.push_back({-dir * 1.0e5f, color, 1.0e9f});
            }
        } else if (p.points.size() < 8) {
            const float range = static_cast<float>(l.farEnd > 0 ? l.farEnd : (l.range > 0 ? l.range : 100.0f));
            p.points.push_back({glm::vec3(w[3]), color, range});
        }
    }
    if (level_.fog.present && level_.fog.end > level_.fog.start) {
        p.fogColor = level_.fog.color;
        p.fogStart = static_cast<float>(level_.fog.start) * fogScale_;
        p.fogEnd = static_cast<float>(level_.fog.end) * 3.5f * fogScale_; // srFog::process (dx.dll @10029350): end * 3.5
    }
    return p;
}

void LevelScene::render(render::IRenderer& r, const Camera& cam, const render::Rect& viewport,
                        const std::function<void(const DrawContext&)>& extra)
{
    const float aspect = viewport.h > 0 ? static_cast<float>(viewport.w) / static_cast<float>(viewport.h) : 1.0f;
    DrawContext dc;
    dc.renderer = &r;
    dc.env = &env_;
    dc.maxMipLevel = maxMipLevel_;
    const render::SceneParams p = sceneParams(cam, aspect);
    if (skyNode_ >= 0) {
        // "sky Scene": own camera, clip 0.05..10000 (Level_LoadRace (0x41fdf0) @0x420715), no fog, nothing else in it.
        Camera sky = cam;
        // Race trace: sky projection m11 1.569685 vs main 1.920982 (65 vs 55 deg) with the same view. The sky
        // camera copies the main view-plane window but keeps its own distance [INFERENCE: constant ratio].
        sky.fovY = 2.0f * std::atan(std::tan(cam.fovY * 0.5f) * (1.920982f / 1.569685f));
        sky.nearZ = 0.05f;
        sky.farZ = 10000.0f;
        render::SceneParams sp;
        sp.view = sky.view();
        sp.projection = sky.projection(aspect);
        sp.cameraPosition = sky.position();
        sp.shadows = false;
        sp.sun.color = glm::vec3(0);
        sp.tint = p.tint;
        r.setViewport(viewport);
        r.setScene(sp);
        dc.view = sp.view;
        dc.eye = sp.cameraPosition;
        graphic_->drawNode(dc, skyNode_);
    }
    r.setViewport(viewport); // clears depth inside the rect
    r.setScene(p);
    dc.view = p.view;
    dc.eye = p.cameraPosition;
    // Retail lights have Specular 1: scale the material specular so that specularColor * sunColor == it.
    dc.specularScale = glm::vec3(1.0f) / glm::max(levelParams(cam, aspect).sun.color, glm::vec3(1e-3f));
    graphic_->draw(dc);
    if (extra) extra(dc);
}

} // namespace hr::scene
