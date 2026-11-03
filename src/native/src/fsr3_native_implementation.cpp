#define FSR3_JNI_BUILD
#define FSR3_NATIVE_IMPLEMENTATION

#include <jni.h>
#include <vulkan/vulkan.h>

#include <mutex>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <atomic>
#include <vector>
#include <memory>
#include <algorithm>
#include <unordered_map>
#include <cmath>

// AMD FidelityFX SDK includes
#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_interface.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>

#include "fsr4/fsr4_context.h"

#ifdef _WIN32
#include <windows.h>
#include <vulkan/vulkan_win32.h>
#endif

// Logging macros
#ifdef _DEBUG
#include <cstdio>
#define LOG_PRINT(fmt, ...) do { printf("[FSR3-Native] " fmt "\n", ##__VA_ARGS__); fflush(stdout); } while(0)
#else
#define LOG_PRINT(fmt, ...) do { } while(0)
#endif

#define LOG_ERROR(fmt, ...) LOG_PRINT("[ERROR] " fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...) LOG_PRINT("[WARN] " fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt, ...) LOG_PRINT("[INFO] " fmt, ##__VA_ARGS__)
#define LOG_DEBUG(fmt, ...) LOG_PRINT("[DEBUG] " fmt, ##__VA_ARGS__)

// Global state
static std::mutex g_stateMutex;

static VkInstance g_instance = VK_NULL_HANDLE;
static VkDevice g_device = VK_NULL_HANDLE;
static VkPhysicalDevice g_physicalDevice = VK_NULL_HANDLE;
static VkQueue g_queue = VK_NULL_HANDLE;
static uint32_t g_queueFamilyIndex = 0;
static bool g_vulkanInitialized = false;

static std::atomic<uint64_t> g_currentSemaphoreValue(0);

static std::unordered_map<VkImage, VkDeviceMemory> g_importedImageMemory;

// Timeline semaphore for zero-copy sync
static VkSemaphore g_vkTimelineSemaphore = VK_NULL_HANDLE;

// GL timeline semaphore (handle that GL can import)
static int g_glTimelineSemaphoreHandle = 0;

// Command buffer for FSR dispatch
static VkCommandPool g_commandPool = VK_NULL_HANDLE;
static VkCommandBuffer g_commandBuffer = VK_NULL_HANDLE;

// Fence for tracking GPU completion
static VkFence g_dispatchFence = VK_NULL_HANDLE;

// FSR3 context
static FfxFsr3Context g_fsr3Context = {};
static bool g_fsr3ContextInitialized = false;
static int g_fsr3FrameIndex = 0;
static float g_fsr3Sharpness = 0.0f;
static bool g_hdrMode = false;
static bool g_debugMode = false;
static float g_renderScale = 1.0f;

// Scratch buffer for FSR
static constexpr size_t FFX_SCRATCH_BUFFER_SIZE = (size_t)64 * 1024 * 1024;
static std::vector<uint8_t> g_scratchBuffer;

// Import table for Win32 semaphore functions
#ifdef _WIN32
typedef VkResult (VKAPI_PTR *PFN_vkGetSemaphoreWin32HandleKHR)(VkDevice, const VkSemaphoreGetWin32HandleInfoKHR*, HANDLE*);
typedef VkResult (VKAPI_PTR *PFN_vkImportSemaphoreWin32HandleKHR)(VkDevice, const VkImportSemaphoreWin32HandleInfoKHR*);
typedef PFN_vkGetDeviceProcAddrType PFN_vkGetInstanceProcAddrType;

static PFN_vkGetSemaphoreWin32HandleKHR g_vkGetSemaphoreWin32HandleKHR = nullptr;
static PFN_vkImportSemaphoreWin32HandleKHR g_vkImportSemaphoreWin32HandleKHR = nullptr;
#endif

// Helper: Get function pointer
template<typename T>
static T getDeviceProcAddr(const char* name) {
    if (g_device == VK_NULL_HANDLE) return nullptr;
    auto func = (T)vkGetDeviceProcAddr(g_device, name);
    return func;
}

// Helper: Find memory type
static uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    if (g_physicalDevice == VK_NULL_HANDLE) return UINT32_MAX;
    
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(g_physicalDevice, &memProps);
    
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((typeFilter & (1u << i)) && 
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return UINT32_MAX;
}

// Helper: Ensure command buffer is ready
static bool ensureCommandBuffer() {
    if (g_device == VK_NULL_HANDLE || g_queue == VK_NULL_HANDLE) {
        return false;
    }

    std::lock_guard<std::mutex> lock(g_stateMutex);

    if (g_commandPool == VK_NULL_HANDLE) {
        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = g_queueFamilyIndex;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

        VkResult result = vkCreateCommandPool(g_device, &poolInfo, nullptr, &g_commandPool);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to create command pool: %d", result);
            return false;
        }
        LOG_INFO("Created command pool: %u", g_commandPool);
    }

    if (g_commandBuffer == VK_NULL_HANDLE) {
        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = g_commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        VkResult result = vkAllocateCommandBuffers(g_device, &allocInfo, &g_commandBuffer);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to allocate command buffer: %d", result);
            return false;
        }
        LOG_INFO("Allocated command buffer: %p", (void*)g_commandBuffer);
    }

    // Reset command buffer before recording (required by Vulkan spec if it was previously submitted)
    if (g_commandBuffer != VK_NULL_HANDLE) {
        VkResult result = vkResetCommandBuffer(g_commandBuffer, VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to reset command buffer: %d", result);
            return false;
        }
    }

    // Ensure fence exists for tracking GPU completion
    if (g_dispatchFence == VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;  // Start as signaled (idle)
        
        VkResult result = vkCreateFence(g_device, &fenceInfo, nullptr, &g_dispatchFence);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to create dispatch fence: %d", result);
            return false;
        }
        LOG_INFO("Created dispatch fence: %p", (void*)g_dispatchFence);
    }

    return true;
}

// Helper: Create timeline semaphore
static VkResult createTimelineSemaphoreInternal(bool exportable) {
    if (g_device == VK_NULL_HANDLE) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    // Check if timeline semaphore is already created
    if (g_vkTimelineSemaphore != VK_NULL_HANDLE) {
        return VK_SUCCESS;
    }

    VkSemaphoreTypeCreateInfo timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    timelineInfo.pNext = nullptr;
    timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    timelineInfo.initialValue = 0;

    VkSemaphoreCreateInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &timelineInfo;
    semaphoreInfo.flags = 0;

    VkExportSemaphoreHandleInfoWin32KHR exportInfo = {};
    if (exportable) {
        exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_HANDLE_INFO_KHR;
        exportInfo.pNext = nullptr;
        exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        exportInfo.pName = nullptr;
        exportInfo.dedicatedExport = VK_NULL_HANDLE;
        exportInfo.clientData = nullptr;
        
        // Chain export info
        timelineInfo.pNext = &exportInfo;
    }

    VkSemaphore semaphore;
    VkResult result = vkCreateSemaphore(g_device, &semaphoreInfo, nullptr, &semaphore);
    if (result == VK_SUCCESS) {
        g_vkTimelineSemaphore = semaphore;
        LOG_INFO("Created timeline semaphore: %p (exportable=%d)", 
                 (void*)semaphore, exportable ? 1 : 0);
    } else {
        LOG_ERROR("Failed to create timeline semaphore: %d", result);
    }
    return result;
}

// Helper: Destroy timeline semaphore
static void destroyTimelineSemaphoreInternal() {
    if (g_device != VK_NULL_HANDLE && g_vkTimelineSemaphore != VK_NULL_HANDLE) {
        vkDestroySemaphore(g_device, g_vkTimelineSemaphore, nullptr);
        LOG_INFO("Destroyed timeline semaphore");
        g_vkTimelineSemaphore = VK_NULL_HANDLE;
    }
}

// Helper: Destroy command pool
static void destroyCommandPoolInternal() {
    if (g_device != VK_NULL_HANDLE) {
        if (g_commandBuffer != VK_NULL_HANDLE) {
            if (g_commandPool != VK_NULL_HANDLE) {
                vkFreeCommandBuffers(g_device, g_commandPool, 1, &g_commandBuffer);
            }
            g_commandBuffer = VK_NULL_HANDLE;
        }
        if (g_commandPool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(g_device, g_commandPool, nullptr);
            g_commandPool = VK_NULL_HANDLE;
            LOG_INFO("Destroyed command pool");
        }
    }
}

// ============================================================
// P0 CORE: Vulkan Backend Initialization
// ============================================================

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend(
    JNIEnv* env, jclass clazz) {
    
    LOG_INFO("initializeVulkanBackend called");
    return JNI_TRUE;
}

JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend__Ljava_lang_System_2(
    JNIEnv* env, jclass clazz, jobject system) {
    
    LOG_INFO("initializeVulkanBackend(system) called");
    
    jlongArray result = env->NewLongArray(2);
    if (result == nullptr) {
        return nullptr;
    }
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    jlong handles[2] = {0, 0};
    
    if (g_device != VK_NULL_HANDLE) {
        handles[0] = reinterpret_cast<jlong>(g_device);
        handles[1] = reinterpret_cast<jlong>(g_physicalDevice);
        LOG_INFO("Returning handles: device=%p, physDev=%p", 
                 (void*)g_device, (void*)g_physicalDevice);
    }
    
    env->SetLongArrayRegion(result, 0, 2, handles);
    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanInitialize(
    JNIEnv* env, jclass clazz, jlong device, jlong physicalDevice) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    VkDevice vkDevice = reinterpret_cast<VkDevice>(device);
    VkPhysicalDevice vkPhysicalDevice = reinterpret_cast<VkPhysicalDevice>(physicalDevice);
    
    if (vkDevice == VK_NULL_HANDLE || vkPhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("Invalid Vulkan handles: device=%p, physDev=%p", 
                  (void*)vkDevice, (void*)vkPhysicalDevice);
        return JNI_FALSE;
    }
    
    g_device = vkDevice;
    g_physicalDevice = vkPhysicalDevice;
    
    // Get queue family index (assuming first graphics queue)
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, nullptr);
    
    if (queueFamilyCount > 0) {
        std::vector<VkQueueFamilyProperties> families(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, families.data());
        
        for (uint32_t i = 0; i < queueFamilyCount; i++) {
            if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                g_queueFamilyIndex = i;
                break;
            }
        }
        
        vkGetDeviceQueue(g_device, g_queueFamilyIndex, 0, &g_queue);
        LOG_INFO("Got queue: family=%u, queue=%p", g_queueFamilyIndex, (void*)g_queue);
    }
    
    // Get Win32 semaphore function pointers
    // Note: vkGetDeviceProcAddr may not return extension functions on all drivers
    // Use vkGetInstanceProcAddr(NULL, ...) which the spec says also works for device-level functions
