/**
 * @file fsr3_vulkan_helpers_sdk22.h
 * @brief FSR Vulkan helper function declarations
 *
 * Uses SDK 2.2.0 types directly (compiled in ffx_sdk22 isolated target).
 * No type redefinitions - relies on ffx_api.h and ffx_interface.h.
 */

#ifndef FSR3_VULKAN_HELPERS_SDK22_H
#define FSR3_VULKAN_HELPERS_SDK22_H

#include <vulkan/vulkan.h>
#include <cstddef>
#include <cstdint>

// SDK 2.2.0 types (isolated target, no conflict with SDK 1.x)
#include "FidelityFX/ffx_api_types.h"
#include <ffx_error.h>
#include <ffx_interface.h>

// ============================================================================
// Vulkan helper function declarations
// ============================================================================
namespace fsr3 {
namespace vk {

/// Estimate scratch buffer size for FSR upscaling.
size_t calculateScratchBufferSize(VkPhysicalDevice physicalDevice, uint32_t maxContexts);

/// Initialize an FfxInterface for Vulkan (SDK 2.1+ compatible).
/// Sets up function pointers and device state.
FfxErrorCode initInterface(FfxInterface* interface,
                           VkDevice device,
                           VkPhysicalDevice physicalDevice,
                           void* scratchBuffer,
                           size_t scratchBufferSize,
                           uint32_t maxContexts);

/// Wrap a VkCommandBuffer as an opaque command list.
void* wrapCommandBuffer(VkCommandBuffer cmdBuffer);

/// Wrap a VkImage into an opaque resource structure.
void wrapImage(void* outResource, VkImage image, VkFormat format,
               uint32_t width, uint32_t height,
               uint32_t state);

/// Convert VkFormat to SDK surface format.
FfxApiSurfaceFormat vkFormatToSurface(VkFormat format);

}  // namespace vk
}  // namespace fsr3

#endif // FSR3_VULKAN_HELPERS_SDK22_H
