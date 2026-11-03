#include "fsr3_vulkan_memory.h"
#include "fsr_log.h"

namespace {

uint32_t findMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);

    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return UINT32_MAX;
}

} // anonymous namespace

extern "C" {

Fsr3MemoryBlock fsr3_memory_alloc(VkDevice device, VkPhysicalDevice physicalDevice, VkDeviceSize size) {
    Fsr3MemoryBlock block = {VK_NULL_HANDLE, 0, 0};

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE || size == 0) {
        FSR_LOG_ERROR("fsr3_memory_alloc: invalid parameters");
        return block;
    }

    VkMemoryRequirements memReq;
    memReq.size = size;
    memReq.alignment = 256;
    memReq.memoryTypeBits = 0xFFFFFFFF;

    uint32_t memTypeIndex = findMemoryType(physicalDevice, memReq.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (memTypeIndex == UINT32_MAX) {
        memTypeIndex = findMemoryType(physicalDevice, memReq.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }

    if (memTypeIndex == UINT32_MAX) {
        FSR_LOG_ERROR("fsr3_memory_alloc: no suitable memory type found");
        return block;
    }

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = size;
    allocInfo.memoryTypeIndex = memTypeIndex;

    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkResult result = vkAllocateMemory(device, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("fsr3_memory_alloc: vkAllocateMemory failed (%d), size=%llu",
                      result, (unsigned long long)size);
        return block;
    }

    block.memory = memory;
    block.size = size;
    block.offset = 0;
    return block;
}

void fsr3_memory_free(VkDevice device, Fsr3MemoryBlock* block) {
    if (!block || block->memory == VK_NULL_HANDLE) return;
    if (device == VK_NULL_HANDLE) return;

    vkFreeMemory(device, block->memory, nullptr);
    block->memory = VK_NULL_HANDLE;
    block->size = 0;
    block->offset = 0;
}

} // extern "C"
