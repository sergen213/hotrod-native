// Vulkan 1.3 implementation of IRenderer. Mirrors the GL backend: shared GLSL sources (compiled with
// -DVULKAN), CPU-built mip chains (render/canvas.h), identical draw ordering/sorting and blend state.
//
// Frame structure: everything renders into an offscreen RGBA8 UNORM colour target (+ D32 depth, optional
// MSAA colour/depth resolved into it). endFrame blits it to the acquired swapchain image. readback() copies
// the offscreen target, which therefore always holds the last presented frame. Hidden windows skip
// acquire/present entirely (offscreen-only), so self-tests never block on an unmapped surface.
#include "render_vk/vk_renderer.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <tuple>
#include <optional>
#include <unordered_map>
#include <utility>

#include <SDL3/SDL_video.h>
#include <SDL3/SDL_vulkan.h>
#include <glm/gtc/type_ptr.hpp>
#include <volk.h>

#include "render/canvas.h"
#include "render/shader_interface.h"
#include "render_vk/vk_alloc.h"

namespace hr::render::vk {

namespace {

const std::uint32_t kSceneVert[] = {
#include "spv/scene.vert.spv.inc"
};
const std::uint32_t kSceneFrag[] = {
#include "spv/scene.frag.spv.inc"
};
const std::uint32_t kShadowVert[] = {
#include "spv/shadow.vert.spv.inc"
};
const std::uint32_t kShadowFrag[] = {
#include "spv/shadow.frag.spv.inc"
};
const std::uint32_t kSpriteVert[] = {
#include "spv/sprite.vert.spv.inc"
};
const std::uint32_t kSpriteFrag[] = {
#include "spv/sprite.frag.spv.inc"
};

std::atomic<std::uint32_t> g_validationMessages{0};

constexpr std::uint32_t kFramesInFlight = 2;
constexpr VkFormat kColorFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;
constexpr VkDeviceSize kRingChunkSize = 8ull << 20;
// Shaders negate clip y (positive-height viewport). Vulkan area sign is defined in y-down framebuffer space, so
// the y negation and the y-down axis cancel: GL CCW front faces stay VK_FRONT_FACE_COUNTER_CLOCKWISE (verified
// against the GL backend with tools/rendercompare).
constexpr VkFrontFace kFrontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;

void blendState(BlendMode b, VkPipelineColorBlendAttachmentState& cb)
{
    auto set = [&](VkBlendFactor src, VkBlendFactor dst) {
        cb.blendEnable = VK_TRUE;
        cb.srcColorBlendFactor = cb.srcAlphaBlendFactor = src;
        cb.dstColorBlendFactor = cb.dstAlphaBlendFactor = dst;
        cb.colorBlendOp = cb.alphaBlendOp = VK_BLEND_OP_ADD;
    };
    switch (b) {
    case BlendMode::AlphaBlend: set(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA); break;
    case BlendMode::Additive: set(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE); break;
    case BlendMode::Modulate: set(VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ZERO); break;
    default: cb.blendEnable = VK_FALSE; break;
    }
}

VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                             VkDebugUtilsMessageTypeFlagsEXT,
                                             const VkDebugUtilsMessengerCallbackDataEXT* data, void*)
{
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        ++g_validationMessages;
        std::fprintf(stderr, "[vulkan-validation] %s\n", data && data->pMessage ? data->pMessage : "(null)");
    }
    return VK_FALSE;
}

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    Allocation mem;
    VkDeviceSize size = 0;
};

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    Allocation mem;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

struct Texture {
    Image img;
    VkSampler sampler = VK_NULL_HANDLE;
    VkSampler isoSampler = VK_NULL_HANDLE; // same filtering without anisotropy (sprites, !Material::anisotropic)
    std::uint32_t width = 0, height = 0, mips = 1;
    std::uint64_t serial = 0;
};

struct Mesh {
    Buffer vb, ib;
    std::uint32_t vertexCount = 0, indexCount = 0;
    PrimitiveTopology topology = PrimitiveTopology::Triangles;
    bool dynamic = false;
    // Dynamic meshes: CPU copy re-streamed into the frame ring the first time it is drawn each frame.
    std::vector<Vertex> cpuVertices;
    std::vector<std::uint32_t> cpuIndices;
    std::uint64_t streamedFrame = ~0ull;
    VkBuffer streamBuf = VK_NULL_HANDLE;
    VkDeviceSize streamVOff = 0, streamIOff = 0;
};

template <class T>
class Pool {
public:
    std::uint32_t add(T&& v)
    {
        if (!free_.empty()) {
            const std::uint32_t i = free_.back();
            free_.pop_back();
            items_[i] = std::move(v);
            return i + 1;
        }
        items_.emplace_back(std::move(v));
        return std::uint32_t(items_.size());
    }
    T* get(std::uint32_t h) { return h && h <= items_.size() && items_[h - 1] ? &*items_[h - 1] : nullptr; }
    void remove(std::uint32_t h)
    {
        items_[h - 1].reset();
        free_.push_back(h - 1);
    }
    template <class F> void forEach(F&& f)
    {
        for (auto& i : items_)
            if (i)
                f(*i);
    }
    void clear()
    {
        items_.clear();
        free_.clear();
    }

private:
    std::vector<std::optional<T>> items_;
    std::vector<std::uint32_t> free_;
};

struct RingChunk {
    Buffer buf;
    VkDeviceSize used = 0;
    VkDescriptorSet set0 = VK_NULL_HANDLE;       // frame UBO + real shadow map
    VkDescriptorSet set0Shadow = VK_NULL_HANDLE; // frame UBO + dummy shadow map (shadow pass itself)
};

struct RingAlloc {
    std::uint32_t chunk = 0;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    void* ptr = nullptr;
};

struct FrameSlot {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore acquired = VK_NULL_HANDLE;
    std::vector<RingChunk> ring;
    std::vector<VkDescriptorPool> descPools;
    std::uint32_t descPoolCursor = 0;
    std::map<std::tuple<std::uint32_t, std::uint64_t, std::uint64_t, std::uint64_t, bool>, VkDescriptorSet> set1Cache;
    VkQueryPool queries = VK_NULL_HANDLE;
    bool submitted = false;
    bool timestamped = false;
    std::vector<std::function<void()>> garbage;
};

struct PipelineKey {
    std::uint8_t kind = 0; // 0 scene, 1 shadow, 2 sprite
    std::uint8_t blend = 0;
    std::uint8_t cull = 0;
    std::uint8_t depthTest = 0;
    std::uint8_t depthWrite = 0;
    std::uint8_t topology = 0;
    std::uint32_t pack() const
    {
        return std::uint32_t(kind) | std::uint32_t(blend) << 4 | std::uint32_t(cull) << 8 |
               std::uint32_t(depthTest) << 12 | std::uint32_t(depthWrite) << 13 | std::uint32_t(topology) << 16;
    }
};

struct DrawRec {
    VkBuffer vb = VK_NULL_HANDLE, ib = VK_NULL_HANDLE;
    VkDeviceSize vOff = 0, iOff = 0;
    bool indexed = false;
    std::uint32_t first = 0, count = 0;
    PrimitiveTopology topology = PrimitiveTopology::Triangles;
    DrawItem item; // material/model/sortDepth as submitted
};

struct SpriteBatch {
    TextureHandle texture = 0;
    BlendMode blend = BlendMode::AlphaBlend;
    std::uint32_t firstVertex = 0, vertexCount = 0;
};

class VkRendererImpl final : public IRenderer {
public:
    ~VkRendererImpl() override { shutdown(); }

    bool init(SDL_Window* window, const InitOptions& opts, std::string& error);

    Backend backend() const override { return Backend::Vulkan; }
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
    void shutdown();
    void collectGpuTime(FrameSlot& f);
    bool createInstance(std::string& error);
    bool pickDevice(std::string& error);
    bool createDevice(std::string& error);
    bool createSwapchain();
    void destroySwapchain();
    bool createTargets(std::uint32_t w, std::uint32_t h);
    void destroyTargets();
    bool createPipelineObjects(std::string& error);
    VkPipeline pipeline(const PipelineKey& key);

    // hostPreferred: extra properties preferred for host-visible buffers (default: device-local, e.g. ReBAR VRAM).
    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible, Buffer& out,
                      VkMemoryPropertyFlags hostPreferred = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    void destroyBuffer(Buffer& b);
    bool createImage(std::uint32_t w, std::uint32_t h, std::uint32_t mips, VkFormat fmt, VkImageUsageFlags usage,
                     VkSampleCountFlagBits samples, VkImageAspectFlags aspect, Image& out, const char* name);
    void destroyImage(Image& img);
    void setName(VkObjectType type, std::uint64_t handle, const char* name);
    void immediate(const std::function<void(VkCommandBuffer)>& record);
    void deferDestroy(std::function<void()> fn) { frames_[slot_].garbage.push_back(std::move(fn)); }
    VkSampler sampler(Filter f, Wrap u, Wrap v, bool mips, bool aniso = true);
    void uploadTexture(Texture& t, std::span<const std::uint8_t> rgba, bool mips);
    bool uploadMeshStatic(Mesh& m, std::span<const Vertex> v, std::span<const std::uint32_t> idx);

