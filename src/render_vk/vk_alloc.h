// Small Vulkan device-memory suballocator: per memory type, 64 MiB blocks managed by a first-fit free list
// with neighbour merging; large requests get dedicated allocations. Linear (buffers) and optimal (images)
// resources live in separate blocks so bufferImageGranularity never matters.
#pragma once

#include <cstdint>
#include <map>
#include <vector>

#include <vulkan/vulkan.h>

namespace hr::render::vk {

struct Allocation {
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    VkDeviceSize size = 0;
    void* mapped = nullptr; // non-null when host visible (persistently mapped)
    std::uint32_t block = ~0u; // ~0u => dedicated
    bool hostCoherent = true;
};

class Allocator {
public:
    void init(VkPhysicalDevice phys, VkDevice device);
    void shutdown();

    // required: flags that must be present; preferred: tried first (falls back to required only).
    bool allocate(const VkMemoryRequirements& req, VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred,
                  bool linear, Allocation& out);
    void free(Allocation& a);

private:
    struct Block {
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkDeviceSize size = 0;
        void* mapped = nullptr;
        std::uint32_t type = 0;
        bool linear = false;
        bool coherent = true;
        std::map<VkDeviceSize, VkDeviceSize> freeRanges; // offset -> size
    };
    int findType(std::uint32_t bits, VkMemoryPropertyFlags flags) const;
    bool allocFromType(const VkMemoryRequirements& req, std::uint32_t type, bool linear, Allocation& out);
    bool allocRaw(VkDeviceSize size, std::uint32_t type, VkDeviceMemory& mem, void*& mapped);

    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties props_{};
    std::vector<Block> blocks_;
    static constexpr VkDeviceSize kBlockSize = 64ull << 20;
};

} // namespace hr::render::vk
