#pragma once

#include "fsr3_zerocopy_impl.h"
#include "fsr3_sdk_integration.h"
#include "fsr3_globals.h"
#include "gl_ext_types.h"
#include "fsr3_contracts.h"
#include "ffx_opengl_backend.h"
#include "gpu_sync_helpers.h"
#include "in_flight_command_tracker.h"
#include "scope_guard.h"
#include "vulkan_semaphore_utils.h"
#include "fsr4/fsr4_context.h"
#include <iostream>
#include <mutex>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cmath>

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#include <Windows.h>
#endif

#include <vulkan/vulkan.h>
#ifdef __linux__
#include <vulkan/vulkan_beta.h>
#include <vulkan/vulkan_xcb.h>
#ifndef VK_USE_PLATFORM_XCB_KHR
#define VK_USE_PLATFORM_XCB_KHR 1
#endif
#endif

#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_interface.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>

#ifndef PFN_vkGetSemaphoreWin32HandleKHR
typedef VkResult (VKAPI_PTR *PFN_vkGetSemaphoreWin32HandleKHR)(VkDevice device, const VkSemaphoreGetWin32HandleInfoKHR* pGetWin32HandleInfo, HANDLE* pHandle);
#endif
#ifndef PFN_vkGetMemoryWin32HandleKHR
typedef VkResult (VKAPI_PTR *PFN_vkGetMemoryWin32HandleKHR)(VkDevice device, const VkMemoryGetWin32HandleInfoKHR* pGetWin32HandleInfo, HANDLE* pHandle);
#endif
#ifndef PFN_vkWaitSemaphoresKHR
typedef VkResult (VKAPI_PTR *PFN_vkWaitSemaphoresKHR)(VkDevice device, const VkSemaphoreWaitInfo* pWaitInfo, uint64_t timeout);
#endif

#ifndef ZEROCOPY_LOG_INFO
#if ZEROCOPY_LOG_INFO_ENABLED
#define ZEROCOPY_LOG_INFO(fmt, ...) printf("[ZeroCopy] " fmt "\n", ##__VA_ARGS__)
#else
#define ZEROCOPY_LOG_INFO(fmt, ...)
#endif
#endif
#ifndef ZEROCOPY_LOG_ERROR
#if ZEROCOPY_LOG_ERROR_ENABLED
#define ZEROCOPY_LOG_ERROR(fmt, ...) fprintf(stderr, "[ZeroCopy ERROR] " fmt "\n", ##__VA_ARGS__)
#else
#define ZEROCOPY_LOG_ERROR(fmt, ...)
#endif
#endif
#ifndef ZEROCOPY_LOG_DEBUG
#if ZEROCOPY_LOG_DEBUG_ENABLED
#define ZEROCOPY_LOG_DEBUG(fmt, ...) printf("[ZeroCopy DEBUG] " fmt "\n", ##__VA_ARGS__)
#else
#define ZEROCOPY_LOG_DEBUG(fmt, ...)
#endif
#endif
#ifndef ZEROCOPY_LOG_WARN
#if ZEROCOPY_LOG_WARN_ENABLED
#define ZEROCOPY_LOG_WARN(fmt, ...) fprintf(stderr, "[ZeroCopy WARN] " fmt "\n", ##__VA_ARGS__)
#else
#define ZEROCOPY_LOG_WARN(fmt, ...)
#endif
#endif

namespace framegen {
namespace zerocopy {

class ResourceTracker {
public:
    void TrackVkCommandPoolCreated() { vkCommandPoolCount++; }
    void TrackVkCommandPoolDestroyed() { if (vkCommandPoolCount > 0) vkCommandPoolCount--; }
    void TrackVkImageCreated() { vkImageCount++; }
    void TrackVkImageDestroyed() { if (vkImageCount > 0) vkImageCount--; }
    void TrackVkMemoryCreated() { vkMemoryCount++; }
    void TrackVkMemoryDestroyed() { if (vkMemoryCount > 0) vkMemoryCount--; }
    void TrackVkImageViewCreated() { vkImageViewCount++; }
    void TrackVkImageViewDestroyed() { if (vkImageViewCount > 0) vkImageViewCount--; }
    void TrackVkSemaphoreCreated() { vkSemaphoreCount++; }
    void TrackVkSemaphoreDestroyed() { if (vkSemaphoreCount > 0) vkSemaphoreCount--; }
    void TrackGLTextureCreated() { glTextureCount++; }
    void TrackGLTextureDestroyed() { if (glTextureCount > 0) glTextureCount--; }
    void TrackGLMemoryObjectCreated() { glMemoryObjectCount++; }
    void TrackGLMemoryObjectDestroyed() { if (glMemoryObjectCount > 0) glMemoryObjectCount--; }
    void TrackGLSemaphoreCreated() { glSemaphoreCount++; }
    void TrackGLSemaphoreDestroyed() { if (glSemaphoreCount > 0) glSemaphoreCount--; }
    void TrackSharedHandleCreated() { sharedHandleCount++; }
    void TrackSharedHandleClosed() { if (sharedHandleCount > 0) sharedHandleCount--; }
    void PrintSummary() {
        ZEROCOPY_LOG_INFO("Resource Summary: VK(%d images, %d memory, %d views, %d semaphores, %d pools) GL(%d textures, %d memory, %d semaphores) Handles(%d)",
            vkImageCount, vkMemoryCount, vkImageViewCount, vkSemaphoreCount, vkCommandPoolCount,
            glTextureCount, glMemoryObjectCount, glSemaphoreCount, sharedHandleCount);
    }
    void ReportLeaks() {
        if (vkImageCount > 0 || vkMemoryCount > 0 || vkImageViewCount > 0 || vkSemaphoreCount > 0 || vkCommandPoolCount > 0) {
            ZEROCOPY_LOG_WARN("Vulkan resource leak detected!");
        }
        if (glTextureCount > 0 || glMemoryObjectCount > 0 || glSemaphoreCount > 0) {
            ZEROCOPY_LOG_WARN("OpenGL resource leak detected!");
        }
        if (sharedHandleCount > 0) {
            ZEROCOPY_LOG_WARN("Shared handle leak detected!");
        }
    }
private:
    uint32_t vkCommandPoolCount = 0;
    uint32_t vkImageCount = 0;
    uint32_t vkMemoryCount = 0;
    uint32_t vkImageViewCount = 0;
    uint32_t vkSemaphoreCount = 0;
    uint32_t glTextureCount = 0;
    uint32_t glMemoryObjectCount = 0;
    uint32_t glSemaphoreCount = 0;
    uint32_t sharedHandleCount = 0;
};

extern ResourceTracker g_resourceTracker;
extern FSRCommandPool g_commandPool;
extern ZeroCopyResources g_resources;

void ClearAllGLErrors();
GLenum CheckAndLogGLError(const char* context);
bool CheckVulkanExtensions(VkPhysicalDevice physicalDevice);
bool CleanupZeroCopyInteropLocked();
uint64_t GetCurrentTimestampNs();

} // namespace zerocopy
} // namespace framegen