#ifdef _WIN32
    // First try vkGetDeviceProcAddr with device (works on NVIDIA and some others)
    g_vkGetSemaphoreWin32HandleKHR = 
        (PFN_vkGetSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(g_device, "vkGetSemaphoreWin32HandleKHR");
    
    // If that failed, try getting vkGetDeviceProcAddr itself via vkGetInstanceProcAddr
    if (g_vkGetSemaphoreWin32HandleKHR == nullptr) {
        // vkGetInstanceProcAddr with nullptr instance should work for global functions
        auto vkGetDeviceProcAddrFunc = (PFN_vkGetDeviceProcAddr)vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr");
        if (vkGetDeviceProcAddrFunc) {
            g_vkGetSemaphoreWin32HandleKHR = 
                (PFN_vkGetSemaphoreWin32HandleKHR)vkGetDeviceProcAddrFunc(g_device, "vkGetSemaphoreWin32HandleKHR");
        }
    }
    
    g_vkImportSemaphoreWin32HandleKHR = 
        (PFN_vkImportSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(g_device, "vkImportSemaphoreWin32HandleKHR");
    if (g_vkImportSemaphoreWin32HandleKHR == nullptr) {
        auto vkGetDeviceProcAddrFunc = (PFN_vkGetDeviceProcAddr)vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr");
        if (vkGetDeviceProcAddrFunc) {
            g_vkImportSemaphoreWin32HandleKHR = 
                (PFN_vkImportSemaphoreWin32HandleKHR)vkGetDeviceProcAddrFunc(g_device, "vkImportSemaphoreWin32HandleKHR");
        }
    }
    
    if (g_vkGetSemaphoreWin32HandleKHR) {
        LOG_INFO("vkGetSemaphoreWin32HandleKHR function loaded");
    } else {
        LOG_WARN("vkGetSemaphoreWin32HandleKHR not available - semaphore export will fail");
    }
#endif

    g_vulkanInitialized = true;
    LOG_INFO("Vulkan initialized: device=%p, physDev=%p, queue=%p", 
             (void*)g_device, (void*)g_physicalDevice, (void*)g_queue);
    
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanShutdown(
    JNIEnv* env, jclass clazz) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    LOG_INFO("nativeVulkanShutdown: initialized=%d", g_vulkanInitialized ? 1 : 0);
    
    if (!g_vulkanInitialized) {
        return;
    }
    
    // Wait for device idle
    if (g_device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(g_device);
    }
    
    // Cleanup FSR3 context
    if (g_fsr3ContextInitialized) {
        ffxFsr3ContextDestroy(&g_fsr3Context);
        g_fsr3ContextInitialized = false;
        LOG_INFO("FSR3 context destroyed");
    }
    
    // Destroy timeline semaphore
    destroyTimelineSemaphoreInternal();
    
    // Destroy command pool
    destroyCommandPoolInternal();
    
    // Destroy dispatch fence
    if (g_dispatchFence != VK_NULL_HANDLE) {
        vkDestroyFence(g_device, g_dispatchFence, nullptr);
        g_dispatchFence = VK_NULL_HANDLE;
        LOG_INFO("Dispatch fence destroyed");
    }

    // Free imported texture memory and destroy images
    for (auto& pair : g_importedImageMemory) {
        vkFreeMemory(g_device, pair.second, nullptr);
        vkDestroyImage(g_device, pair.first, nullptr);
    }
    g_importedImageMemory.clear();
    LOG_INFO("Imported texture memory freed");
    
    g_vulkanInitialized = false;
    LOG_INFO("Vulkan shutdown complete");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsVulkanInitialized(
    JNIEnv* env, jclass clazz) {
    return g_vulkanInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVkDevice(
    JNIEnv* env, jclass clazz) {
    return reinterpret_cast<jlong>(g_device);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVkPhysicalDevice(
    JNIEnv* env, jclass clazz) {
    return reinterpret_cast<jlong>(g_physicalDevice);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDeviceWaitIdle(
    JNIEnv* env, jclass clazz) {
    
    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("Device is null");
        return JNI_FALSE;
    }
    
    VkResult result = vkDeviceWaitIdle(g_device);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkDeviceWaitIdle failed: %d", result);
        return JNI_FALSE;
    }
    
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_shutdown(
    JNIEnv* env, jclass clazz) {
    Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanShutdown(env, clazz);
}

// ============================================================
// P0 CORE: Frame Sync Initialization
// ============================================================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFrameSync(
    JNIEnv* env, jclass clazz, jint renderW, jint renderH, jint displayW, jint displayH) {
    
    LOG_INFO("initializeFrameSync: %dx%d -> %dx%d", renderW, renderH, displayW, displayH);
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("Device not initialized - cannot create timeline semaphore");
        return JNI_FALSE;
    }
    
    // Create timeline semaphore for GL-VK sync
    VkResult result = createTimelineSemaphoreInternal(true);  // exportable for GL
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to create timeline semaphore: %d", result);
        return JNI_FALSE;
    }
    
    // Prepare scratch buffer for FSR
    if (g_scratchBuffer.size() < FFX_SCRATCH_BUFFER_SIZE) {
        g_scratchBuffer.resize(FFX_SCRATCH_BUFFER_SIZE);
        LOG_INFO("Allocated scratch buffer: %zu bytes", FFX_SCRATCH_BUFFER_SIZE);
    }
    
    LOG_INFO("Frame sync initialized successfully");
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFSR3ZeroCopy(
    JNIEnv* env, jclass clazz, jint renderW, jint renderH, jint displayW, jint displayH) {
    return Java_com_framegeneration_fsr3_FSR3Native_initializeFrameSync(
        env, clazz, renderW, renderH, displayW, displayH);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFrameSync(
    JNIEnv* env, jclass clazz) {
    
    LOG_INFO("cleanupFrameSync called");
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (g_device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(g_device);
    }
    
    destroyTimelineSemaphoreInternal();
    destroyCommandPoolInternal();
    
    g_currentSemaphoreValue.store(0);
    LOG_INFO("Frame sync cleaned up");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFSR3ZeroCopy(
    JNIEnv* env, jclass clazz) {
    Java_com_framegeneration_fsr3_FSR3Native_cleanupFrameSync(env, clazz);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanup(
    JNIEnv* env, jclass clazz) {
    Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanShutdown(env, clazz);
}

// ============================================================
// P0 CORE: Timeline Semaphore Operations
// ============================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkTimelineSemaphoreHandle(
    JNIEnv* env, jclass clazz) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (g_vkTimelineSemaphore == VK_NULL_HANDLE) {
        LOG_WARN("Timeline semaphore not created");
        return 0;
    }
    
#ifdef _WIN32
    if (g_vkGetSemaphoreWin32HandleKHR == nullptr) {
        LOG_ERROR("vkGetSemaphoreWin32HandleKHR not available");
        return 0;
    }
    
    VkSemaphoreGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.semaphore = g_vkTimelineSemaphore;
    getHandleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    
    HANDLE handle = nullptr;
    VkResult result = g_vkGetSemaphoreWin32HandleKHR(g_device, &getHandleInfo, &handle);
    
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkGetSemaphoreWin32HandleKHR failed: %d", result);
        return 0;
    }
    
    LOG_INFO("Got Win32 semaphore handle: %p", (void*)handle);
    return reinterpret_cast<jlong>(handle);
#else
    LOG_WARN("Win32 semaphore export not supported on this platform");
    return 0;
#endif
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getGLTimelineSemaphore(
    JNIEnv* env, jclass clazz) {
    return Java_com_framegeneration_fsr3_FSR3Native_getVkTimelineSemaphoreHandle(env, clazz);
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getGLTimelineSemaphoreInt(
    JNIEnv* env, jclass clazz) {
    // On Windows, we return the low 32 bits of the handle
    jlong handle = Java_com_framegeneration_fsr3_FSR3Native_getVkTimelineSemaphoreHandle(env, clazz);
    return static_cast<jint>(handle & 0xFFFFFFFF);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_signalSemaphore(
    JNIEnv* env, jclass clazz, jlong value, jint texture) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (g_vkTimelineSemaphore == VK_NULL_HANDLE) {
        LOG_ERROR("Timeline semaphore not initialized");
        return;
    }
    
    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("Device not initialized");
        return;
    }
    
    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = g_vkTimelineSemaphore;
    signalInfo.value = static_cast<uint64_t>(value);
    
    VkResult result = vkSignalSemaphore(g_device, &signalInfo);
    if (result == VK_SUCCESS) {
        g_currentSemaphoreValue.store(static_cast<uint64_t>(value));
        LOG_DEBUG("Semaphore signaled: value=%llu, texture=%d", 
                  (unsigned long long)value, texture);
    } else {
        LOG_ERROR("vkSignalSemaphore failed: %d", result);
    }
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_waitSemaphore(
    JNIEnv* env, jclass clazz, jlong value, jint texture, jlong timeoutNs) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (g_vkTimelineSemaphore == VK_NULL_HANDLE) {
        LOG_ERROR("Timeline semaphore not initialized");
        return JNI_FALSE;
    }
    
    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("Device not initialized");
        return JNI_FALSE;
    }
    
    uint64_t waitValue = static_cast<uint64_t>(value);
    
    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &g_vkTimelineSemaphore;
    waitInfo.pValues = &waitValue;
    
    VkResult result = vkWaitSemaphores(g_device, &waitInfo, static_cast<uint64_t>(timeoutNs));
    
    if (result == VK_SUCCESS) {
        LOG_DEBUG("Semaphore wait succeeded: value=%llu, texture=%d", 
                  (unsigned long long)value, texture);
        return JNI_TRUE;
    } else if (result == VK_TIMEOUT) {
        LOG_WARN("Semaphore wait timeout: value=%llu, timeout=%lluns", 
                 (unsigned long long)value, (unsigned long long)timeoutNs);
        return JNI_FALSE;
    } else {
        LOG_ERROR("vkWaitSemaphores failed: %d", result);
        return JNI_FALSE;
    }
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getSemaphoreValueSync(
    JNIEnv* env, jclass clazz) {
    
    if (g_device == VK_NULL_HANDLE || g_vkTimelineSemaphore == VK_NULL_HANDLE) {
        return static_cast<jlong>(g_currentSemaphoreValue.load());
    }
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    uint64_t value = 0;
    VkResult result = vkGetSemaphoreCounterValue(g_device, g_vkTimelineSemaphore, &value);
    
    if (result == VK_SUCCESS) {
        g_currentSemaphoreValue.store(value);
        return static_cast<jlong>(value);
    }
    
    LOG_WARN("vkGetSemaphoreCounterValue failed: %d, returning cached value", result);
    return static_cast<jlong>(g_currentSemaphoreValue.load());
}

// ============================================================
// P0 CORE: Vulkan Shared Semaphore
// ============================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createVulkanSharedSemaphore(
    JNIEnv* env, jclass clazz) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("Device not initialized");
        return 0;
    }
    
    VkExportSemaphoreHandleInfoWin32KHR exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_HANDLE_INFO_KHR;
    exportInfo.pNext = nullptr;
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    exportInfo.pName = nullptr;
    exportInfo.dedicatedExport = VK_NULL_HANDLE;
    exportInfo.clientData = nullptr;
    
    VkSemaphoreTypeCreateInfo timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    timelineInfo.pNext = &exportInfo;
    timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    timelineInfo.initialValue = 0;
    
    VkSemaphoreCreateInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &timelineInfo;
    semaphoreInfo.flags = 0;
    
    VkSemaphore semaphore;
    VkResult result = vkCreateSemaphore(g_device, &semaphoreInfo, nullptr, &semaphore);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to create shared semaphore: %d", result);
        return 0;
    }
    
    LOG_INFO("Created shared semaphore: %p", (void*)semaphore);
    return reinterpret_cast<jlong>(semaphore);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyVulkanSharedSemaphore(
    JNIEnv* env, jclass clazz, jlong semaphore) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (g_device == VK_NULL_HANDLE || semaphore == 0) {
        return;
    }
    
    VkSemaphore vkSem = reinterpret_cast<VkSemaphore>(semaphore);
    vkDestroySemaphore(g_device, vkSem, nullptr);
    LOG_INFO("Destroyed semaphore: %p", (void*)vkSem);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanSharedSemaphoreHandle(
    JNIEnv* env, jclass clazz, jlong semaphore) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (g_device == VK_NULL_HANDLE || semaphore == 0) {
        LOG_ERROR("Invalid device or semaphore");
        return 0;
    }
    