    RingAlloc ringAlloc(VkDeviceSize size, VkDeviceSize align);
    VkDescriptorSet allocSet(VkDescriptorSetLayout layout);
    VkDescriptorSet set0For(std::uint32_t chunk, bool shadowPass);
    VkDescriptorSet set1For(std::uint32_t chunk, TextureHandle base, TextureHandle second, TextureHandle env, bool aniso);
    Texture& texOrWhite(TextureHandle h);

    static void barrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout from,
                        VkImageLayout to, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                        VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess, std::uint32_t mips = 1);
    void beginMainRendering(bool clear);
    void endMainRendering();
    void applyViewport(VkCommandBuffer cmd, const Rect& r, std::uint32_t fbW, std::uint32_t fbH);
    void flush();
    void flushScene();
    void flushSprites();
    void renderShadowMap(RingAlloc frameUbo);
    void recordDraw(VkCommandBuffer cmd, const DrawRec& d, std::uint8_t kind, RingAlloc frameUbo, VkPipelineLayout,
                    VkPipeline& bound);

    SDL_Window* window_ = nullptr;
    InitOptions opts_;
    Capabilities caps_;
    bool vsync_ = true;

    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    PFN_vkSetDebugUtilsObjectNameEXT setObjectName_ = nullptr;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice phys_ = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties physProps_{};
    VkDevice device_ = VK_NULL_HANDLE;
    std::uint32_t queueFamily_ = 0;
    VkQueue queue_ = VK_NULL_HANDLE;
    Allocator alloc_;
    bool timestampsSupported_ = false;
    bool anisotropySupported_ = false;
    VkSampleCountFlagBits samples_ = VK_SAMPLE_COUNT_1_BIT;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swapFormat_ = VK_FORMAT_UNDEFINED;
    VkExtent2D swapExtent_{};
    std::vector<VkImage> swapImages_;
    std::vector<VkSemaphore> renderDone_; // one per swapchain image
    bool swapchainDirty_ = false;

    Image color_, msaaColor_, depth_, shadowMap_, dummyShadow_;
    std::uint32_t targetW_ = 0, targetH_ = 0;
    bool haveFrame_ = false; // offscreen target holds a completed frame

    VkCommandPool immPool_ = VK_NULL_HANDLE;
    VkFence immFence_ = VK_NULL_HANDLE;

    VkDescriptorSetLayout set0Layout_ = VK_NULL_HANDLE, set1Layout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipeLayout_ = VK_NULL_HANDLE;
    VkPipelineCache pipeCache_ = VK_NULL_HANDLE;
    VkShaderModule modules_[6]{};
    std::unordered_map<std::uint32_t, VkPipeline> pipelines_;
    std::unordered_map<std::uint32_t, VkSampler> samplers_;
    VkSampler shadowSampler_ = VK_NULL_HANDLE;

    Pool<Texture> textures_;
    Pool<Mesh> meshes_;
    std::uint64_t textureSerial_ = 0;
    TextureHandle white_ = 0;

    std::array<FrameSlot, kFramesInFlight> frames_{};
    std::uint32_t slot_ = 0;
    std::uint64_t frameNumber_ = 0;
    bool inFrame_ = false;
    bool rendering_ = false;
    bool presentThisFrame_ = false;
    bool lost_ = false; // VK_ERROR_DEVICE_LOST / SURFACE_LOST seen: only destruction is valid now
    std::uint32_t imageIndex_ = 0;

    // Current pass state.
    enum class Mode { None, Scene, Canvas } mode_ = Mode::None;
    Rect viewport_{};
    SceneParams scene_;
    std::vector<DrawRec> draws_;
    std::vector<DrawItem> items_; // draws_[i].item, contiguous for the shared shader_interface helpers
    glm::vec2 canvasSize_{800, 600};
    Rect canvasRect_{};
    std::vector<SpriteVertex> spriteVerts_;
    std::vector<SpriteBatch> spriteBatches_;

    FrameStats curStats_, lastStats_;
    glm::vec4 clearColor_{0.0f};
};

// ----------------------------------------------------------------------------------------------------------
// Init / shutdown

