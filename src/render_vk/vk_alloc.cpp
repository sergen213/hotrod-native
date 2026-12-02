#include "render_vk/vk_alloc.h"

namespace hr::render::vk {

void Allocator::init(VkPhysicalDevice phys, VkDevice device)
{
    device_ = device;
    vkGetPhysicalDeviceMemoryProperties(phys, &props_);
}

void Allocator::shutdown()
{
    for (auto& b : blocks_)
        if (b.memory)
            vkFreeMemory(device_, b.memory, nullptr);
    blocks_.clear();
}

int Allocator::findType(std::uint32_t bits, VkMemoryPropertyFlags flags) const
{
    for (std::uint32_t i = 0; i < props_.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (props_.memoryTypes[i].propertyFlags & flags) == flags)
            return int(i);
    return -1;
}

bool Allocator::allocRaw(VkDeviceSize size, std::uint32_t type, VkDeviceMemory& mem, void*& mapped)
{
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = size;
    ai.memoryTypeIndex = type;
    if (vkAllocateMemory(device_, &ai, nullptr, &mem) != VK_SUCCESS)
        return false;
    mapped = nullptr;
    if (props_.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        if (vkMapMemory(device_, mem, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS) {
            vkFreeMemory(device_, mem, nullptr);
            mem = VK_NULL_HANDLE;
            return false;
        }
    }
    return true;
}

bool Allocator::allocFromType(const VkMemoryRequirements& req, std::uint32_t type, bool linear, Allocation& out)
{
    const bool coherent = props_.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (req.size >= kBlockSize / 4) {
        if (!allocRaw(req.size, type, out.memory, out.mapped))
            return false;
        out.offset = 0;
        out.size = req.size;
        out.block = ~0u;
        out.hostCoherent = coherent;
        return true;
    }
    const VkDeviceSize align = req.alignment ? req.alignment : 1;
    auto tryBlock = [&](std::uint32_t bi) {
        Block& b = blocks_[bi];
        for (auto it = b.freeRanges.begin(); it != b.freeRanges.end(); ++it) {
            const VkDeviceSize start = (it->first + align - 1) / align * align;
            const VkDeviceSize end = it->first + it->second;
            if (start + req.size > end)
                continue;
            const VkDeviceSize rangeOff = it->first;
            b.freeRanges.erase(it);
            if (start > rangeOff)
                b.freeRanges[rangeOff] = start - rangeOff;
            if (end > start + req.size)
                b.freeRanges[start + req.size] = end - (start + req.size);
            out.memory = b.memory;
            out.offset = start;
            out.size = req.size;
            out.mapped = b.mapped ? static_cast<char*>(b.mapped) + start : nullptr;
            out.block = bi;
            out.hostCoherent = b.coherent;
            return true;
        }
        return false;
    };
    for (std::uint32_t i = 0; i < blocks_.size(); ++i)
        if (blocks_[i].memory && blocks_[i].type == type && blocks_[i].linear == linear && tryBlock(i))
            return true;
    Block nb;
    nb.size = kBlockSize;
    nb.type = type;
    nb.linear = linear;
    nb.coherent = coherent;
    if (!allocRaw(nb.size, type, nb.memory, nb.mapped))
        return false;
    nb.freeRanges[0] = nb.size;
    std::uint32_t slot = 0;
    while (slot < blocks_.size() && blocks_[slot].memory)
        ++slot;
    if (slot == blocks_.size())
        blocks_.push_back(std::move(nb));
    else
        blocks_[slot] = std::move(nb);
    return tryBlock(slot);
}

bool Allocator::allocate(const VkMemoryRequirements& req, VkMemoryPropertyFlags required,
                         VkMemoryPropertyFlags preferred, bool linear, Allocation& out)
{
    const int pt = findType(req.memoryTypeBits, required | preferred);
    if (pt >= 0 && allocFromType(req, std::uint32_t(pt), linear, out))
        return true;
    const int rt = findType(req.memoryTypeBits, required);
    return rt >= 0 && rt != pt && allocFromType(req, std::uint32_t(rt), linear, out);
}

void Allocator::free(Allocation& a)
{
    if (!a.memory)
        return;
    if (a.block == ~0u) {
        vkFreeMemory(device_, a.memory, nullptr);
    } else {
        Block& b = blocks_[a.block];
        VkDeviceSize off = a.offset, size = a.size;
        auto next = b.freeRanges.lower_bound(off);
        if (next != b.freeRanges.end() && next->first == off + size) {
            size += next->second;
            next = b.freeRanges.erase(next);
        }
        if (next != b.freeRanges.begin()) {
            auto prev = std::prev(next);
            if (prev->first + prev->second == off) {
                off = prev->first;
                size += prev->second;
                b.freeRanges.erase(prev);
            }
        }
        b.freeRanges[off] = size;
        if (b.freeRanges.size() == 1 && b.freeRanges.begin()->second == b.size) {
            vkFreeMemory(device_, b.memory, nullptr); // release empty blocks
            b = Block{};
        }
    }
    a = Allocation{};
}

} // namespace hr::render::vk
