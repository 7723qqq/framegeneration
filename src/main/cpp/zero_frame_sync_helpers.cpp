// zero_frame_sync_helpers.cpp
// Vulkan queue helpers + ScanlineSynchronizer logging used by zero_frame_sync.cpp.
// Extracted from the former afmf_manager_impl.cpp (AFMF integration itself was
// removed; these helpers are unrelated to AFMF and must survive).

#include <vector>

#include "fsr3_common.h"
#include "fsr_log.h"
#include "zero_frame_sync.h"

// ============================================================================
// Vulkan queue helper functions for zero_frame_sync.cpp
// ============================================================================

static VkQueue g_graphicsQueue = VK_NULL_HANDLE;
static VkQueue g_computeQueue = VK_NULL_HANDLE;
static uint32_t g_graphicsQueueFamilyIndex = 0;
static uint32_t g_computeQueueFamilyIndex = 0;

namespace glvk {

VkQueue fsr3_get_vk_graphics_queue(void) {
    return g_graphicsQueue;
}

VkQueue fsr3_get_vk_compute_queue(void) {
    return g_computeQueue;
}

uint32_t Fsr3GetVkGraphicsQueueFamilyIndex(void) {
    return g_graphicsQueueFamilyIndex;
}

} // namespace glvk

extern "C" {

void Fsr3SetVkQueues(VkDevice device, VkPhysicalDevice physicalDevice) {
    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) return;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
    if (queueFamilyCount == 0) return;

    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilies.data());

    for (uint32_t i = 0; i < queueFamilyCount; i++) {
        if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            g_graphicsQueueFamilyIndex = i;
            vkGetDeviceQueue(device, i, 0, &g_graphicsQueue);
            break;
        }
    }

    for (uint32_t i = 0; i < queueFamilyCount; i++) {
        if (queueFamilies[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
            g_computeQueueFamilyIndex = i;
            vkGetDeviceQueue(device, i, 0, &g_computeQueue);
            break;
        }
    }
}

} // extern "C"

// ============================================================================
// ScanlineSynchronizer::logDebug implementation
// ============================================================================

namespace glvk {

void ScanlineSynchronizer::logDebug(const char* message) {
    LOGD("[ScanlineSync] %s", message);
}

} // namespace glvk