bool VkRendererImpl::createInstance(std::string& error)
{
    // volk: no link-time libvulkan/vulkan-1.dll, so a machine without Vulkan still starts (GL fallback). Same
    // loader SDL opened for this window.
    auto gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    if (!gipa) {
        error = std::string("Vulkan loader: ") + SDL_GetError();
        return false;
    }
    volkInitializeCustom(gipa);
    Uint32 extCount = 0;
    const char* const* sdlExt = SDL_Vulkan_GetInstanceExtensions(&extCount);
    if (!sdlExt) {
        error = std::string("SDL_Vulkan_GetInstanceExtensions: ") + SDL_GetError();
        return false;
    }
    std::vector<const char*> exts(sdlExt, sdlExt + extCount);
    std::vector<const char*> layers;
    if (opts_.validation) {
        std::uint32_t n = 0;
        vkEnumerateInstanceLayerProperties(&n, nullptr);
        std::vector<VkLayerProperties> lp(n);
        vkEnumerateInstanceLayerProperties(&n, lp.data());
        const bool haveLayer = std::ranges::any_of(
            lp, [](const VkLayerProperties& p) { return std::strcmp(p.layerName, "VK_LAYER_KHRONOS_validation") == 0; });
        if (haveLayer)
            layers.push_back("VK_LAYER_KHRONOS_validation");
        else
            std::fprintf(stderr, "[vulkan] validation requested but VK_LAYER_KHRONOS_validation is missing\n");
    }
    // Debug utils for object names and (with validation) the messenger.
    std::uint32_t n = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> ep(n);
    vkEnumerateInstanceExtensionProperties(nullptr, &n, ep.data());
    const bool haveDebugUtils = std::ranges::any_of(
        ep, [](const VkExtensionProperties& p) { return std::strcmp(p.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0; });
    if (haveDebugUtils)
        exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Hot Rod: American Street Drag";
    app.pEngineName = "hotrod_native";
    app.apiVersion = VK_API_VERSION_1_3;

    VkDebugUtilsMessengerCreateInfoEXT dbg{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    dbg.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    dbg.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                      VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    dbg.pfnUserCallback = debugCallback;

    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = std::uint32_t(exts.size());
    ci.ppEnabledExtensionNames = exts.data();
    ci.enabledLayerCount = std::uint32_t(layers.size());
    ci.ppEnabledLayerNames = layers.data();
    if (haveDebugUtils && !layers.empty())
        ci.pNext = &dbg; // also covers instance creation/destruction
    if (VkResult r = vkCreateInstance(&ci, nullptr, &instance_); r != VK_SUCCESS) {
        error = "vkCreateInstance failed (" + std::to_string(int(r)) + ")";
        return false;
    }
    volkLoadInstance(instance_);
    if (haveDebugUtils) {
        setObjectName_ = reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(
            vkGetInstanceProcAddr(instance_, "vkSetDebugUtilsObjectNameEXT"));
        if (!layers.empty()) {
            auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
            if (create)
                create(instance_, &dbg, nullptr, &messenger_);
        }
    }
    if (!SDL_Vulkan_CreateSurface(window_, instance_, nullptr, &surface_)) {
        error = std::string("SDL_Vulkan_CreateSurface: ") + SDL_GetError();
        return false;
    }
    return true;
}

bool VkRendererImpl::pickDevice(std::string& error)
{
    std::uint32_t n = 0;
    vkEnumeratePhysicalDevices(instance_, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(instance_, &n, devs.data());
    int bestScore = -1;
    for (VkPhysicalDevice d : devs) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(d, &p);
        if (p.apiVersion < VK_API_VERSION_1_3)
            continue;
        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        f2.pNext = &f13;
        vkGetPhysicalDeviceFeatures2(d, &f2);
        if (!f13.dynamicRendering || !f13.synchronization2)
            continue;
        std::uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qp(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qp.data());
        for (std::uint32_t q = 0; q < qn; ++q) {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(d, q, surface_, &present);
            if (!(qp[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) || !present)
                continue;
            const int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 3
                              : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                                                                                       : 1;
            if (score > bestScore) {
                bestScore = score;
                phys_ = d;
                queueFamily_ = q;
                timestampsSupported_ = qp[q].timestampValidBits > 0 && p.limits.timestampComputeAndGraphics;
            }
            break;
        }
    }
    if (!phys_) {
        error = "no Vulkan 1.3 device with dynamicRendering+synchronization2 and presentation support";
        return false;
    }
    vkGetPhysicalDeviceProperties(phys_, &physProps_);
    return true;
}

bool VkRendererImpl::createDevice(std::string& error)
{
    VkPhysicalDeviceFeatures supported;
    vkGetPhysicalDeviceFeatures(phys_, &supported);
    anisotropySupported_ = supported.samplerAnisotropy;

    const float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = queueFamily_;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;

    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE;
    f13.synchronization2 = VK_TRUE;
    f13.shaderDemoteToHelperInvocation = VK_TRUE; // glslc lowers `discard` to demote (core 1.3, mandatory)
    VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    f12.pNext = &f13;
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    f2.pNext = &f12;
    f2.features.samplerAnisotropy = anisotropySupported_;

    const char* exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    ci.pNext = &f2;
    ci.queueCreateInfoCount = 1;
    ci.pQueueCreateInfos = &qci;
    ci.enabledExtensionCount = 1;
    ci.ppEnabledExtensionNames = exts;
    if (VkResult r = vkCreateDevice(phys_, &ci, nullptr, &device_); r != VK_SUCCESS) {
        error = "vkCreateDevice failed (" + std::to_string(int(r)) + ")";
        return false;
    }
    vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);
    alloc_.init(phys_, device_);

    caps_.deviceName = physProps_.deviceName;
    const std::uint32_t dv = physProps_.driverVersion;
    caps_.driverVersion = std::to_string(VK_API_VERSION_MAJOR(dv)) + "." + std::to_string(VK_API_VERSION_MINOR(dv)) +
                          "." + std::to_string(VK_API_VERSION_PATCH(dv));
    caps_.maxTextureSize = physProps_.limits.maxImageDimension2D;
    caps_.maxAnisotropy = anisotropySupported_ ? physProps_.limits.maxSamplerAnisotropy : 1.0f;

    const VkSampleCountFlags counts =
        physProps_.limits.framebufferColorSampleCounts & physProps_.limits.framebufferDepthSampleCounts;
    for (int s = std::clamp(opts_.msaaSamples, 1, 64); s > 1; s /= 2)
        if (counts & VkSampleCountFlags(s)) {
            samples_ = VkSampleCountFlagBits(s);
            break;
        }
    return true;
}

bool VkRendererImpl::init(SDL_Window* window, const InitOptions& opts, std::string& error)
{
    window_ = window;
    opts_ = opts;
    vsync_ = opts.vsync;
    if (!createInstance(error) || !pickDevice(error) || !createDevice(error))
        return false;

    for (auto& f : frames_) {
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.queueFamilyIndex = queueFamily_;
        pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        vkCreateCommandPool(device_, &pci, nullptr, &f.pool);
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = f.pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        vkAllocateCommandBuffers(device_, &ai, &f.cmd);
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkCreateFence(device_, &fci, nullptr, &f.fence);
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(device_, &sci, nullptr, &f.acquired);
        if (timestampsSupported_) {
            VkQueryPoolCreateInfo qci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qci.queryType = VK_QUERY_TYPE_TIMESTAMP;
            qci.queryCount = 2;
            vkCreateQueryPool(device_, &qci, nullptr, &f.queries);
        }
    }
    {
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.queueFamilyIndex = queueFamily_;
        pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        vkCreateCommandPool(device_, &pci, nullptr, &immPool_);
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        vkCreateFence(device_, &fci, nullptr, &immFence_);
    }

    if (!createPipelineObjects(error))
        return false;

    // Shadow map (fixed size) + 1x1 dummy bound while the shadow map itself is being rendered.
    const VkImageUsageFlags shadowUsage =
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!createImage(kShadowMapSize, kShadowMapSize, 1, kDepthFormat, shadowUsage, VK_SAMPLE_COUNT_1_BIT,
                     VK_IMAGE_ASPECT_DEPTH_BIT, shadowMap_, "shadowMap") ||
        !createImage(1, 1, 1, kDepthFormat, shadowUsage, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_DEPTH_BIT,
                     dummyShadow_, "dummyShadow")) {
        error = "failed to allocate shadow map";
        return false;
    }
    immediate([&](VkCommandBuffer cmd) {
        // Shadow map starts cleared to 1.0 (fully lit) so a scene with shadows on but no casters is unaffected.
        for (Image* img : {&shadowMap_, &dummyShadow_}) {
            barrier(cmd, img->image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                    VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            VkClearDepthStencilValue cv{1.0f, 0};
            VkImageSubresourceRange range{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            vkCmdClearDepthStencilImage(cmd, img->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cv, 1, &range);
            barrier(cmd, img->image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
            img->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
    });

    const std::uint8_t whitePx[4] = {255, 255, 255, 255};
    TextureDesc wd;
    wd.width = wd.height = 1;
    wd.pixels = whitePx;
    wd.generateMips = false;
    wd.filter = Filter::Nearest;
    wd.debugName = "white";
    white_ = createTexture(wd);
    if (!white_) {
        error = "failed to create white texture";
        return false;
    }

    if (!createSwapchain()) {
        error = "failed to create swapchain";
        return false;
    }
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    if (!createTargets(std::uint32_t(std::max(w, 1)), std::uint32_t(std::max(h, 1)))) {
        error = "failed to create render targets";
        return false;
    }
    return true;
}

void VkRendererImpl::shutdown()
{
    if (!device_) {
        if (surface_)
            vkDestroySurfaceKHR(instance_, surface_, nullptr);
        if (instance_)
            vkDestroyInstance(instance_, nullptr);
        surface_ = VK_NULL_HANDLE;
        instance_ = VK_NULL_HANDLE;
        return;
    }
    vkDeviceWaitIdle(device_);
    for (auto& f : frames_) {
        for (auto& g : f.garbage)
            g();
        f.garbage.clear();
        for (auto& c : f.ring)
            destroyBuffer(c.buf);
        for (auto p : f.descPools)
            vkDestroyDescriptorPool(device_, p, nullptr);
        if (f.queries)
            vkDestroyQueryPool(device_, f.queries, nullptr);
        vkDestroySemaphore(device_, f.acquired, nullptr);
        vkDestroyFence(device_, f.fence, nullptr);
        vkDestroyCommandPool(device_, f.pool, nullptr);
    }
    textures_.forEach([&](Texture& t) { destroyImage(t.img); });
    textures_.clear();
    meshes_.forEach([&](Mesh& m) {
        destroyBuffer(m.vb);
        destroyBuffer(m.ib);
    });
    meshes_.clear();
    destroyTargets();
    destroyImage(shadowMap_);
    destroyImage(dummyShadow_);
    destroySwapchain();
    for (auto& [k, p] : pipelines_)
        vkDestroyPipeline(device_, p, nullptr);
    for (auto& [k, s] : samplers_)
        vkDestroySampler(device_, s, nullptr);
    if (shadowSampler_)
        vkDestroySampler(device_, shadowSampler_, nullptr);
    for (auto m : modules_)
        if (m)
            vkDestroyShaderModule(device_, m, nullptr);
    vkDestroyPipelineCache(device_, pipeCache_, nullptr);
    vkDestroyPipelineLayout(device_, pipeLayout_, nullptr);
    vkDestroyDescriptorSetLayout(device_, set0Layout_, nullptr);
    vkDestroyDescriptorSetLayout(device_, set1Layout_, nullptr);
    vkDestroyFence(device_, immFence_, nullptr);
    vkDestroyCommandPool(device_, immPool_, nullptr);
    alloc_.shutdown();
    vkDestroyDevice(device_, nullptr);
    device_ = VK_NULL_HANDLE;
    vkDestroySurfaceKHR(instance_, surface_, nullptr);
    if (messenger_) {
        auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
        if (destroy)
            destroy(instance_, messenger_, nullptr);
    }
    vkDestroyInstance(instance_, nullptr);
    surface_ = VK_NULL_HANDLE;
    instance_ = VK_NULL_HANDLE;
}

// ----------------------------------------------------------------------------------------------------------
// Swapchain and render targets

bool VkRendererImpl::createSwapchain()
{
    VkSurfaceCapabilitiesKHR sc;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys_, surface_, &sc) != VK_SUCCESS)
        return false;
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    VkExtent2D extent = sc.currentExtent;
    if (extent.width == 0xFFFFFFFFu) {
        extent.width = std::clamp(std::uint32_t(std::max(w, 1)), sc.minImageExtent.width, sc.maxImageExtent.width);
        extent.height = std::clamp(std::uint32_t(std::max(h, 1)), sc.minImageExtent.height, sc.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0)
        return true; // minimised: keep the old (or no) swapchain, retry later

    std::uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &n, formats.data());
    VkSurfaceFormatKHR fmt = formats.empty() ? VkSurfaceFormatKHR{} : formats[0];
    // UNORM: colour values are written verbatim like the original D3D8 game (no sRGB encode on blit).
    for (const auto& f : formats)
        if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            fmt = f;
            break;
        }

    vkGetPhysicalDeviceSurfacePresentModesKHR(phys_, surface_, &n, nullptr);
    std::vector<VkPresentModeKHR> modes(n);
    vkGetPhysicalDeviceSurfacePresentModesKHR(phys_, surface_, &n, modes.data());
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync_) {
        for (VkPresentModeKHR want : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR})
            if (std::ranges::find(modes, want) != modes.end()) {
                mode = want;
                break;
            }
    }

    std::uint32_t imageCount = std::max(sc.minImageCount + 1, 3u);
    if (sc.maxImageCount)
        imageCount = std::min(imageCount, sc.maxImageCount);

    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = surface_;
    ci.minImageCount = imageCount;
    ci.imageFormat = fmt.format;
    ci.imageColorSpace = fmt.colorSpace;
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = (sc.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                          ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                          : sc.currentTransform;
    ci.compositeAlpha = (sc.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                            ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                            : VkCompositeAlphaFlagBitsKHR(sc.supportedCompositeAlpha & -sc.supportedCompositeAlpha);
    ci.presentMode = mode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = swapchain_;
    VkSwapchainKHR sw = VK_NULL_HANDLE;
    if (vkCreateSwapchainKHR(device_, &ci, nullptr, &sw) != VK_SUCCESS)
        return false;
    destroySwapchain();
    swapchain_ = sw;
    swapFormat_ = fmt.format;
    swapExtent_ = extent;
    vkGetSwapchainImagesKHR(device_, swapchain_, &n, nullptr);
    swapImages_.resize(n);
    vkGetSwapchainImagesKHR(device_, swapchain_, &n, swapImages_.data());
    renderDone_.resize(n);
    for (auto& s : renderDone_) {
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(device_, &sci, nullptr, &s);
    }
    swapchainDirty_ = false;
    return true;
}

void VkRendererImpl::destroySwapchain()
{
    if (!swapchain_)
        return;
    vkDeviceWaitIdle(device_);
    for (auto s : renderDone_)
        vkDestroySemaphore(device_, s, nullptr);
    renderDone_.clear();
    swapImages_.clear();
    vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
}

bool VkRendererImpl::createTargets(std::uint32_t w, std::uint32_t h)
{
    destroyTargets();
    targetW_ = w;
    targetH_ = h;
    haveFrame_ = false;
    const VkImageUsageFlags colorUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (!createImage(w, h, 1, kColorFormat, colorUsage, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT, color_,
                     "colorTarget") ||
        !createImage(w, h, 1, kDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, samples_,
                     VK_IMAGE_ASPECT_DEPTH_BIT, depth_, "depthTarget"))
        return false;
    if (samples_ != VK_SAMPLE_COUNT_1_BIT &&
        !createImage(w, h, 1, kColorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, samples_, VK_IMAGE_ASPECT_COLOR_BIT,
                     msaaColor_, "msaaColor"))
        return false;
    return true;
}

void VkRendererImpl::destroyTargets()
{
    if (color_.image || depth_.image)
        vkDeviceWaitIdle(device_);
    destroyImage(color_);
    destroyImage(depth_);
    destroyImage(msaaColor_);
}

// ----------------------------------------------------------------------------------------------------------
// Resource helpers

void VkRendererImpl::setName(VkObjectType type, std::uint64_t handle, const char* name)
{
    if (!setObjectName_ || !name || !*name)
        return;
    VkDebugUtilsObjectNameInfoEXT ni{VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT};
    ni.objectType = type;
    ni.objectHandle = handle;
    ni.pObjectName = name;
    setObjectName_(device_, &ni);
}

bool VkRendererImpl::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible, Buffer& out,
                                  VkMemoryPropertyFlags hostPreferred)
{
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = std::max<VkDeviceSize>(size, 4);
    ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device_, &ci, nullptr, &out.buffer) != VK_SUCCESS)
        return false;
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device_, out.buffer, &req);
    const bool ok =
        hostVisible ? alloc_.allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                      hostPreferred, true, out.mem)
                    : alloc_.allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, true, out.mem);
    if (!ok || vkBindBufferMemory(device_, out.buffer, out.mem.memory, out.mem.offset) != VK_SUCCESS) {
        alloc_.free(out.mem);
        vkDestroyBuffer(device_, out.buffer, nullptr);
        out = Buffer{};
        return false;
    }
    out.size = ci.size;
    return true;
}

