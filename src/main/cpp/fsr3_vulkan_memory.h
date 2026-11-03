/**
 * @file fsr3_vulkan_memory.h
 * @brief FSR3 Vulkan memory management declarations
 */
#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Fsr3MemoryBlock {
    VkDeviceMemory memory;
    VkDeviceSize size;
    VkDeviceSize offset;
} Fsr3MemoryBlock;

Fsr3MemoryBlock fsr3_memory_alloc(VkDevice device, VkPhysicalDevice physicalDevice, VkDeviceSize size);
void fsr3_memory_free(VkDevice device, Fsr3MemoryBlock* block);

#ifdef __cplusplus
}
#endif