#ifdef _WIN32
    if (g_vkGetSemaphoreWin32HandleKHR == nullptr) {
        LOG_ERROR("vkGetSemaphoreWin32HandleKHR not available");
        return 0;
    }
    
    VkSemaphore vkSem = reinterpret_cast<VkSemaphore>(semaphore);
    
    VkSemaphoreGetWin32HandleInfoKHR getHandleInfo = {};
    getHandleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    getHandleInfo.semaphore = vkSem;
    getHandleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    
    HANDLE handle = nullptr;
    VkResult result = g_vkGetSemaphoreWin32HandleKHR(g_device, &getHandleInfo, &handle);
    
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkGetSemaphoreWin32HandleKHR failed: %d", result);
        return 0;
    }
    
    LOG_INFO("Got semaphore Win32 handle: %p", (void*)handle);
    return reinterpret_cast<jlong>(handle);
#else
    return 0;
#endif
}

// ============================================================
// P0 CORE: GL Texture Import
// ============================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_importGLTexture__JIIIIJ(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint glTextureId,
    jint width, jint height, jint format, jlong sharedHandle) {

    LOG_INFO("importGLTexture: glTex=%d, %dx%d, format=%d, sharedHandle=0x%llx",
             glTextureId, width, height, format, (unsigned long long)sharedHandle);

    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("importGLTexture: Vulkan device not initialized");
        return 0;
    }

    if (width <= 0 || height <= 0) {
        LOG_ERROR("importGLTexture: Invalid dimensions %dx%d", width, height);
        return 0;
    }

    VkFormat vkFormat = static_cast<VkFormat>(format);
    if (vkFormat == VK_FORMAT_UNDEFINED) {
        vkFormat = VK_FORMAT_R8G8B8A8_UNORM;
    }

    std::lock_guard<std::mutex> lock(g_stateMutex);

    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = &externalInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = vkFormat;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_STORAGE_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkImage image = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(g_device, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        LOG_ERROR("importGLTexture: vkCreateImage failed: %d", result);
        return 0;
    }

    if (sharedHandle == 0) {
        LOG_INFO("importGLTexture: No shared handle provided, image created without memory import");
        return reinterpret_cast<jlong>(image);
    }

    VkMemoryRequirements memReqs = {};
    vkGetImageMemoryRequirements(g_device, image, &memReqs);

    uint32_t memoryTypeIndex = findMemoryType(
        memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memoryTypeIndex == UINT32_MAX) {
        LOG_WARN("importGLTexture: Device-local memory not found, trying any available type");
        memoryTypeIndex = findMemoryType(memReqs.memoryTypeBits, 0);
    }
    if (memoryTypeIndex == UINT32_MAX) {
        LOG_ERROR("importGLTexture: No suitable memory type found");
        vkDestroyImage(g_device, image, nullptr);
        return 0;
    }

#ifdef _WIN32
    VkImportMemoryWin32HandleInfoKHR importInfo = {};
    importInfo.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
    importInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    importInfo.handle = reinterpret_cast<HANDLE>(sharedHandle);
    importInfo.name = nullptr;

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.pNext = &importInfo;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory deviceMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(g_device, &allocInfo, nullptr, &deviceMemory);
    if (result != VK_SUCCESS) {
        LOG_ERROR("importGLTexture: vkAllocateMemory (import) failed: %d", result);
        vkDestroyImage(g_device, image, nullptr);
        return 0;
    }

    result = vkBindImageMemory(g_device, image, deviceMemory, 0);
    if (result != VK_SUCCESS) {
        LOG_ERROR("importGLTexture: vkBindImageMemory failed: %d", result);
        vkFreeMemory(g_device, deviceMemory, nullptr);
        vkDestroyImage(g_device, image, nullptr);
        return 0;
    }

    g_importedImageMemory[image] = deviceMemory;

    LOG_INFO("importGLTexture: Imported GL texture %d as VkImage %p (memory %p, size %llu)",
             glTextureId, (void*)image, (void*)deviceMemory,
             (unsigned long long)memReqs.size);

    return reinterpret_cast<jlong>(image);
#else
    LOG_ERROR("importGLTexture: Win32 handle import not supported on this platform");
    vkDestroyImage(g_device, image, nullptr);
    return 0;
#endif
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_importGLTexture__III(
    JNIEnv* env, jclass clazz, jint glTextureId, jint width, jint height) {
    return Java_com_framegeneration_fsr3_FSR3Native_importGLTexture__JIIIIJ(
        env, clazz, 0, glTextureId, width, height,
        static_cast<jint>(VK_FORMAT_R8G8B8A8_UNORM), 0);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_releaseTexture(
    JNIEnv* env, jclass clazz, jlong contextHandle, jlong texturePtr) {

    if (texturePtr == 0) return;

    std::lock_guard<std::mutex> lock(g_stateMutex);

    if (g_device == VK_NULL_HANDLE) {
        LOG_ERROR("releaseTexture: Device not initialized");
        return;
    }

    VkImage image = reinterpret_cast<VkImage>(texturePtr);

    auto it = g_importedImageMemory.find(image);
    if (it != g_importedImageMemory.end()) {
        vkFreeMemory(g_device, it->second, nullptr);
        g_importedImageMemory.erase(it);
        LOG_INFO("releaseTexture: Freed imported memory for image %p", (void*)image);
    }

    vkDestroyImage(g_device, image, nullptr);
    LOG_INFO("releaseTexture: Destroyed image %p", (void*)image);
}

// ============================================================
// P0 CORE: FSR3 Context
// ============================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createFSR3Context(
    JNIEnv* env, jclass clazz, jlong vkInstance, jlong physicalDevice, jlong device,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean frameGenEnabled) {
    
    LOG_INFO("createFSR3Context: %dx%d -> %dx%d, frameGen=%d", 
             renderWidth, renderHeight, displayWidth, displayHeight, frameGenEnabled);
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    VkDevice vkDevice = reinterpret_cast<VkDevice>(device);
    VkPhysicalDevice vkPhysicalDevice = reinterpret_cast<VkPhysicalDevice>(physicalDevice);
    
    if (vkDevice == VK_NULL_HANDLE || vkPhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("Invalid Vulkan handles");
        return 0;
    }
    
    // Update device references if different
    if (g_device != vkDevice) {
        g_device = vkDevice;
    }
    if (g_physicalDevice != vkPhysicalDevice) {
        g_physicalDevice = vkPhysicalDevice;
    }
    
    // Destroy old context if exists
    if (g_fsr3ContextInitialized) {
        ffxFsr3ContextDestroy(&g_fsr3Context);
        g_fsr3ContextInitialized = false;
    }
    
    // Prepare scratch buffer
    if (g_scratchBuffer.size() < FFX_SCRATCH_BUFFER_SIZE) {
        g_scratchBuffer.resize(FFX_SCRATCH_BUFFER_SIZE);
    }
    
    // Get FFX interface for Vulkan
    VkDeviceContext vkCtx = {};
    vkCtx.vkDevice = vkDevice;
    vkCtx.vkPhysicalDevice = vkPhysicalDevice;
    vkCtx.vkDeviceProcAddr = vkGetDeviceProcAddr;
    
    FfxDevice ffxDevice = ffxGetDeviceVK(&vkCtx);
    
    // Get Vulkan interface
    FfxInterface vkInterface = {};
    FfxErrorCode result = ffxGetInterfaceVK(
        &vkInterface,
        ffxDevice,
        g_scratchBuffer.data(),
        g_scratchBuffer.size(),
        1);
    
    if (result != FFX_OK) {
        LOG_ERROR("ffxGetInterfaceVK failed: %d", result);
        return 0;
    }
    
    // Configure FSR3 context
    FfxFsr3ContextDescription desc = {};
    desc.flags = 0;
    
    if (frameGenEnabled) {
        desc.flags |= FFX_FSR3_ENABLE_ASYNC_WORKLOAD_SUPPORT;
    }
    if (g_hdrMode) {
        desc.flags |= FFX_FSR3_ENABLE_HIGH_DYNAMIC_RANGE;
    }
    desc.flags |= FFX_FSR3_ENABLE_DEPTH_INVERTED;
    desc.flags |= FFX_FSR3_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION;
    
    desc.maxRenderSize.width = renderWidth;
    desc.maxRenderSize.height = renderHeight;
    desc.displaySize.width = displayWidth;
    desc.displaySize.height = displayHeight;
    desc.upscaleOutputSize.width = displayWidth;
    desc.upscaleOutputSize.height = displayHeight;
    
    desc.backBufferFormat = FFX_SURFACE_FORMAT_RGBA16;
    
    // Use same interface for all (simplification - could separate if needed)
    desc.backendInterfaceSharedResources = vkInterface;
    desc.backendInterfaceUpscaling = vkInterface;
    desc.backendInterfaceFrameInterpolation = vkInterface;
    
    // Create FSR3 context
    result = ffxFsr3ContextCreate(&g_fsr3Context, &desc);
    
    if (result != FFX_OK) {
        LOG_ERROR("ffxFsr3ContextCreate failed: %d", result);
        return 0;
    }
    
    g_fsr3ContextInitialized = true;
    g_fsr3FrameIndex = 0;
    
    LOG_INFO("FSR3 context created successfully: %p", (void*)&g_fsr3Context);
    return reinterpret_cast<jlong>(&g_fsr3Context);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(
    JNIEnv* env, jclass clazz, jlong contextHandle) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    if (contextHandle != 0) {
        FfxFsr3Context* ctx = reinterpret_cast<FfxFsr3Context*>(contextHandle);
        ffxFsr3ContextDestroy(ctx);
        
        if (ctx == &g_fsr3Context) {
            g_fsr3ContextInitialized = false;
        }
        LOG_INFO("FSR3 context destroyed");
    }
}