void VkRendererImpl::destroyBuffer(Buffer& b)
{
    if (b.buffer)
        vkDestroyBuffer(device_, b.buffer, nullptr);
    alloc_.free(b.mem);
    b = Buffer{};
}

bool VkRendererImpl::createImage(std::uint32_t w, std::uint32_t h, std::uint32_t mips, VkFormat fmt,
                                 VkImageUsageFlags usage, VkSampleCountFlagBits samples, VkImageAspectFlags aspect,
                                 Image& out, const char* name)
{
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent = {w, h, 1};
    ci.mipLevels = mips;
    ci.arrayLayers = 1;
    ci.samples = samples;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(device_, &ci, nullptr, &out.image) != VK_SUCCESS)
        return false;
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(device_, out.image, &req);
    if (!alloc_.allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, false, out.mem) ||
        vkBindImageMemory(device_, out.image, out.mem.memory, out.mem.offset) != VK_SUCCESS) {
        destroyImage(out);
        return false;
    }
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = out.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange = {aspect, 0, mips, 0, 1};
    if (vkCreateImageView(device_, &vi, nullptr, &out.view) != VK_SUCCESS) {
        destroyImage(out);
        return false;
    }
    out.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    setName(VK_OBJECT_TYPE_IMAGE, std::uint64_t(out.image), name);
    return true;
}

void VkRendererImpl::destroyImage(Image& img)
{
    if (img.view)
        vkDestroyImageView(device_, img.view, nullptr);
    if (img.image)
        vkDestroyImage(device_, img.image, nullptr);
    alloc_.free(img.mem);
    img = Image{};
}

void VkRendererImpl::immediate(const std::function<void(VkCommandBuffer)>& record)
{
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = immPool_;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    vkAllocateCommandBuffers(device_, &ai, &cmd);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    record(cmd);
    vkEndCommandBuffer(cmd);
    VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cbi.commandBuffer = cmd;
    VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    si.commandBufferInfoCount = 1;
    si.pCommandBufferInfos = &cbi;
    vkQueueSubmit2(queue_, 1, &si, immFence_);
    vkWaitForFences(device_, 1, &immFence_, VK_TRUE, UINT64_MAX);
    vkResetFences(device_, 1, &immFence_);
    vkFreeCommandBuffers(device_, immPool_, 1, &cmd);
}

void VkRendererImpl::barrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout from,
                             VkImageLayout to, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                             VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess, std::uint32_t mips)
{
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage;
    b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {aspect, 0, mips, 0, 1};
    VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    di.imageMemoryBarrierCount = 1;
    di.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &di);
}

VkSampler VkRendererImpl::sampler(Filter f, Wrap u, Wrap v, bool mips, bool aniso)
{
    const std::uint32_t key = std::uint32_t(f) | std::uint32_t(u) << 4 | std::uint32_t(v) << 8 | std::uint32_t(mips) << 12 |
                              std::uint32_t(aniso) << 13;
    if (auto it = samplers_.find(key); it != samplers_.end())
        return it->second;
    auto addr = [](Wrap w) {
        return w == Wrap::Repeat ? VK_SAMPLER_ADDRESS_MODE_REPEAT
               : w == Wrap::Clamp ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE
                                  : VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    };
    VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    // docs/RENDERING.md "Textures": Nearest/Linear sample the base level only; Trilinear uses mips + aniso.
    const bool tri = f == Filter::Trilinear && mips;
    ci.magFilter = f == Filter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    ci.minFilter = ci.magFilter;
    ci.mipmapMode = tri ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    ci.addressModeU = addr(u);
    ci.addressModeV = addr(v);
    ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    ci.minLod = 0.0f;
    ci.maxLod = tri ? VK_LOD_CLAMP_NONE : 0.0f;
    const float maxAniso = std::min(opts_.anisotropy, caps_.maxAnisotropy);
    ci.anisotropyEnable = aniso && tri && anisotropySupported_ && maxAniso > 1.0f;
    ci.maxAnisotropy = ci.anisotropyEnable ? maxAniso : 1.0f;
    VkSampler s = VK_NULL_HANDLE;
    vkCreateSampler(device_, &ci, nullptr, &s);
    samplers_[key] = s;
    return s;
}

// ----------------------------------------------------------------------------------------------------------
// Textures

void VkRendererImpl::uploadTexture(Texture& t, std::span<const std::uint8_t> rgba, bool mips)
{
    std::vector<std::vector<std::uint8_t>> chain;
    if (mips)
        chain = buildMipChain(t.width, t.height, rgba);
    VkDeviceSize total = rgba.size();
    for (const auto& c : chain)
        total += c.size();
    Buffer staging;
    if (!createBuffer(total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, staging))
        return;
    std::vector<VkBufferImageCopy> copies;
    VkDeviceSize off = 0;
    std::uint32_t w = t.width, h = t.height;
    for (std::uint32_t level = 0; level < t.mips; ++level) {
        const auto src = level == 0 ? rgba : std::span<const std::uint8_t>(chain[level - 1]);
        std::memcpy(static_cast<char*>(staging.mem.mapped) + off, src.data(), src.size());
        VkBufferImageCopy c{};
        c.bufferOffset = off;
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
        c.imageExtent = {w, h, 1};
        copies.push_back(c);
        off += src.size();
        w = std::max(1u, w / 2);
        h = std::max(1u, h / 2);
    }
    immediate([&](VkCommandBuffer cmd) {
        // Previous submissions on the queue may still sample the old contents (WAR): ALL_COMMANDS covers them.
        barrier(cmd, t.img.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, t.mips);
        vkCmdCopyBufferToImage(cmd, staging.buffer, t.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               std::uint32_t(copies.size()), copies.data());
        barrier(cmd, t.img.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, t.mips);
    });
    t.img.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    destroyBuffer(staging);
}

