/**
 * @file fsr3_vulkan_helpers_sdk22.cpp
 * @brief FSR Vulkan helper implementations using SDK 2.2.0 types.
 */

#include "fsr3_vulkan_helpers_sdk22.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <vulkan/vulkan.h>

#ifdef _WIN32
#include <windows.h>
#define LOG_VK(fmt, ...) do { \
    char _b[512]; snprintf(_b, sizeof(_b), "[VkHelper] " fmt "\n", ##__VA_ARGS__); \
    OutputDebugStringA(_b); \
} while(0)
#else
#define LOG_VK(fmt, ...) fprintf(stderr, "[VkHelper] " fmt "\n", ##__VA_ARGS__)
#endif

// ============================================================================
// Public API
// ============================================================================
size_t fsr3::vk::calculateScratchBufferSize(VkPhysicalDevice, uint32_t maxContexts) {
    return (16 * 1024 * 1024) + ((maxContexts > 1) ? (maxContexts - 1) * 4 * 1024 * 1024 : 0);
}

FfxErrorCode fsr3::vk::initInterface(FfxInterface* iface,
                                      VkDevice device,
                                      VkPhysicalDevice,
                                      void* scratchBuffer,
                                      size_t scratchBufferSize,
                                      uint32_t) {
    if (!iface || device == VK_NULL_HANDLE)
        return FFX_ERROR_INVALID_POINTER;
    memset(iface, 0, sizeof(FfxInterface));
    iface->device = device;
    iface->scratchBuffer = scratchBuffer;
    iface->scratchBufferSize = scratchBufferSize;
    LOG_VK("Vulkan interface initialized (SDK 2.2.0)");
    return FFX_OK;
}

void* fsr3::vk::wrapCommandBuffer(VkCommandBuffer cmdBuffer) {
    return reinterpret_cast<void*>(cmdBuffer);
}

void fsr3::vk::wrapImage(void* outResource, VkImage image, VkFormat format,
                          uint32_t width, uint32_t height, uint32_t state) {
    auto* r = static_cast<FfxApiResource*>(outResource);
    memset(r, 0, sizeof(FfxApiResource));
    r->resource = reinterpret_cast<void*>(image);
    r->description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
    r->description.width = width;
    r->description.height = height;
    r->description.depth = 1;
    r->description.mipCount = 1;
    r->description.flags = 0;
    r->state = static_cast<FfxApiResourceState>(state);
    (void)format;
}

FfxApiSurfaceFormat fsr3::vk::vkFormatToSurface(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM:      return FFX_API_SURFACE_FORMAT_R8G8B8A8_TYPELESS;
        case VK_FORMAT_R8G8B8A8_SRGB:       return FFX_API_SURFACE_FORMAT_R8G8B8A8_TYPELESS;
        case VK_FORMAT_B8G8R8A8_UNORM:      return FFX_API_SURFACE_FORMAT_R8G8B8A8_TYPELESS;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return FFX_API_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_R32_SFLOAT:          return FFX_API_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_R16G16_SFLOAT:       return FFX_API_SURFACE_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R16_SFLOAT:          return FFX_API_SURFACE_FORMAT_R16_FLOAT;
        case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return FFX_API_SURFACE_FORMAT_R11G11B10_FLOAT;
        case VK_FORMAT_D32_SFLOAT:          return FFX_API_SURFACE_FORMAT_R32_FLOAT;
        default: return FFX_API_SURFACE_FORMAT_R8G8B8A8_TYPELESS;
    }
}