// ============================================================
// P0 CORE: FSR3 Dispatch with Sync
// ============================================================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
    JNIEnv* env, jclass clazz, jlong contextHandle, jlong colorTexture,
    jlong depthTexture, jlong motionVectorTexture, jlong outputTexture) {
    
    LOG_DEBUG("dispatchFSR3: color=%llu, depth=%llu, motion=%llu, output=%llu",
              (unsigned long long)colorTexture, (unsigned long long)depthTexture,
              (unsigned long long)motionVectorTexture, (unsigned long long)outputTexture);
    
    if (!g_fsr3ContextInitialized) {
        LOG_ERROR("FSR3 context not initialized");
        return JNI_FALSE;
    }
    
    if (!ensureCommandBuffer()) {
        LOG_ERROR("Failed to get command buffer");
        return JNI_FALSE;
    }
    
    // Wait for previous frame to complete before reusing
    if (g_dispatchFence != VK_NULL_HANDLE) {
        VkResult waitResult = vkWaitForFences(g_device, 1, &g_dispatchFence, VK_TRUE, 1000000000ULL);  // 1 second timeout
        if (waitResult != VK_SUCCESS && waitResult != VK_TIMEOUT) {
            LOG_ERROR("vkWaitForFences failed before dispatch: %d", waitResult);
            return JNI_FALSE;
        }
        VkResult resetResult = vkResetFences(g_device, 1, &g_dispatchFence);
        if (resetResult != VK_SUCCESS) {
            LOG_ERROR("vkResetFences failed before dispatch: %d", resetResult);
            return JNI_FALSE;
        }
    }
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    // Begin command buffer
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    VkResult result = vkBeginCommandBuffer(g_commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer failed: %d", result);
        return JNI_FALSE;
    }
    
    // Transition input images to shader read layout if they are not already
    // FSR3 expects input images in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    if (colorTexture != 0) {
        VkImageMemoryBarrier colorBarrier = {};
        colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        colorBarrier.srcAccessMask = 0;
        colorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        colorBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        colorBarrier.image = reinterpret_cast<VkImage>(colorTexture);
        colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        colorBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        colorBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &colorBarrier);
    }
    
    if (motionVectorTexture != 0) {
        VkImageMemoryBarrier mvBarrier = {};
        mvBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        mvBarrier.srcAccessMask = 0;
        mvBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        mvBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        mvBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        mvBarrier.image = reinterpret_cast<VkImage>(motionVectorTexture);
        mvBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        mvBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        mvBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &mvBarrier);
    }
    
    // Transition output image to general layout for compute write
    if (outputTexture != 0) {
        VkImageMemoryBarrier outBarrier = {};
        outBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        outBarrier.srcAccessMask = 0;
        outBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        outBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        outBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        outBarrier.image = reinterpret_cast<VkImage>(outputTexture);
        outBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        outBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        outBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &outBarrier);
    }
    
    // Build FSR3 dispatch params
    FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
    dispatchDesc.commandList = ffxGetCommandListVK(g_commandBuffer);
    
    // Set resources
    dispatchDesc.color.resource = reinterpret_cast<void*>(colorTexture);
    dispatchDesc.depth.resource = reinterpret_cast<void*>(depthTexture);
    dispatchDesc.motionVectors.resource = reinterpret_cast<void*>(motionVectorTexture);
    dispatchDesc.upscaleOutput.resource = reinterpret_cast<void*>(outputTexture);
    
    // Set render size (can be 0 to use context default)
    dispatchDesc.renderSize.width = 0;
    dispatchDesc.renderSize.height = 0;
    
    // Calculate jitter offset
    int32_t phaseCount = ffxFsr3GetJitterPhaseCount(0, 0);
    if (phaseCount <= 0) phaseCount = 16;
    
    float jitterX = 0.0f, jitterY = 0.0f;
    ffxFsr3GetJitterOffset(&jitterX, &jitterY, g_fsr3FrameIndex % phaseCount, phaseCount);
    
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = 1.0f;
    dispatchDesc.motionVectorScale.y = 1.0f;
    
    // Sharpening
    dispatchDesc.enableSharpening = (g_fsr3Sharpness > 0.0f);
    dispatchDesc.sharpness = g_fsr3Sharpness;
    
    // Timing
    dispatchDesc.frameTimeDelta = 16.67f;  // Default ~60fps
    
    // Reset detection
    dispatchDesc.reset = (g_fsr3FrameIndex == 0);
    
    // Camera params
    dispatchDesc.cameraNear = 0.1f;
    dispatchDesc.cameraFar = 1000.0f;
    dispatchDesc.cameraFovAngleVertical = 1.0f;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;
    
    // Dispatch FSR3
    result = ffxFsr3ContextDispatchUpscale(&g_fsr3Context, &dispatchDesc);
    FfxErrorCode dispatchResult = result;

    // End command buffer (must always be called after Begin)
    VkResult endResult = vkEndCommandBuffer(g_commandBuffer);
    if (endResult != VK_SUCCESS) {
        LOG_ERROR("vkEndCommandBuffer failed: %d", endResult);
        return JNI_FALSE;
    }

    if (dispatchResult != FFX_OK) {
        LOG_ERROR("ffxFsr3ContextDispatchUpscale failed: %d", dispatchResult);
        return JNI_FALSE;
    }
    
    // Submit to queue with fence for completion tracking
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &g_commandBuffer;
    
    VkFence fenceToUse = (g_dispatchFence != VK_NULL_HANDLE) ? g_dispatchFence : VK_NULL_HANDLE;
    result = vkQueueSubmit(g_queue, 1, &submitInfo, fenceToUse);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkQueueSubmit failed: %d", result);
        return JNI_FALSE;
    }
    
    g_fsr3FrameIndex++;
    LOG_DEBUG("FSR3 dispatch complete, frame %d", g_fsr3FrameIndex);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3WithReactive(
    JNIEnv* env, jclass clazz, jlong contextHandle, jlong colorTexture,
    jlong depthTexture, jlong motionVectorTexture, jlong reactiveMask, jlong outputTexture) {
    
    LOG_DEBUG("dispatchFSR3WithReactive: color=%llu, depth=%llu, motion=%llu, reactive=%llu, output=%llu",
              (unsigned long long)colorTexture, (unsigned long long)depthTexture,
              (unsigned long long)motionVectorTexture, (unsigned long long)reactiveMask,
              (unsigned long long)outputTexture);
    
    if (!g_fsr3ContextInitialized) {
        LOG_ERROR("FSR3 context not initialized");
        return JNI_FALSE;
    }
    
    if (!ensureCommandBuffer()) {
        LOG_ERROR("Failed to get command buffer");
        return JNI_FALSE;
    }
    
    if (g_dispatchFence != VK_NULL_HANDLE) {
        VkResult waitResult = vkWaitForFences(g_device, 1, &g_dispatchFence, VK_TRUE, 1000000000ULL);
        if (waitResult == VK_SUCCESS || waitResult == VK_TIMEOUT) {
            VkResult resetResult = vkResetFences(g_device, 1, &g_dispatchFence);
            if (resetResult != VK_SUCCESS) {
                LOG_ERROR("vkResetFences failed before dispatch: %d", resetResult);
                return JNI_FALSE;
            }
        } else {
            LOG_ERROR("vkWaitForFences failed before dispatch: %d", waitResult);
            return JNI_FALSE;
        }
    }
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    VkResult result = vkBeginCommandBuffer(g_commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer failed: %d", result);
        return JNI_FALSE;
    }
    
    if (colorTexture != 0) {
        VkImageMemoryBarrier colorBarrier = {};
        colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        colorBarrier.srcAccessMask = 0;
        colorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        colorBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        colorBarrier.image = reinterpret_cast<VkImage>(colorTexture);
        colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        colorBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        colorBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &colorBarrier);
    }
    
    if (motionVectorTexture != 0) {
        VkImageMemoryBarrier mvBarrier = {};
        mvBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        mvBarrier.srcAccessMask = 0;
        mvBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        mvBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        mvBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        mvBarrier.image = reinterpret_cast<VkImage>(motionVectorTexture);
        mvBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        mvBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        mvBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &mvBarrier);
    }
    
    if (reactiveMask != 0) {
        VkImageMemoryBarrier reactiveBarrier = {};
        reactiveBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        reactiveBarrier.srcAccessMask = 0;
        reactiveBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        reactiveBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        reactiveBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        reactiveBarrier.image = reinterpret_cast<VkImage>(reactiveMask);
        reactiveBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        reactiveBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        reactiveBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &reactiveBarrier);
    }
    
    if (outputTexture != 0) {
        VkImageMemoryBarrier outBarrier = {};
        outBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        outBarrier.srcAccessMask = 0;
        outBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        outBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        outBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        outBarrier.image = reinterpret_cast<VkImage>(outputTexture);
        outBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        outBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        outBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &outBarrier);
    }
    
    FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
    dispatchDesc.commandList = ffxGetCommandListVK(g_commandBuffer);
    
    dispatchDesc.color.resource = reinterpret_cast<void*>(colorTexture);
    dispatchDesc.depth.resource = reinterpret_cast<void*>(depthTexture);
    dispatchDesc.motionVectors.resource = reinterpret_cast<void*>(motionVectorTexture);
    dispatchDesc.reactive.resource = reinterpret_cast<void*>(reactiveMask);
    dispatchDesc.upscaleOutput.resource = reinterpret_cast<void*>(outputTexture);
    
    dispatchDesc.renderSize.width = 0;
    dispatchDesc.renderSize.height = 0;
    
    int32_t phaseCount = ffxFsr3GetJitterPhaseCount(0, 0);
    if (phaseCount <= 0) phaseCount = 16;
    
    float jitterX = 0.0f, jitterY = 0.0f;
    ffxFsr3GetJitterOffset(&jitterX, &jitterY, g_fsr3FrameIndex % phaseCount, phaseCount);
    
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = 1.0f;
    dispatchDesc.motionVectorScale.y = 1.0f;
    
    dispatchDesc.enableSharpening = (g_fsr3Sharpness > 0.0f);
    dispatchDesc.sharpness = g_fsr3Sharpness;
    
    dispatchDesc.frameTimeDelta = 16.67f;
    
    dispatchDesc.reset = (g_fsr3FrameIndex == 0);
    
    dispatchDesc.cameraNear = 0.1f;
    dispatchDesc.cameraFar = 1000.0f;
    dispatchDesc.cameraFovAngleVertical = 1.0f;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;
    
    result = ffxFsr3ContextDispatchUpscale(&g_fsr3Context, &dispatchDesc);
    FfxErrorCode dispatchResult = result;

    VkResult endResult = vkEndCommandBuffer(g_commandBuffer);
    if (endResult != VK_SUCCESS) {
        LOG_ERROR("vkEndCommandBuffer failed: %d", endResult);
        return JNI_FALSE;
    }

    if (dispatchResult != FFX_OK) {
        LOG_ERROR("ffxFsr3ContextDispatchUpscale with reactive failed: %d", dispatchResult);
        return JNI_FALSE;
    }
    
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &g_commandBuffer;
    
    VkFence fenceToUse = (g_dispatchFence != VK_NULL_HANDLE) ? g_dispatchFence : VK_NULL_HANDLE;
    result = vkQueueSubmit(g_queue, 1, &submitInfo, fenceToUse);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkQueueSubmit failed: %d", result);
        return JNI_FALSE;
    }
    
    g_fsr3FrameIndex++;
    LOG_DEBUG("FSR3 dispatch with reactive complete, frame %d", g_fsr3FrameIndex);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSRWithSync(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, 
    jint width, jint height, jint displayW, jint displayH,
    jlong outputTex, jlong waitSem, jlong signalSem) {
    
    LOG_DEBUG("dispatchFSRWithSync: color=%llu, output=%llu, wait=%llu, signal=%llu",
              (unsigned long long)colorTex, (unsigned long long)outputTex,
              (unsigned long long)waitSem, (unsigned long long)signalSem);
    
    if (!g_fsr3ContextInitialized) {
        LOG_ERROR("FSR3 context not initialized");
        return JNI_FALSE;
    }
    
    if (!ensureCommandBuffer()) {
        LOG_ERROR("Failed to get command buffer");
        return JNI_FALSE;
    }
    
    // Wait for previous frame to complete
    if (g_dispatchFence != VK_NULL_HANDLE) {
        VkResult waitResult = vkWaitForFences(g_device, 1, &g_dispatchFence, VK_TRUE, 1000000000ULL);
        if (waitResult != VK_SUCCESS && waitResult != VK_TIMEOUT) {
            LOG_ERROR("vkWaitForFences failed before dispatch: %d", waitResult);
            return JNI_FALSE;
        }
        VkResult resetResult = vkResetFences(g_device, 1, &g_dispatchFence);
        if (resetResult != VK_SUCCESS) {
            LOG_ERROR("vkResetFences failed before dispatch: %d", resetResult);
            return JNI_FALSE;
        }
    }
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    // Begin command buffer
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    VkResult result = vkBeginCommandBuffer(g_commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer failed: %d", result);
        return JNI_FALSE;
    }
    
    // Wait on semaphore if provided (for GL-VK sync)
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSemaphore waitSemaphore = reinterpret_cast<VkSemaphore>(waitSem);
    
    // Transition images to correct layout for FSR
    if (colorTex != 0) {
        VkImageMemoryBarrier colorBarrier = {};
        colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        colorBarrier.srcAccessMask = 0;
        colorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        colorBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        colorBarrier.image = reinterpret_cast<VkImage>(colorTex);
        colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        colorBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        colorBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &colorBarrier);
    }
    
    // Transition output
    if (outputTex != 0) {
        VkImageMemoryBarrier outBarrier = {};
        outBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        outBarrier.srcAccessMask = 0;
        outBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        outBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        outBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        outBarrier.image = reinterpret_cast<VkImage>(outputTex);
        outBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        outBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        outBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &outBarrier);
    }
    
    // Build FSR3 dispatch params
    FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
    dispatchDesc.commandList = ffxGetCommandListVK(g_commandBuffer);
    dispatchDesc.color.resource = reinterpret_cast<void*>(colorTex);
    dispatchDesc.depth.resource = reinterpret_cast<void*>(depthTex);
    dispatchDesc.motionVectors.resource = nullptr;  // Use jitter cancellation
    dispatchDesc.upscaleOutput.resource = reinterpret_cast<void*>(outputTex != 0 ? outputTex : colorTex);
    
    dispatchDesc.renderSize.width = 0;
    dispatchDesc.renderSize.height = 0;
    
    int32_t phaseCount = ffxFsr3GetJitterPhaseCount(width, displayW);
    if (phaseCount <= 0) phaseCount = 16;
    
    float jitterX = 0.0f, jitterY = 0.0f;
    ffxFsr3GetJitterOffset(&jitterX, &jitterY, g_fsr3FrameIndex % phaseCount, phaseCount);
    
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = 1.0f;
    dispatchDesc.motionVectorScale.y = 1.0f;
    dispatchDesc.enableSharpening = (g_fsr3Sharpness > 0.0f);
    dispatchDesc.sharpness = g_fsr3Sharpness;
    dispatchDesc.frameTimeDelta = 16.67f;
    dispatchDesc.reset = (g_fsr3FrameIndex == 0);
    
    // Dispatch FSR3
    FfxErrorCode dispatchResult = ffxFsr3ContextDispatchUpscale(&g_fsr3Context, &dispatchDesc);

    // End command buffer (must always be called after Begin, even on error)
    VkResult endResult = vkEndCommandBuffer(g_commandBuffer);
    if (endResult != VK_SUCCESS) {
        LOG_ERROR("dispatchFSRWithSync: vkEndCommandBuffer failed: %d", endResult);
        return JNI_FALSE;
    }
    if (dispatchResult != FFX_OK) {
        LOG_ERROR("dispatchFSRWithSync: ffxFsr3ContextDispatchUpscale failed: %d", dispatchResult);
        return JNI_FALSE;
    }

    // Build submit info with wait and signal semaphores
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    
    if (waitSem != 0) {
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &waitSemaphore;
        submitInfo.pWaitDstStageMask = &waitStage;
    } else {
        submitInfo.waitSemaphoreCount = 0;
    }
    
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &g_commandBuffer;
    
    if (signalSem != 0) {
        VkSemaphore signalSemaphore = reinterpret_cast<VkSemaphore>(signalSem);
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &signalSemaphore;
    } else {
        submitInfo.signalSemaphoreCount = 0;
    }
    
    // Use fence for completion tracking
    VkFence fenceToUse = (g_dispatchFence != VK_NULL_HANDLE) ? g_dispatchFence : VK_NULL_HANDLE;
    result = vkQueueSubmit(g_queue, 1, &submitInfo, fenceToUse);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkQueueSubmit failed: %d", result);
        return JNI_FALSE;
    }
    
    g_fsr3FrameIndex++;
    LOG_DEBUG("FSR dispatch with sync complete");
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3ZeroCopy(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex,
    jlong outputTex, jfloat jitterX, jfloat jitterY, jfloat sharpness,
    jfloat deltaTime, jboolean reset) {
    
    LOG_DEBUG("dispatchFSR3ZeroCopy: color=%llu, output=%llu, jitter=(%.3f,%.3f), sharpness=%.2f",
              (unsigned long long)colorTex, (unsigned long long)outputTex, 
              jitterX, jitterY, sharpness);
    
    if (!g_fsr3ContextInitialized) {
        LOG_ERROR("FSR3 context not initialized");
        return JNI_FALSE;
    }
    
    if (!ensureCommandBuffer()) {
        LOG_ERROR("Failed to get command buffer");
        return JNI_FALSE;
    }
    
    // Wait for previous frame
    if (g_dispatchFence != VK_NULL_HANDLE) {
        VkResult waitResult = vkWaitForFences(g_device, 1, &g_dispatchFence, VK_TRUE, 1000000000ULL);
        if (waitResult != VK_SUCCESS && waitResult != VK_TIMEOUT) {
            LOG_ERROR("dispatchFSR3ZeroCopy: vkWaitForFences failed: %d", waitResult);
            return JNI_FALSE;
        }
        VkResult resetResult = vkResetFences(g_device, 1, &g_dispatchFence);
        if (resetResult != VK_SUCCESS) {
            LOG_ERROR("dispatchFSR3ZeroCopy: vkResetFences failed: %d", resetResult);
            return JNI_FALSE;
        }
    }
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    VkResult result = vkBeginCommandBuffer(g_commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer failed: %d", result);
        return JNI_FALSE;
    }
    
    // Image layout transitions
    if (colorTex != 0) {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.image = reinterpret_cast<VkImage>(colorTex);
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        barrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &barrier);
    }
    
    FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
    dispatchDesc.commandList = ffxGetCommandListVK(g_commandBuffer);
    dispatchDesc.color.resource = reinterpret_cast<void*>(colorTex);
    dispatchDesc.depth.resource = reinterpret_cast<void*>(depthTex);
    dispatchDesc.motionVectors.resource = reinterpret_cast<void*>(motionTex);
    dispatchDesc.upscaleOutput.resource = reinterpret_cast<void*>(outputTex);
    
    dispatchDesc.renderSize.width = 0;
    dispatchDesc.renderSize.height = 0;
    
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = 1.0f;
    dispatchDesc.motionVectorScale.y = 1.0f;
    dispatchDesc.enableSharpening = (sharpness > 0.0f);
    dispatchDesc.sharpness = sharpness;
    dispatchDesc.frameTimeDelta = deltaTime;
    dispatchDesc.reset = (reset == JNI_TRUE);

    FfxErrorCode dispatchResult = ffxFsr3ContextDispatchUpscale(&g_fsr3Context, &dispatchDesc);

    VkResult endResult = vkEndCommandBuffer(g_commandBuffer);
    if (endResult != VK_SUCCESS) {
        LOG_ERROR("dispatchFSR3ZeroCopy: vkEndCommandBuffer failed: %d", endResult);
        return JNI_FALSE;
    }
    if (dispatchResult != FFX_OK) {
        LOG_ERROR("dispatchFSR3ZeroCopy: ffxFsr3ContextDispatchUpscale failed: %d", dispatchResult);
        return JNI_FALSE;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &g_commandBuffer;

    VkFence fenceToUse = (g_dispatchFence != VK_NULL_HANDLE) ? g_dispatchFence : VK_NULL_HANDLE;
    result = vkQueueSubmit(g_queue, 1, &submitInfo, fenceToUse);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkQueueSubmit failed: %d", result);
        return JNI_FALSE;
    }
    
    LOG_DEBUG("FSR3 ZeroCopy dispatch complete");
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3ZeroCopyWithSemaphores(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex,
    jlong renderCompleteSem, jlong fsrCompleteSem, jfloat jitterX, jfloat jitterY,
    jfloat sharpness, jfloat deltaTime) {
    
    LOG_DEBUG("dispatchFSR3ZeroCopyWithSemaphores: color=%llu, output=%llu",
              (unsigned long long)colorTex, (unsigned long long)outputTex);
    
    if (!ensureCommandBuffer()) {
        LOG_ERROR("Failed to get command buffer");
        return JNI_FALSE;
    }
    
    if (g_dispatchFence != VK_NULL_HANDLE) {
        VkResult waitResult = vkWaitForFences(g_device, 1, &g_dispatchFence, VK_TRUE, 1000000000ULL);
        if (waitResult != VK_SUCCESS && waitResult != VK_TIMEOUT) {
            LOG_ERROR("vkWaitForFences failed before dispatch: %d", waitResult);
            return JNI_FALSE;
        }
        VkResult resetResult = vkResetFences(g_device, 1, &g_dispatchFence);
        if (resetResult != VK_SUCCESS) {
            LOG_ERROR("vkResetFences failed before dispatch: %d", resetResult);
            return JNI_FALSE;
        }
    }
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    VkResult result = vkBeginCommandBuffer(g_commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer failed: %d", result);
        return JNI_FALSE;
    }
    
    if (colorTex != 0) {
        VkImageMemoryBarrier colorBarrier = {};
        colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        colorBarrier.srcAccessMask = 0;
        colorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        colorBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        colorBarrier.image = reinterpret_cast<VkImage>(colorTex);
        colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        colorBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        colorBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &colorBarrier);
    }
    
    if (motionTex != 0) {
        VkImageMemoryBarrier mvBarrier = {};
        mvBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        mvBarrier.srcAccessMask = 0;
        mvBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        mvBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        mvBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        mvBarrier.image = reinterpret_cast<VkImage>(motionTex);
        mvBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        mvBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        mvBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &mvBarrier);
    }
    
    if (outputTex != 0) {
        VkImageMemoryBarrier outBarrier = {};
        outBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        outBarrier.srcAccessMask = 0;
        outBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        outBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        outBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        outBarrier.image = reinterpret_cast<VkImage>(outputTex);
        outBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        outBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        outBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        vkCmdPipelineBarrier(g_commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &outBarrier);
    }
    
    if (g_fsr3ContextInitialized) {
        FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
        dispatchDesc.commandList = ffxGetCommandListVK(g_commandBuffer);
        dispatchDesc.color.resource = reinterpret_cast<void*>(colorTex);
        dispatchDesc.depth.resource = reinterpret_cast<void*>(depthTex);
        dispatchDesc.motionVectors.resource = reinterpret_cast<void*>(motionTex);
        dispatchDesc.upscaleOutput.resource = reinterpret_cast<void*>(outputTex);
        dispatchDesc.jitterOffset.x = jitterX;
        dispatchDesc.jitterOffset.y = jitterY;
        dispatchDesc.motionVectorScale.x = 1.0f;
        dispatchDesc.motionVectorScale.y = 1.0f;
        dispatchDesc.enableSharpening = (sharpness > 0.0f);
        dispatchDesc.sharpness = sharpness;
        dispatchDesc.frameTimeDelta = deltaTime;
        dispatchDesc.reset = false;

        FfxErrorCode dispatchResult = ffxFsr3ContextDispatchUpscale(&g_fsr3Context, &dispatchDesc);
        if (dispatchResult != FFX_OK) {
            LOG_ERROR("dispatchFSR3ZeroCopyWithSemaphores: ffxFsr3ContextDispatchUpscale failed: %d", dispatchResult);
            VkResult endResult = vkEndCommandBuffer(g_commandBuffer);
            if (endResult != VK_SUCCESS) {
                LOG_ERROR("dispatchFSR3ZeroCopyWithSemaphores: vkEndCommandBuffer failed: %d", endResult);
            }
            return JNI_FALSE;
        }
    }

    VkResult endResult = vkEndCommandBuffer(g_commandBuffer);
    if (endResult != VK_SUCCESS) {
        LOG_ERROR("dispatchFSR3ZeroCopyWithSemaphores: vkEndCommandBuffer failed: %d", endResult);
        return JNI_FALSE;
    }
    
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    
    if (renderCompleteSem != 0) {
        VkSemaphore sem = reinterpret_cast<VkSemaphore>(renderCompleteSem);
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &sem;
        submitInfo.pWaitDstStageMask = &waitStage;
    } else {
        submitInfo.waitSemaphoreCount = 0;
    }
    
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &g_commandBuffer;
    
    if (fsrCompleteSem != 0) {
        VkSemaphore sem = reinterpret_cast<VkSemaphore>(fsrCompleteSem);
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &sem;
    } else {
        submitInfo.signalSemaphoreCount = 0;
    }
    
    VkFence fenceToUse = (g_dispatchFence != VK_NULL_HANDLE) ? g_dispatchFence : VK_NULL_HANDLE;
    result = vkQueueSubmit(g_queue, 1, &submitInfo, fenceToUse);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkQueueSubmit failed: %d", result);
        return JNI_FALSE;
    }
    
    LOG_DEBUG("FSR3 ZeroCopy dispatch with semaphores complete");
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3ZeroCopyWithSemaphoresEx(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex,
    jfloat jitterX, jfloat jitterY, jfloat sharpness, jfloat deltaTime, jboolean reset,
    jlong renderCompleteSem, jlong fsrCompleteSem) {
    
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3ZeroCopyWithSemaphores(
        env, clazz, colorTex, depthTex, motionTex, outputTex,
        renderCompleteSem, fsrCompleteSem, jitterX, jitterY, sharpness, deltaTime);
}