TextureHandle VkRendererImpl::createTexture(const TextureDesc& desc)
{
    if (!desc.width || !desc.height || desc.pixels.size() < std::size_t(desc.width) * desc.height * 4 ||
        desc.width > caps_.maxTextureSize || desc.height > caps_.maxTextureSize)
        return 0;
    Texture t;
    t.width = desc.width;
    t.height = desc.height;
    t.mips = desc.generateMips ? std::uint32_t(std::bit_width(std::max(desc.width, desc.height))) : 1;
    if (!createImage(t.width, t.height, t.mips, kColorFormat,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SAMPLE_COUNT_1_BIT,
                     VK_IMAGE_ASPECT_COLOR_BIT, t.img, desc.debugName.c_str()))
        return 0;
    t.sampler = sampler(desc.filter, desc.wrapU, desc.wrapV, t.mips > 1);
    t.isoSampler = sampler(desc.filter, desc.wrapU, desc.wrapV, t.mips > 1, false);
    t.serial = ++textureSerial_;
    uploadTexture(t, desc.pixels.first(std::size_t(t.width) * t.height * 4), t.mips > 1);
    return textures_.add(std::move(t));
}

void VkRendererImpl::updateTexture(TextureHandle h, std::span<const std::uint8_t> rgba)
{
    Texture* t = textures_.get(h);
    if (!t || rgba.size() < std::size_t(t->width) * t->height * 4)
        return;
    uploadTexture(*t, rgba.first(std::size_t(t->width) * t->height * 4), t->mips > 1);
}

void VkRendererImpl::destroyTexture(TextureHandle h)
{
    Texture* t = textures_.get(h);
    if (!t || h == white_)
        return;
    Image img = t->img;
    deferDestroy([this, img]() mutable { destroyImage(img); });
    textures_.remove(h);
}

Texture& VkRendererImpl::texOrWhite(TextureHandle h)
{
    Texture* t = textures_.get(h);
    return t ? *t : *textures_.get(white_);
}

// ----------------------------------------------------------------------------------------------------------
// Meshes

bool VkRendererImpl::uploadMeshStatic(Mesh& m, std::span<const Vertex> v, std::span<const std::uint32_t> idx)
{
    const VkDeviceSize vSize = v.size_bytes(), iSize = idx.size_bytes();
    if (!createBuffer(vSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, m.vb))
        return false;
    if (iSize && !createBuffer(iSize, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, m.ib))
        return false;
    Buffer staging;
    if (!createBuffer(vSize + iSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, staging))
        return false;
    std::memcpy(staging.mem.mapped, v.data(), vSize);
    if (iSize)
        std::memcpy(static_cast<char*>(staging.mem.mapped) + vSize, idx.data(), iSize);
    immediate([&](VkCommandBuffer cmd) {
        VkBufferCopy c{0, 0, vSize};
        if (vSize)
            vkCmdCopyBuffer(cmd, staging.buffer, m.vb.buffer, 1, &c);
        if (iSize) {
            c = {vSize, 0, iSize};
            vkCmdCopyBuffer(cmd, staging.buffer, m.ib.buffer, 1, &c);
        }
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
        mb.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        di.memoryBarrierCount = 1;
        di.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &di);
    });
    destroyBuffer(staging);
    return true;
}

MeshHandle VkRendererImpl::createMesh(const MeshDesc& desc)
{
    if (desc.vertices.empty())
        return 0;
    Mesh m;
    m.vertexCount = std::uint32_t(desc.vertices.size());
    m.indexCount = std::uint32_t(desc.indices.size());
    m.topology = desc.topology;
    m.dynamic = desc.dynamic;
    if (m.dynamic) {
        m.cpuVertices.assign(desc.vertices.begin(), desc.vertices.end());
        m.cpuIndices.assign(desc.indices.begin(), desc.indices.end());
    } else if (!uploadMeshStatic(m, desc.vertices, desc.indices)) {
        destroyBuffer(m.vb);
        destroyBuffer(m.ib);
        return 0;
    }
    return meshes_.add(std::move(m));
}

void VkRendererImpl::updateMesh(MeshHandle h, std::span<const Vertex> vertices, std::span<const std::uint32_t> indices)
{
    Mesh* m = meshes_.get(h);
    if (!m || vertices.empty())
        return;
    m->vertexCount = std::uint32_t(vertices.size());
    m->indexCount = std::uint32_t(indices.size());
    if (m->dynamic) {
        m->cpuVertices.assign(vertices.begin(), vertices.end());
        m->cpuIndices.assign(indices.begin(), indices.end());
        m->streamedFrame = ~0ull;
        return;
    }
    Buffer vb = m->vb, ib = m->ib;
    deferDestroy([this, vb, ib]() mutable {
        destroyBuffer(vb);
        destroyBuffer(ib);
    });
    m->vb = m->ib = Buffer{};
    uploadMeshStatic(*m, vertices, indices);
}

void VkRendererImpl::destroyMesh(MeshHandle h)
{
    Mesh* m = meshes_.get(h);
    if (!m)
        return;
    Buffer vb = m->vb, ib = m->ib;
    deferDestroy([this, vb, ib]() mutable {
        destroyBuffer(vb);
        destroyBuffer(ib);
    });
    meshes_.remove(h);
}

// ----------------------------------------------------------------------------------------------------------
// Pipelines and descriptors

bool VkRendererImpl::createPipelineObjects(std::string& error)
{
    const VkShaderStageFlags vf = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    {
        VkDescriptorSetLayoutBinding b[2] = {
            {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, vf, nullptr},
            {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        };
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount = 2;
        ci.pBindings = b;
        vkCreateDescriptorSetLayout(device_, &ci, nullptr, &set0Layout_);
    }
    {
        VkDescriptorSetLayoutBinding b[4] = {
            {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, vf, nullptr},
            {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        };
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount = 4;
        ci.pBindings = b;
        vkCreateDescriptorSetLayout(device_, &ci, nullptr, &set1Layout_);
    }
    VkDescriptorSetLayout sets[2] = {set0Layout_, set1Layout_};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(glm::vec4)}; // SpritePC
    pli.setLayoutCount = 2;
    pli.pSetLayouts = sets;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(device_, &pli, nullptr, &pipeLayout_) != VK_SUCCESS) {
        error = "vkCreatePipelineLayout failed";
        return false;
    }
    VkPipelineCacheCreateInfo pcci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    vkCreatePipelineCache(device_, &pcci, nullptr, &pipeCache_);

    const std::span<const std::uint32_t> code[6] = {kSceneVert, kSceneFrag, kShadowVert, kShadowFrag, kSpriteVert, kSpriteFrag};
    for (int i = 0; i < 6; ++i) {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = code[i].size_bytes();
        ci.pCode = code[i].data();
        if (vkCreateShaderModule(device_, &ci, nullptr, &modules_[i]) != VK_SUCCESS) {
            error = "vkCreateShaderModule failed";
            return false;
        }
    }

    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.compareEnable = VK_TRUE;
    sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    sci.maxLod = 0.0f;
    vkCreateSampler(device_, &sci, nullptr, &shadowSampler_);
    return true;
}

VkPipeline VkRendererImpl::pipeline(const PipelineKey& key)
{
    const std::uint32_t packed = key.pack();
    if (auto it = pipelines_.find(packed); it != pipelines_.end())
        return it->second;

    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i) {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[i].module = modules_[key.kind * 2 + i];
        stages[i].pName = "main";
    }

    VkVertexInputBindingDescription bind{};
    std::vector<VkVertexInputAttributeDescription> attrs;
    if (key.kind == 2) {
        bind = {0, sizeof(SpriteVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        attrs = {{0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(SpriteVertex, x)},
                 {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(SpriteVertex, u)},
                 {2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(SpriteVertex, color)}};
    } else {
        bind = {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        attrs = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
                 {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
                 {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv0)},
                 {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv1)},
                 {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color)}};
        if (key.kind == 1) // shadow.vert consumes only position, uv0 and colour
            attrs = {attrs[0], attrs[2], attrs[4]};
    }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = std::uint32_t(attrs.size());
    vi.pVertexAttributeDescriptions = attrs.data();

    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    const auto topo = PrimitiveTopology(key.topology);
    ia.topology = topo == PrimitiveTopology::Lines           ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST
                  : topo == PrimitiveTopology::TriangleStrip ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP
                                                             : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    const auto cull = CullMode(key.cull);
    rs.cullMode = cull == CullMode::Back ? VK_CULL_MODE_BACK_BIT : cull == CullMode::Front ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE;
    rs.frontFace = kFrontFace;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = key.kind == 1 ? VK_SAMPLE_COUNT_1_BIT : samples_;

    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    // depthTest=false behaves like GL glDepthFunc(GL_ALWAYS): writes still follow depthWrite.
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = key.depthWrite;
    ds.depthCompareOp = key.depthTest ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_ALWAYS;

    VkPipelineColorBlendAttachmentState cb{};
    cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    blendState(BlendMode(key.blend), cb);
    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = key.kind == 1 ? 0 : 1;
    cbs.pAttachments = &cb;

    const VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dsi{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dsi.dynamicStateCount = 2;
    dsi.pDynamicStates = dyn;

    const VkFormat colorFmt = kColorFormat;
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = key.kind == 1 ? 0 : 1;
    ri.pColorAttachmentFormats = &colorFmt;
    ri.depthAttachmentFormat = kDepthFormat;

    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    ci.pNext = &ri;
    ci.stageCount = 2;
    ci.pStages = stages;
    ci.pVertexInputState = &vi;
    ci.pInputAssemblyState = &ia;
    ci.pViewportState = &vp;
    ci.pRasterizationState = &rs;
    ci.pMultisampleState = &ms;
    ci.pDepthStencilState = &ds;
    ci.pColorBlendState = &cbs;
    ci.pDynamicState = &dsi;
    ci.layout = pipeLayout_;
    VkPipeline p = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(device_, pipeCache_, 1, &ci, nullptr, &p) != VK_SUCCESS)
        std::fprintf(stderr, "[vulkan] pipeline creation failed (key %08x)\n", packed);
    pipelines_[packed] = p;
    return p;
}

RingAlloc VkRendererImpl::ringAlloc(VkDeviceSize size, VkDeviceSize align)
{
    FrameSlot& f = frames_[slot_];
    if (!f.ring.empty()) {
        RingChunk& c = f.ring.back();
        const VkDeviceSize off = (c.used + align - 1) / align * align;
        if (off + size <= c.buf.size) {
            c.used = off + size;
            return {std::uint32_t(f.ring.size() - 1), c.buf.buffer, off, static_cast<char*>(c.buf.mem.mapped) + off};
        }
    }
    RingChunk c;
    const VkDeviceSize want = std::max({kRingChunkSize, size, f.ring.empty() ? 0 : f.ring.back().buf.size * 2});
    if (!createBuffer(want,
                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                          VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                      true, c.buf)) {
        std::fprintf(stderr, "[vulkan] out of memory for frame ring (%llu bytes)\n", (unsigned long long)want);
        std::abort();
    }
    setName(VK_OBJECT_TYPE_BUFFER, std::uint64_t(c.buf.buffer), "frameRing");
    c.used = size;
    f.ring.push_back(c);
    return {std::uint32_t(f.ring.size() - 1), c.buf.buffer, 0, c.buf.mem.mapped};
}

VkDescriptorSet VkRendererImpl::allocSet(VkDescriptorSetLayout layout)
{
    FrameSlot& f = frames_[slot_];
    for (;;) {
        if (f.descPoolCursor == f.descPools.size()) {
            const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1024},
                                                  {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3072}};
            VkDescriptorPoolCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            ci.maxSets = 1024;
            ci.poolSizeCount = 2;
            ci.pPoolSizes = sizes;
            VkDescriptorPool p = VK_NULL_HANDLE;
            vkCreateDescriptorPool(device_, &ci, nullptr, &p);
            f.descPools.push_back(p);
        }
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = f.descPools[f.descPoolCursor];
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        VkDescriptorSet s = VK_NULL_HANDLE;
        if (vkAllocateDescriptorSets(device_, &ai, &s) == VK_SUCCESS)
            return s;
        ++f.descPoolCursor;
    }
}