// ============================================================
// Context Update Methods
// ============================================================

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_updateFSR3Context(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint frameIndex, jfloat jitterX, jfloat jitterY) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_fsr3FrameIndex = frameIndex;
    LOG_DEBUG("updateFSR3Context: frame=%d, jitter=(%.4f, %.4f)", 
              frameIndex, jitterX, jitterY);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_updateFSR3ContextDimensions(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint renderWidth, jint renderHeight,
    jint displayWidth, jint displayHeight) {
    
    LOG_DEBUG("updateFSR3ContextDimensions: %dx%d -> %dx%d",
              renderWidth, renderHeight, displayWidth, displayHeight);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_getJitterOffset(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint frameIndex, jfloatArray outXY) {
    
    if (outXY == nullptr) {
        return JNI_FALSE;
    }
    
    int32_t phaseCount = ffxFsr3GetJitterPhaseCount(0, 0);
    if (phaseCount <= 0) phaseCount = 16;
    
    float jitterX = 0.0f, jitterY = 0.0f;
    FfxErrorCode result = ffxFsr3GetJitterOffset(&jitterX, &jitterY, frameIndex % phaseCount, phaseCount);
    
    if (result == FFX_OK) {
        float xy[2] = {jitterX, jitterY};
        env->SetFloatArrayRegion(outXY, 0, 2, xy);
        return JNI_TRUE;
    }
    
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setSharpness(
    JNIEnv* env, jclass clazz, jfloat sharpness) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_fsr3Sharpness = sharpness;
    LOG_DEBUG("Sharpness set to %.2f", sharpness);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setSharpness(
    JNIEnv* env, jclass clazz, jlong contextHandle, jfloat sharpness) {
    Java_com_framegeneration_fsr3_FSR3Native_setSharpness(env, clazz, sharpness);
}

JNIEXPORT jfloat JNICALL Java_com_framegeneration_fsr3_FSR3Native_getSharpness(
    JNIEnv* env, jclass clazz, jlong contextHandle) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    return g_fsr3Sharpness;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_resetHistory(
    JNIEnv* env, jclass clazz) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_fsr3FrameIndex = 0;
    LOG_INFO("FSR3 history reset");
}

// ============================================================
// Version and Support Checks
// ============================================================

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVersion(
    JNIEnv* env, jclass clazz) {
    return env->NewStringUTF("3.0.4-FSR3");
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getCurrentFSRVersion(
    JNIEnv* env, jclass clazz) {
    return 3;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFSR4Supported(
    JNIEnv* env, jclass clazz) {
    return fsr4::FSR4Factory::checkHardwareSupport() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFrameGenerationSupported(
    JNIEnv* env, jclass clazz) {
    return g_fsr3ContextInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isUpscaleSupported(
    JNIEnv* env, jclass clazz) {
    return g_fsr3ContextInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isInitialized(
    JNIEnv* env, jclass clazz) {
    return g_vulkanInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isNativeLibraryLoaded(
    JNIEnv* env, jclass clazz) {
    return JNI_TRUE;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getBackendName(
    JNIEnv* env, jclass clazz) {
    return env->NewStringUTF("Vulkan-FSR3-ZeroCopy");
}

JNIEXPORT jbooleanArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getSupportedFSRVersions(
    JNIEnv* env, jclass clazz) {
    
    jbooleanArray result = env->NewBooleanArray(4);
    if (result == nullptr) {
        return nullptr;
    }
    
    jboolean versions[4] = {
        JNI_TRUE,   // FSR1
        JNI_TRUE,   // FSR2
        g_fsr3ContextInitialized ? JNI_TRUE : JNI_FALSE,  // FSR3
        fsr4::FSR4Factory::checkHardwareSupport() ? JNI_TRUE : JNI_FALSE  // FSR4
    };
    
    env->SetBooleanArrayRegion(result, 0, 4, versions);
    return result;
}

// ============================================================
// Additional Required Methods
// ============================================================

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setHDRMode(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_hdrMode = (enabled == JNI_TRUE);
    LOG_INFO("HDR mode: %s", g_hdrMode ? "enabled" : "disabled");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isHDRMode(
    JNIEnv* env, jclass clazz) {
    return g_hdrMode ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setRenderScale(
    JNIEnv* env, jclass clazz, jfloat scale) {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    g_renderScale = scale;
    LOG_INFO("Render scale set to %.2f", scale);
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getLastError(
    JNIEnv* env, jclass clazz) {
    return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFallbackReason(
    JNIEnv* env, jclass clazz) {
    if (g_fsr3ContextInitialized) {
        return env->NewStringUTF("");
    }
    return env->NewStringUTF("FSR3 context not initialized");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFallbackActive(
    JNIEnv* env, jclass clazz) {
    return (!g_fsr3ContextInitialized) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getStats(
    JNIEnv* env, jclass clazz, jlong contextHandle) {
    jfloatArray stats = env->NewFloatArray(8);
    if (stats == nullptr) return nullptr;
    float values[8] = {0.0f};
    env->SetFloatArrayRegion(stats, 0, 8, values);
    return stats;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getStats__(
    JNIEnv* env, jclass clazz) {
    return Java_com_framegeneration_fsr3_FSR3Native_getStats(env, clazz, 0);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_initialize(
    JNIEnv* env, jclass clazz, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean enableFrameGen, jboolean enableDebug) {
    
    LOG_INFO("initialize: %dx%d -> %dx%d, frameGen=%d, debug=%d",
             renderWidth, renderHeight, displayWidth, displayHeight,
             enableFrameGen, enableDebug);
    
    if (enableDebug) {
        g_debugMode = true;
    }
    
    return reinterpret_cast<jlong>(&g_fsr3Context);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getWindowHandle(
    JNIEnv* env, jclass clazz) {
#ifdef _WIN32
    return reinterpret_cast<jlong>(GetForegroundWindow());
#else
    return 0;
#endif
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setPresentMode(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    LOG_DEBUG("Present mode: %s", enabled ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroySwapChain(
    JNIEnv* env, jclass clazz) {
    LOG_DEBUG("SwapChain destroyed");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_waitForGPUIdle(
    JNIEnv* env, jclass clazz) {
    if (g_device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(g_device);
        LOG_DEBUG("GPU idle wait complete");
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setVulkanSyncDevice(
    JNIEnv* env, jclass clazz, jlong vkDevice, jlong vkQueue) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    g_device = reinterpret_cast<VkDevice>(vkDevice);
    g_queue = reinterpret_cast<VkQueue>(vkQueue);
    g_vulkanInitialized = (g_device != VK_NULL_HANDLE && g_queue != VK_NULL_HANDLE);
    
    LOG_INFO("Vulkan sync device set: device=%p, queue=%p",
             (void*)vkDevice, (void*)vkQueue);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getCurrentCommandBuffer(
    JNIEnv* env, jclass clazz) {
    return reinterpret_cast<jlong>(g_commandBuffer);
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_computeJitterOffset(
    JNIEnv* env, jclass clazz) {
    
    jfloatArray result = env->NewFloatArray(2);
    if (result == nullptr) return nullptr;
    
    int32_t phaseCount = ffxFsr3GetJitterPhaseCount(0, 0);
    if (phaseCount <= 0) phaseCount = 16;
    
    float jitterX = 0.0f, jitterY = 0.0f;
    ffxFsr3GetJitterOffset(&jitterX, &jitterY, g_fsr3FrameIndex % phaseCount, phaseCount);
    
    float values[2] = {jitterX, jitterY};
    env->SetFloatArrayRegion(result, 0, 2, values);
    return result;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setMVPMatrices(
    JNIEnv* env, jclass clazz, jobject viewMatrix, jobject projMatrix) {
    LOG_DEBUG("MVP matrices set");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setPreviousMVPMatrices(
    JNIEnv* env, jclass clazz, jobject viewMatrix, jobject projMatrix) {
    LOG_DEBUG("Previous MVP matrices set");
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getCurrentViewMatrix(
    JNIEnv* env, jclass clazz) {
    jfloatArray result = env->NewFloatArray(16);
    if (result == nullptr) return nullptr;
    float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    env->SetFloatArrayRegion(result, 0, 16, identity);
    return result;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getCurrentProjectionMatrix(
    JNIEnv* env, jclass clazz) {
    jfloatArray result = env->NewFloatArray(16);
    if (result == nullptr) return nullptr;
    float zeros[16] = {0};
    env->SetFloatArrayRegion(result, 0, 16, zeros);
    return result;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getPreviousViewMatrix(
    JNIEnv* env, jclass clazz) {
    return Java_com_framegeneration_fsr3_FSR3Native_getCurrentViewMatrix(env, clazz);
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getPreviousProjectionMatrix(
    JNIEnv* env, jclass clazz) {
    return Java_com_framegeneration_fsr3_FSR3Native_getCurrentProjectionMatrix(env, clazz);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchUpscale(
    JNIEnv* env, jclass clazz, jint colorTexture, jint depthTexture, jint motionTexture,
    jint outputTexture, jfloat jitterX, jfloat jitterY, jint frameId) {
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
        env, clazz, 0, colorTexture, depthTexture, motionTexture, outputTexture);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3Upscale(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex) {
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
        env, clazz, 0, colorTex, depthTex, motionTex, outputTex);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3UpscaleComplete(
    JNIEnv* env, jclass clazz) {
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3UpscaleWithParams(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight) {
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
        env, clazz, 0, colorTexture, 0, 0, outputTexture);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3UpscaleCompleteWithMatrices(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong depthTexture, jlong motionTexture,
    jlong outputTexture, jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight,
    jfloat jitterX, jfloat jitterY, jfloatArray currentView, jfloatArray currentProj,
    jfloatArray previousView, jfloatArray previousProj) {
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
        env, clazz, 0, colorTexture, depthTexture, motionTexture, outputTexture);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_upscale(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex,
    jlong outputTex, jfloat jitterX, jfloat jitterY, jfloat sharpness) {
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
        env, clazz, 0, colorTex, depthTex, motionTex, outputTex);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_generateFrame(
    JNIEnv* env, jclass clazz, jlong currFrame, jlong prevFrame, jlong depthFrame) {
    LOG_DEBUG("Generate frame called");
    return g_fsr3ContextInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setInterpolationRatio(
    JNIEnv* env, jclass clazz, jint ratio) {
    LOG_INFO("Interpolation ratio set: %d", ratio);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFrameGeneration(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    LOG_INFO("Frame generation: %s", enabled ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFrameGenerationEnabled(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    Java_com_framegeneration_fsr3_FSR3Native_setFrameGeneration(env, clazz, enabled);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFrameGeneration(
    JNIEnv* env, jclass clazz, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight) {
    LOG_INFO("Frame generation initialized: %dx%d -> %dx%d",
             renderWidth, renderHeight, displayWidth, displayHeight);
    return g_fsr3ContextInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFrameGenerationSimple(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    LOG_INFO("Frame generation simple initialized: %dx%d", width, height);
    return g_fsr3ContextInitialized ? 1 : 0;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFrameGeneration(
    JNIEnv* env, jclass clazz) {
    LOG_DEBUG("Frame generation cleaned up");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_shutdownFSR3(
    JNIEnv* env, jclass clazz, jlong contextHandle) {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    if (g_fsr3ContextInitialized) {
        ffxFsr3ContextDestroy(&g_fsr3Context);
        g_fsr3ContextInitialized = false;
        LOG_INFO("FSR3 shutdown complete");
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setResolution(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint renderWidth, jint renderHeight,
    jint displayWidth, jint displayHeight) {
    LOG_INFO("Resolution set: %dx%d -> %dx%d",
             renderWidth, renderHeight, displayWidth, displayHeight);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeDebugVisualization(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    LOG_WARN("initializeDebugVisualization: not implemented");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupDebugVisualization(
    JNIEnv* env, jclass clazz) {
    LOG_DEBUG("Debug visualization cleanup called");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeDepthBufferSystem(
    JNIEnv* env, jclass clazz, jint width, jint height, jboolean useReverseZ) {
    LOG_WARN("initializeDepthBufferSystem: not implemented");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setDepthPlanes(
    JNIEnv* env, jclass clazz, jfloat near, jfloat far) {
    LOG_DEBUG("Depth planes: near=%.2f, far=%.2f", near, far);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setDepthConfigurationNative(
    JNIEnv* env, jclass clazz, jboolean depthInverted, jboolean depthInfinite,
    jfloat nearPlane, jfloat farPlane) {
    LOG_DEBUG("Depth config: inverted=%s, infinite=%s, near=%.2f, far=%.2f",
              depthInverted ? "true" : "false", depthInfinite ? "true" : "false",
              nearPlane, farPlane);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeReactiveMaskSystem(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    LOG_WARN("initializeReactiveMaskSystem: not implemented");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setReactiveMaskThresholds(
    JNIEnv* env, jclass clazz, jfloat high, jfloat low) {
    LOG_DEBUG("Reactive mask thresholds: high=%.2f, low=%.2f", high, low);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_clearReactiveMask(
    JNIEnv* env, jclass clazz) {
    LOG_DEBUG("Reactive mask cleared");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_generateMotionVectors(
    JNIEnv* env, jclass clazz, jint width, jint height, jfloatArray vertices,
    jint vertexCount, jlongArray outTexture) {
    LOG_WARN("generateMotionVectors: not implemented");
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeUIComposite(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    LOG_WARN("initializeUIComposite: not implemented");
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_compositeUI(
    JNIEnv* env, jclass clazz, jlong sceneImage, jlong outputImage, jint width, jint height) {
    LOG_WARN("compositeUI: not implemented");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setUIOpacity(
    JNIEnv* env, jclass clazz, jfloat opacity) {
    LOG_DEBUG("UI opacity set: %.2f", opacity);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setUseAlphaBlend(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    LOG_DEBUG("Alpha blend enabled: %s", enabled ? "true" : "false");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_clearUIBuffer(
    JNIEnv* env, jclass clazz) {
    LOG_DEBUG("UI buffer cleared");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupUIComposite(
    JNIEnv* env, jclass clazz) {
    LOG_DEBUG("UI composite cleanup called");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeSwapChain(
    JNIEnv* env, jclass clazz, jlong windowHandle, jint width, jint height, jboolean vsync) {
    LOG_WARN("initializeSwapChain: not implemented (hwnd=%llx, %dx%d)",
             (unsigned long long)windowHandle, width, height);
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_recreateSwapChain(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    LOG_DEBUG("SwapChain recreate requested: %dx%d", width, height);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_recreateSwapChainWithResult(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    LOG_WARN("recreateSwapChainWithResult: not implemented");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_presentGLTextureToScreen(
    JNIEnv* env, jclass clazz, jint glTexture, jint width, jint height) {
    LOG_DEBUG("Present GL texture to screen: tex=%d, %dx%d", glTexture, width, height);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_presentGLTextureToScreenWithResult(
    JNIEnv* env, jclass clazz, jint glTexture, jint width, jint height) {
    LOG_WARN("presentGLTextureToScreenWithResult: not implemented");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_registerGLMemoryObject(
    JNIEnv* env, jclass clazz, jint glMemoryObject) {
    LOG_DEBUG("Registered GL memory object: %d", glMemoryObject);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_registerGLSemaphore(
    JNIEnv* env, jclass clazz, jint glSemaphore) {
    LOG_DEBUG("Registered GL semaphore: %d", glSemaphore);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_importSemaphoreWin32Handle(
    JNIEnv* env, jclass clazz, jint glSemaphore, jlong win32Handle) {
    LOG_WARN("importSemaphoreWin32Handle: not implemented (gl=%d, handle=%llx)",
             glSemaphore, (unsigned long long)win32Handle);
    return JNI_FALSE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createGLFence(
    JNIEnv* env, jclass clazz, jboolean signaled) {
    if (g_device == VK_NULL_HANDLE) {
        return 0;
    }
    
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = (signaled == JNI_TRUE) ? VK_FENCE_CREATE_SIGNALED_BIT : 0;
    
    VkFence fence;
    VkResult result = vkCreateFence(g_device, &fenceInfo, nullptr, &fence);
    if (result != VK_SUCCESS) {
        return 0;
    }
    
    return reinterpret_cast<jlong>(fence);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyGLFence(
    JNIEnv* env, jclass clazz, jlong fenceHandle) {
    if (g_device != VK_NULL_HANDLE && fenceHandle != 0) {
        VkFence fence = reinterpret_cast<VkFence>(fenceHandle);
        vkDestroyFence(g_device, fence, nullptr);
    }
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_waitForGLFence(
    JNIEnv* env, jclass clazz, jlong fenceHandle, jlong timeoutNanos) {
    if (g_device == VK_NULL_HANDLE || fenceHandle == 0) {
        return JNI_FALSE;
    }
    
    VkFence fence = reinterpret_cast<VkFence>(fenceHandle);
    VkResult result = vkWaitForFences(g_device, 1, &fence, VK_TRUE, static_cast<uint64_t>(timeoutNanos));
    return (result == VK_SUCCESS || result == VK_TIMEOUT) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createVulkanSharedImage(
    JNIEnv* env, jclass clazz, jint width, jint height, jint format, jint usage) {
    
    if (g_device == VK_NULL_HANDLE) {
        return 0;
    }
    
    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = static_cast<VkFormat>(format);
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = static_cast<VkImageUsageFlags>(usage);
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.pNext = &externalInfo;
    
    VkImage image;
    VkResult result = vkCreateImage(g_device, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        return 0;
    }
    
    return reinterpret_cast<jlong>(image);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyVulkanSharedImage(
    JNIEnv* env, jclass clazz, jlong image) {
    if (g_device == VK_NULL_HANDLE || image == 0) {
        return;
    }

    VkImage vkImage = reinterpret_cast<VkImage>(image);

    auto it = g_importedImageMemory.find(vkImage);
    if (it != g_importedImageMemory.end()) {
        vkFreeMemory(g_device, it->second, nullptr);
        g_importedImageMemory.erase(it);
        LOG_INFO("destroyVulkanSharedImage: Freed imported memory for image %p", (void*)vkImage);
    }

    vkDestroyImage(g_device, vkImage, nullptr);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanSharedImageHandle(
    JNIEnv* env, jclass clazz, jlong vkImageId) {
    return vkImageId;
}

JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanSharedImageSize(
    JNIEnv* env, jclass clazz, jlong vkImageId) {
    jlongArray result = env->NewLongArray(2);
    if (result == nullptr) return nullptr;
    jlong size[2] = {0, 0};
    env->SetLongArrayRegion(result, 0, 2, size);
    return result;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanImageHandle(
    JNIEnv* env, jclass clazz, jlong image) {
    return image;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isVulkanGLSharingSupported(
    JNIEnv* env, jclass clazz) {
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFSR4(
    JNIEnv* env, jclass clazz, jint width, jint height, jboolean useVulkan) {
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFSR4(
    JNIEnv* env, jclass clazz) {
    LOG_DEBUG("FSR4 cleanup called");
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR4Pipeline(
    JNIEnv* env, jclass clazz, jlong pipeline, jlong colorTex, jlong outputTex) {
    return 0;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_executeFSR4AIUpscale(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight) {
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFSR4System(
    JNIEnv* env, jclass clazz) {
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFSR4Available(
    JNIEnv* env, jclass clazz) {
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFP8Supported(
    JNIEnv* env, jclass clazz) {
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupDepthBufferSystem(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFSR2HistorySystem(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    LOG_WARN("initializeFSR2HistorySystem: not implemented");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFSR2HistorySystem(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupReactiveMaskSystem(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setAutoDetectTransparency(
    JNIEnv* env, jclass clazz, jboolean enabled) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSR3Debug(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    g_debugMode = (enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setDebugMode(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    Java_com_framegeneration_fsr3_FSR3Native_setFSR3Debug(env, clazz, enabled);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSRVersion(
    JNIEnv* env, jclass clazz, jint version) {
    LOG_INFO("FSR version set: %d", version);
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getNativeBuildInfo(
    JNIEnv* env, jclass clazz) {
    return env->NewStringUTF("FSR3-Native 3.0.4 (Vulkan Zero-Copy)");
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getPerformanceStats(
    JNIEnv* env, jclass clazz) {
    return env->NewStringUTF("{\"fps\":0,\"frameTime\":0}");
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getLastLoadedPath(
    JNIEnv* env, jclass clazz) {
    return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFSR3Version(
    JNIEnv* env, jclass clazz) {
    return Java_com_framegeneration_fsr3_FSR3Native_getVersion(env, clazz);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupVulkanBackend(
    JNIEnv* env, jclass clazz, jlong device) {
    Java_com_framegeneration_fsr3_FSR3Native_nativeVulkanShutdown(env, clazz);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFSR3Native(
    JNIEnv* env, jclass clazz) {
    Java_com_framegeneration_fsr3_FSR3Native_shutdown(env, clazz);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isVulkanBackendInitialized(
    JNIEnv* env, jclass clazz) {
    return g_vulkanInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeOfficialFrameGeneration(
    JNIEnv* env, jclass clazz, jlong vkDevice, jlong vkPhysicalDevice, jlong vkQueue,
    jint flags, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean enableFrameGen, jboolean depthInverted, jboolean enableDebug, jboolean useOptimizedPath) {
    
    std::lock_guard<std::mutex> lock(g_stateMutex);
    
    g_device = reinterpret_cast<VkDevice>(vkDevice);
    g_physicalDevice = reinterpret_cast<VkPhysicalDevice>(vkPhysicalDevice);
    g_queue = reinterpret_cast<VkQueue>(vkQueue);
    g_vulkanInitialized = true;
    
    LOG_INFO("Official frame generation initialized");
    
    return g_fsr3ContextInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupOfficialFrameGeneration(
    JNIEnv* env, jclass clazz) {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    if (g_fsr3ContextInitialized) {
        ffxFsr3ContextDestroy(&g_fsr3Context);
        g_fsr3ContextInitialized = false;
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_storeFrameToHistory(
    JNIEnv* env, jclass clazz, jlong frameImage, jint width, jint height) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setMotionVectorVisualization(
    JNIEnv* env, jclass clazz, jboolean enabled) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setDepthVisualization(
    JNIEnv* env, jclass clazz, jboolean enabled) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setReactiveMaskVisualization(
    JNIEnv* env, jclass clazz, jboolean enabled) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setPerformanceOverlay(
    JNIEnv* env, jclass clazz, jboolean enabled) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_beginFrameTiming(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_endFrameTiming(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_beginFSR3Timing(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_endFSR3Timing(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_beginFrameGenTiming(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_endFrameGenTiming(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_beginUITiming(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_endUITiming(
    JNIEnv* env, jclass clazz) {
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFrameGenStats(
    JNIEnv* env, jclass clazz) {
    jfloatArray stats = env->NewFloatArray(4);
    if (stats == nullptr) return nullptr;
    float values[4] = {0.0f};
    env->SetFloatArrayRegion(stats, 0, 4, values);
    return stats;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_blendFSR4Outputs(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong outputTexture, jfloat blendFactor) {
    return 0;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_blendFSR4OutputsBoolean(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong outputTexture, jfloat blendFactor) {
    return JNI_FALSE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createLightweightNNPipeline(
    JNIEnv* env, jclass clazz, jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight) {
    return 0;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchLightweightNN(
    JNIEnv* env, jclass clazz, jlong pipeline, jlong colorTexture, jlong outputTexture) {
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyLightweightNNPipeline(
    JNIEnv* env, jclass clazz, jlong pipeline) {
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_executeFSR4AIUpscaleWithPipeline(
    JNIEnv* env, jclass clazz, jlong pipeline, jlong colorTexture,
    jint width, jint height, jint format, jint mode) {
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_checkDeviceExtensionSupport(
    JNIEnv* env, jclass clazz, jstring extensionName) {
    
    if (g_physicalDevice == VK_NULL_HANDLE) {
        return JNI_FALSE;
    }
    
    uint32_t extensionCount = 0;
    vkEnumerateDeviceExtensionProperties(g_physicalDevice, nullptr, &extensionCount, nullptr);
    
    if (extensionCount == 0 || extensionName == nullptr) {
        return JNI_FALSE;
    }
    
    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(g_physicalDevice, nullptr, &extensionCount, extensions.data());
    
    const char* name = env->GetStringUTFChars(extensionName, nullptr);
    if (name == nullptr) return JNI_FALSE;
    
    bool supported = false;
    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, name) == 0) {
            supported = true;
            break;
        }
    }
    
    env->ReleaseStringUTFChars(extensionName, name);
    return supported ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFeatureSupported(
    JNIEnv* env, jclass clazz, jstring feature) {
    
    if (feature == nullptr) return JNI_FALSE;
    
    const char* featureStr = env->GetStringUTFChars(feature, nullptr);
    if (featureStr == nullptr) return JNI_FALSE;
    
    bool supported = false;
    if (strcmp(featureStr, "FSR3") == 0 || strcmp(featureStr, "upscaling") == 0) {
        supported = true;
    } else if (strcmp(featureStr, "FrameGeneration") == 0) {
        supported = g_fsr3ContextInitialized;
    }
    
    env->ReleaseStringUTFChars(feature, featureStr);
    return supported ? JNI_TRUE : JNI_FALSE;
}

}  // extern "C"