VkDescriptorSet VkRendererImpl::set0For(std::uint32_t chunk, bool shadowPass)
{
    RingChunk& c = frames_[slot_].ring[chunk];
    VkDescriptorSet& s = shadowPass ? c.set0Shadow : c.set0;
    if (s)
        return s;
    s = allocSet(set0Layout_);
    VkDescriptorBufferInfo bi{c.buf.buffer, 0, sizeof(FrameUBO)};
    VkDescriptorImageInfo ii{shadowSampler_, shadowPass ? dummyShadow_.view : shadowMap_.view,
                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w[2]{};
    w[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr, &bi, nullptr};
    w[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s, 1, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii, nullptr, nullptr};
    vkUpdateDescriptorSets(device_, 2, w, 0, nullptr);
    return s;
}

VkDescriptorSet VkRendererImpl::set1For(std::uint32_t chunk, TextureHandle base, TextureHandle second, TextureHandle env,
                                        bool aniso)
{
    Texture& tb = texOrWhite(base);
    Texture& ts = texOrWhite(second);
    Texture& te = texOrWhite(env);
    // Serials are unique for the process lifetime, so a recycled handle can never hit a stale set.
    const auto key = std::tuple(chunk, tb.serial, ts.serial, te.serial, aniso);
    FrameSlot& f = frames_[slot_];
    if (auto it = f.set1Cache.find(key); it != f.set1Cache.end())
        return it->second;
    VkDescriptorSet s = allocSet(set1Layout_);
    VkDescriptorBufferInfo bi{f.ring[chunk].buf.buffer, 0, sizeof(DrawUBO)};
    const auto smp = [aniso](const Texture& t) { return aniso ? t.sampler : t.isoSampler; };
    VkDescriptorImageInfo ii[3] = {{smp(tb), tb.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                   {smp(ts), ts.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                   {smp(te), te.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet w[2]{};
    w[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr, &bi, nullptr};
    w[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s, 1, 0, 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, ii, nullptr, nullptr};
    vkUpdateDescriptorSets(device_, 2, w, 0, nullptr);
    f.set1Cache.emplace(key, s);
    return s;
}

// ----------------------------------------------------------------------------------------------------------
// Frame

void VkRendererImpl::collectGpuTime(FrameSlot& f)
{
    if (!f.submitted || !f.timestamped)
        return;
    std::uint64_t ts[2] = {};
    if (vkGetQueryPoolResults(device_, f.queries, 0, 2, sizeof(ts), ts, sizeof(std::uint64_t), VK_QUERY_RESULT_64_BIT) ==
        VK_SUCCESS)
        lastStats_.gpuMs = double(ts[1] - ts[0]) * physProps_.limits.timestampPeriod * 1e-6;
    f.timestamped = false; // results consumed; the slot's next frame records new ones
}

bool VkRendererImpl::beginFrame(const glm::vec4& clearColor)
{
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    if (lost_ || w <= 0 || h <= 0 || (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED))
        return false;

    slot_ = std::uint32_t(frameNumber_ % kFramesInFlight);
    FrameSlot& f = frames_[slot_];
    if (vkWaitForFences(device_, 1, &f.fence, VK_TRUE, UINT64_MAX) == VK_ERROR_DEVICE_LOST) {
        lost_ = true;
        return false;
    }
    collectGpuTime(f);
    for (auto& g : f.garbage)
        g();
    f.garbage.clear();
    // Keep only the largest ring chunk; older ones are no longer referenced by the GPU.
    while (f.ring.size() > 1) {
        destroyBuffer(f.ring.front().buf);
        f.ring.erase(f.ring.begin());
    }
    for (auto& c : f.ring) {
        c.used = 0;
        c.set0 = c.set0Shadow = VK_NULL_HANDLE;
    }
    for (auto p : f.descPools)
        vkResetDescriptorPool(device_, p, 0);
    f.descPoolCursor = 0;
    f.set1Cache.clear();

    if (std::uint32_t(w) != targetW_ || std::uint32_t(h) != targetH_)
        createTargets(std::uint32_t(w), std::uint32_t(h));

    // Acquire (skipped for hidden windows: render offscreen only, readback still works).
    presentThisFrame_ = false;
    const bool hidden = SDL_GetWindowFlags(window_) & SDL_WINDOW_HIDDEN;
    if (!hidden) {
        if (swapchainDirty_ || !swapchain_ ||
            swapExtent_.width != std::uint32_t(w) || swapExtent_.height != std::uint32_t(h))
            createSwapchain();
        if (swapchain_) {
            VkResult r = vkAcquireNextImageKHR(device_, swapchain_, 1'000'000'000ull, f.acquired, VK_NULL_HANDLE, &imageIndex_);
            if (r == VK_ERROR_OUT_OF_DATE_KHR) {
                createSwapchain();
                if (swapchain_)
                    r = vkAcquireNextImageKHR(device_, swapchain_, 1'000'000'000ull, f.acquired, VK_NULL_HANDLE, &imageIndex_);
            }
            if (r == VK_SUBOPTIMAL_KHR) {
                swapchainDirty_ = true;
                r = VK_SUCCESS;
            }
            if (r == VK_ERROR_DEVICE_LOST || r == VK_ERROR_SURFACE_LOST_KHR) {
                lost_ = true;
                return false; // the slot's fence is still signalled
            }
            presentThisFrame_ = r == VK_SUCCESS;
        }
    }

    vkResetFences(device_, 1, &f.fence);
    vkResetCommandPool(device_, f.pool, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(f.cmd, &bi);
    f.timestamped = timestampsSupported_;
    if (f.timestamped) {
        vkCmdResetQueryPool(f.cmd, f.queries, 0, 2);
        vkCmdWriteTimestamp2(f.cmd, VK_PIPELINE_STAGE_2_NONE, f.queries, 0);
    }

    // Targets: previous contents are discarded (cleared below).
    const VkPipelineStageFlags2 colorStages = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    barrier(f.cmd, color_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, colorStages, VK_ACCESS_2_NONE,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    if (msaaColor_.image)
        barrier(f.cmd, msaaColor_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    const VkPipelineStageFlags2 depthStages =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    barrier(f.cmd, depth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, depthStages, VK_ACCESS_2_NONE, depthStages,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

    clearColor_ = clearColor;
    inFrame_ = true;
    curStats_ = FrameStats{};
    mode_ = Mode::None;
    viewport_ = {0, 0, w, h};
    draws_.clear();
    spriteVerts_.clear();
    spriteBatches_.clear();
    beginMainRendering(true);
    return true;
}

void VkRendererImpl::beginMainRendering(bool clear)
{
    VkCommandBuffer cmd = frames_[slot_].cmd;
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    ca.clearValue.color = {{clearColor_.r, clearColor_.g, clearColor_.b, clearColor_.a}};
    if (msaaColor_.image) {
        ca.imageView = msaaColor_.view;
        ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        ca.resolveImageView = color_.view;
        ca.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    } else {
        ca.imageView = color_.view;
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = depth_.view;
    da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {1.0f, 0};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {targetW_, targetH_}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    rendering_ = true;
}

void VkRendererImpl::endMainRendering()
{
    if (!rendering_)
        return;
    vkCmdEndRendering(frames_[slot_].cmd);
    rendering_ = false;
}

void VkRendererImpl::applyViewport(VkCommandBuffer cmd, const Rect& r, std::uint32_t fbW, std::uint32_t fbH)
{
    // Rects are top-left origin window pixels; shaders flip Y in clip space, so the viewport is used as-is.
    VkViewport vp{float(r.x), float(r.y), float(r.w), float(r.h), 0.0f, 1.0f};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    const int x0 = std::clamp(r.x, 0, int(fbW)), y0 = std::clamp(r.y, 0, int(fbH));
    const int x1 = std::clamp(r.x + r.w, 0, int(fbW)), y1 = std::clamp(r.y + r.h, 0, int(fbH));
    VkRect2D sc{{x0, y0}, {std::uint32_t(std::max(x1 - x0, 0)), std::uint32_t(std::max(y1 - y0, 0))}};
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void VkRendererImpl::setViewport(const Rect& r)
{
    if (!inFrame_)
        return;
    flush();
    viewport_ = r;
    // docs/RENDERING.md: setViewport clears depth inside the rect (colour kept).
    const int x0 = std::clamp(r.x, 0, int(targetW_)), y0 = std::clamp(r.y, 0, int(targetH_));
    const int x1 = std::clamp(r.x + r.w, 0, int(targetW_)), y1 = std::clamp(r.y + r.h, 0, int(targetH_));
    if (x1 > x0 && y1 > y0) {
        VkClearAttachment ca{VK_IMAGE_ASPECT_DEPTH_BIT, 0, {}};
        ca.clearValue.depthStencil = {1.0f, 0};
        VkClearRect cr{{{x0, y0}, {std::uint32_t(x1 - x0), std::uint32_t(y1 - y0)}}, 0, 1};
        vkCmdClearAttachments(frames_[slot_].cmd, 1, &ca, 1, &cr);
    }
}

void VkRendererImpl::setScene(const SceneParams& p)
{
    if (!inFrame_)
        return;
    flush();
    scene_ = p;
    mode_ = Mode::Scene;
}

void VkRendererImpl::draw(const DrawItem& item)
{
    if (!inFrame_ || mode_ != Mode::Scene)
        return;
    Mesh* m = meshes_.get(item.mesh);
    if (!m)
        return;
    DrawRec d;
    d.indexed = m->indexCount > 0;
    const std::uint32_t total = d.indexed ? m->indexCount : m->vertexCount;
    if (item.firstIndex >= total)
        return;
    d.first = item.firstIndex;
    d.count = item.indexCount ? std::min(item.indexCount, total - item.firstIndex) : total - item.firstIndex;
    if (m->dynamic) {
        if (m->streamedFrame != frameNumber_) {
            const VkDeviceSize vs = m->cpuVertices.size() * sizeof(Vertex), is = m->cpuIndices.size() * 4;
            RingAlloc a = ringAlloc(vs + is, 16);
            std::memcpy(a.ptr, m->cpuVertices.data(), vs);
            if (is)
                std::memcpy(static_cast<char*>(a.ptr) + vs, m->cpuIndices.data(), is);
            m->streamBuf = a.buffer;
            m->streamVOff = a.offset;
            m->streamIOff = a.offset + vs;
            m->streamedFrame = frameNumber_;
        }
        d.vb = d.ib = m->streamBuf;
        d.vOff = m->streamVOff;
        d.iOff = m->streamIOff;
    } else {
        d.vb = m->vb.buffer;
        d.ib = m->ib.buffer;
    }
    d.topology = m->topology;
    d.item = item;
    draws_.push_back(d);
}

void VkRendererImpl::setCanvas(glm::vec2 canvasSize, const Rect& windowRect)
{
    if (!inFrame_)
        return;
    flush();
    canvasSize_ = canvasSize;
    canvasRect_ = windowRect;
    mode_ = Mode::Canvas;
}

void VkRendererImpl::sprite(const Sprite& s)
{
    if (!inFrame_ || mode_ != Mode::Canvas)
        return;
    const std::uint32_t first = std::uint32_t(spriteVerts_.size());
    appendSpriteQuad(spriteVerts_, s, canvasSize_, canvasRect_);
    if (!spriteBatches_.empty() && spriteBatches_.back().texture == s.texture && spriteBatches_.back().blend == s.blend)
        spriteBatches_.back().vertexCount += 6;
    else
        spriteBatches_.push_back({s.texture, s.blend, first, 6});
}

void VkRendererImpl::flush()
{
    if (mode_ == Mode::Scene)
        flushScene();
    else if (mode_ == Mode::Canvas)
        flushSprites();
    draws_.clear();
    spriteVerts_.clear();
    spriteBatches_.clear();
}

void VkRendererImpl::recordDraw(VkCommandBuffer cmd, const DrawRec& d, std::uint8_t kind, RingAlloc frameUbo,
                                VkPipelineLayout layout, VkPipeline& bound)
{
    PipelineKey key;
    key.kind = kind;
    key.topology = std::uint8_t(d.topology);
    if (kind == 0) {
        const Material& m = d.item.material;
        key.blend = std::uint8_t(m.blend);
        key.cull = std::uint8_t(m.cull);
        key.depthTest = m.depthTest;
        key.depthWrite = m.depthWrite && blendWritesDepth(m.blend);
    } else {
        key.cull = std::uint8_t(CullMode::None);
        key.depthTest = key.depthWrite = 1;
    }
    VkPipeline p = pipeline(key);
    if (!p)
        return;
    if (p != bound) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        bound = p;
    }
    RingAlloc du = ringAlloc(sizeof(DrawUBO), physProps_.limits.minUniformBufferOffsetAlignment);
    *static_cast<DrawUBO*>(du.ptr) = makeDrawUBO(d.item);
    VkDescriptorSet s0 = set0For(frameUbo.chunk, kind == 1);
    const Material& mat = d.item.material;
    VkDescriptorSet s1 = set1For(du.chunk, mat.baseTexture, mat.secondTexture, mat.envTexture, mat.anisotropic);
    const std::uint32_t off0 = std::uint32_t(frameUbo.offset), off1 = std::uint32_t(du.offset);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &s0, 1, &off0);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &s1, 1, &off1);
    vkCmdBindVertexBuffers(cmd, 0, 1, &d.vb, &d.vOff);
    if (d.indexed) {
        vkCmdBindIndexBuffer(cmd, d.ib, d.iOff, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, d.count, 1, d.first, 0, 0);
    } else {
        vkCmdDraw(cmd, d.count, 1, d.first, 0);
    }
    ++curStats_.drawCalls;
    curStats_.triangles += d.topology == PrimitiveTopology::Triangles       ? d.count / 3
                               : d.topology == PrimitiveTopology::TriangleStrip ? (d.count >= 3 ? d.count - 2 : 0)
                                                                                : 0;
}

void VkRendererImpl::renderShadowMap(RingAlloc frameUbo)
{
    VkCommandBuffer cmd = frames_[slot_].cmd;
    endMainRendering();
    barrier(cmd, shadowMap_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = shadowMap_.view;
    da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {1.0f, 0};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kShadowMapSize, kShadowMapSize}};
    ri.layerCount = 1;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    applyViewport(cmd, {0, 0, int(kShadowMapSize), int(kShadowMapSize)}, kShadowMapSize, kShadowMapSize);
    VkPipeline bound = VK_NULL_HANDLE;
    for (const DrawRec& d : draws_) // casters in submission order
        if (castsShadow(d.item.material))
            recordDraw(cmd, d, 1, frameUbo, pipeLayout_, bound);
    vkCmdEndRendering(cmd);
    barrier(cmd, shadowMap_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    beginMainRendering(false);
}

void VkRendererImpl::flushScene()
{
    VkCommandBuffer cmd = frames_[slot_].cmd;
    RingAlloc fu = ringAlloc(sizeof(FrameUBO), physProps_.limits.minUniformBufferOffsetAlignment);
    items_.clear();
    for (const DrawRec& d : draws_)
        items_.push_back(d.item);
    const bool shadowMap = sceneNeedsShadowMap(scene_, items_);
    *static_cast<FrameUBO*>(fu.ptr) = makeFrameUBO(scene_, shadowMap);
    if (shadowMap)
        renderShadowMap(fu);
    applyViewport(cmd, viewport_, targetW_, targetH_);
    VkPipeline bound = VK_NULL_HANDLE;
    for (std::uint32_t i : drawOrder(items_))
        recordDraw(cmd, draws_[i], 0, fu, pipeLayout_, bound);
}

void VkRendererImpl::flushSprites()
{
    if (spriteVerts_.empty())
        return;
    VkCommandBuffer cmd = frames_[slot_].cmd;
    const VkDeviceSize vs = spriteVerts_.size() * sizeof(SpriteVertex);
    RingAlloc va = ringAlloc(vs, 16);
    std::memcpy(va.ptr, spriteVerts_.data(), vs);
    const Rect full{0, 0, int(targetW_), int(targetH_)};
    applyViewport(cmd, full, targetW_, targetH_);
    // Viewport = whole window, scissor = canvas rect.
    const int x0 = std::clamp(canvasRect_.x, 0, int(targetW_)), y0 = std::clamp(canvasRect_.y, 0, int(targetH_));
    const int x1 = std::clamp(canvasRect_.x + canvasRect_.w, 0, int(targetW_));
    const int y1 = std::clamp(canvasRect_.y + canvasRect_.h, 0, int(targetH_));
    const VkRect2D sc{{x0, y0}, {std::uint32_t(std::max(x1 - x0, 0)), std::uint32_t(std::max(y1 - y0, 0))}};
    vkCmdSetScissor(cmd, 0, 1, &sc);
    VkPipeline bound = VK_NULL_HANDLE;
    for (const SpriteBatch& b : spriteBatches_) {
        PipelineKey key;
        key.kind = 2;
        key.blend = std::uint8_t(b.blend);
        key.cull = std::uint8_t(CullMode::None);
        key.topology = std::uint8_t(PrimitiveTopology::Triangles);
        VkPipeline p = pipeline(key);
        if (!p)
            continue;
        if (p != bound) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
            bound = p;
        }
        const glm::vec4 target(float(targetW_), float(targetH_), b.blend == BlendMode::AlphaTest ? 1.0f : 0.0f,
                                 opts_.uiSharp ? 1.0f : 0.0f);
        vkCmdPushConstants(cmd, pipeLayout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(target), &target);
        // Sprites read only the texture of set 1; the (unused) DrawUBO slot points at the vertex chunk.
        VkDescriptorSet s1 = set1For(va.chunk, b.texture, 0, 0, false); // the 2D canvas is never anisotropic
        const std::uint32_t off1 = 0;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeLayout_, 1, 1, &s1, 1, &off1);
        vkCmdBindVertexBuffers(cmd, 0, 1, &va.buffer, &va.offset);
        vkCmdDraw(cmd, b.vertexCount, 1, b.firstVertex, 0);
        ++curStats_.drawCalls;
        curStats_.triangles += b.vertexCount / 3;
    }
}

void VkRendererImpl::endFrame()
{
    if (!inFrame_)
        return;
    flush();
    mode_ = Mode::None;
    endMainRendering();
    FrameSlot& f = frames_[slot_];
    VkCommandBuffer cmd = f.cmd;
    barrier(cmd, color_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
            VK_ACCESS_2_TRANSFER_READ_BIT);
    if (presentThisFrame_) {
        VkImage sw = swapImages_[imageIndex_];
        // Swapchain acquire semaphore is waited at BLIT stage, so the layout transition must happen there too.
        barrier(cmd, sw, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_BLIT_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkImageBlit2 region{VK_STRUCTURE_TYPE_IMAGE_BLIT_2};
        region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.srcOffsets[1] = {int(targetW_), int(targetH_), 1};
        region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.dstOffsets[1] = {int(swapExtent_.width), int(swapExtent_.height), 1};
        VkBlitImageInfo2 bi{VK_STRUCTURE_TYPE_BLIT_IMAGE_INFO_2};
        bi.srcImage = color_.image;
        bi.srcImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        bi.dstImage = sw;
        bi.dstImageLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        bi.regionCount = 1;
        bi.pRegions = &region;
        bi.filter = VK_FILTER_NEAREST;
        vkCmdBlitImage2(cmd, &bi);
        barrier(cmd, sw, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
    }
    if (f.timestamped)
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, f.queries, 1);
    vkEndCommandBuffer(cmd);

    VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cbi.commandBuffer = cmd;
    VkSemaphoreSubmitInfo waitInfo{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    waitInfo.semaphore = f.acquired;
    waitInfo.stageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
    VkSemaphoreSubmitInfo signalInfo{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signalInfo.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    si.commandBufferInfoCount = 1;
    si.pCommandBufferInfos = &cbi;
    if (presentThisFrame_) {
        signalInfo.semaphore = renderDone_[imageIndex_];
        si.waitSemaphoreInfoCount = 1;
        si.pWaitSemaphoreInfos = &waitInfo;
        si.signalSemaphoreInfoCount = 1;
        si.pSignalSemaphoreInfos = &signalInfo;
    }
    if (vkQueueSubmit2(queue_, 1, &si, f.fence) == VK_ERROR_DEVICE_LOST)
        lost_ = true;
    f.submitted = true;
    if (presentThisFrame_) {
        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &renderDone_[imageIndex_];
        pi.swapchainCount = 1;
        pi.pSwapchains = &swapchain_;
        pi.pImageIndices = &imageIndex_;
        const VkResult r = vkQueuePresentKHR(queue_, &pi);
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR)
            swapchainDirty_ = true;
        else if (r == VK_ERROR_DEVICE_LOST || r == VK_ERROR_SURFACE_LOST_KHR)
            lost_ = true;
    }
    color_.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    haveFrame_ = true;
    inFrame_ = false;
    lastStats_.drawCalls = curStats_.drawCalls;
    lastStats_.triangles = curStats_.triangles;
    if (!timestampsSupported_)
        lastStats_.gpuMs = -1.0;
    ++frameNumber_;
}

bool VkRendererImpl::readback(std::vector<std::uint8_t>& rgba, int& width, int& height)
{
    if (!haveFrame_ || inFrame_)
        return false;
    const VkDeviceSize size = VkDeviceSize(targetW_) * targetH_ * 4;
    Buffer buf;
    // Cached system memory: CPU reads from (ReBAR) device-local memory are uncached and take tens of ms per frame.
    if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, buf, VK_MEMORY_PROPERTY_HOST_CACHED_BIT))
        return false;
    vkQueueWaitIdle(queue_);
    collectGpuTime(frames_[(frameNumber_ + kFramesInFlight - 1) % kFramesInFlight]); // frame just finished
    immediate([&](VkCommandBuffer cmd) {
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {targetW_, targetH_, 1};
        vkCmdCopyImageToBuffer(cmd, color_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf.buffer, 1, &c);
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        mb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        di.memoryBarrierCount = 1;
        di.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &di);
    });
    rgba.resize(size);
    std::memcpy(rgba.data(), buf.mem.mapped, size);
    for (std::size_t i = 3; i < rgba.size(); i += 4)
        rgba[i] = 255; // presented frames are opaque (matches GL readback)
    width = int(targetW_);
    height = int(targetH_);
    destroyBuffer(buf);
    return true;
}

void VkRendererImpl::resize(int, int)
{
    // Targets follow the window's pixel size at the next beginFrame; the swapchain is rebuilt there too.
    swapchainDirty_ = true;
}

void VkRendererImpl::setVsync(bool on)
{
    if (on == vsync_)
        return;
    vsync_ = on;
    swapchainDirty_ = true;
}

} // namespace

std::uint32_t validationMessageCount()
{
    return g_validationMessages.load();
}

std::unique_ptr<IRenderer> createRenderer(SDL_Window* window, const InitOptions& opts, std::string& error)
{
    auto r = std::make_unique<VkRendererImpl>();
    if (!r->init(window, opts, error))
        return nullptr;
    return r;
}

} // namespace hr::render::vk
