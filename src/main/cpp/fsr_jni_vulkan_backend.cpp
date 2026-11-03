// Extracted from fsr_jni_impl.cpp (lines 1217-1296, 4949-5019)
// Vulkan backend lifecycle: initialize + cleanup
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"  // For HistoryBufferPool, UICompositeResources, FencePool
#include "vulkan_backend_factory.h"  // For framegen::vulkan::VulkanBackendFactory
#include "command_buffer_pool.h"       // For framegen::vulkan::CommandBufferPoolManager

// ============================================================================
// Vulkan backend initialization JNI function (~80 lines)
// ============================================================================

JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeVulkanBackendAlt__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);

    LOGI("=== Re-initializing with VulkanBackendFactory ===");
    framegen::vulkan::VulkanConfig config = {};
    config.applicationName = "Minecraft FSR3";
    config.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    config.enableValidationLayers = g_debugModeEnabled.load();

    auto result = framegen::vulkan::VulkanBackendFactory::Create(config);

    if (!result.IsSuccess()) {
        LOGE("Vulkan initialization failed: %s", result.errorMessage.c_str());

        // Return all zeros
        jlong handles[4] = {0, 0, 0, 0};
        jlongArray resultArray = env->NewLongArray(4);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
        env->SetLongArrayRegion(resultArray, 0, 4, handles);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
        return resultArray;
    }

    // Save result to global variables
    SetVkInstance(result.instance);
    SetVkPhysicalDevice(result.physicalDevice);
    SetVkDevice(result.device);
    SetVkQueue(result.graphicsQueue);

#ifdef _WIN32
    // Probe GL-sharing support so isVulkanGLSharingSupported() reports the
    // truth: external semaphore + external memory must be exportable AND
    // importable as OPAQUE_WIN32. The zero-copy init re-verifies and falls
    // back to the standard path when this probe fails.
    {
        bool sharingSupported = false;
        VkPhysicalDeviceExternalSemaphoreInfo semInfo = {};
        semInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO;
        semInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        VkExternalSemaphoreProperties semProps = {};
        semProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES;
        vkGetPhysicalDeviceExternalSemaphoreProperties(result.physicalDevice, &semInfo, &semProps);
        const VkExternalSemaphoreFeatureFlags kSemNeed =
            VK_EXTERNAL_SEMAPHORE_FEATURE_EXPORTABLE_BIT | VK_EXTERNAL_SEMAPHORE_FEATURE_IMPORTABLE_BIT;
        if ((semProps.externalSemaphoreFeatures & kSemNeed) == kSemNeed) {
            VkPhysicalDeviceExternalImageFormatInfo extImgInfo = {};
            extImgInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
            extImgInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
            VkPhysicalDeviceImageFormatInfo2 imgInfo = {};
            imgInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
            imgInfo.pNext = &extImgInfo;
            imgInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
            imgInfo.type = VK_IMAGE_TYPE_2D;
            imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
            imgInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            VkExternalImageFormatProperties extImgProps = {};
            extImgProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
            VkImageFormatProperties2 imgProps = {};
            imgProps.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
            imgProps.pNext = &extImgProps;
            if (vkGetPhysicalDeviceImageFormatProperties2(result.physicalDevice, &imgInfo, &imgProps) == VK_SUCCESS) {
                const VkExternalMemoryFeatureFlags kMemNeed =
                    VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT | VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT;
                if ((extImgProps.externalMemoryProperties.externalMemoryFeatures & kMemNeed) == kMemNeed) {
                    sharingSupported = true;
                }
            }
        }
        g_glSharingExtensionsEnabled.store(sharingSupported);
        LOGI("[OK] Vulkan/GL sharing support: %s", sharingSupported ? "yes" : "no");
    }
#endif

    LOGI("[OK] Vulkan initialized successfully (Factory mode)");
    LOGI("   Instance: %p", result.instance);
    LOGI("   Device: %p", result.device);
    LOGI("   Graphics QF: %u", result.graphicsQueueFamily);
    LOGI("   Compute QF: %u", result.computeQueueFamily);

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool() == VK_NULL_HANDLE) {
        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT |
                        VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = result.graphicsQueueFamily;

        VkCommandPool commandPool = VK_NULL_HANDLE;
        VkResult createResult = vkCreateCommandPool(result.device, &poolInfo, nullptr, &commandPool);
        if (createResult == VK_SUCCESS) {
            SetVkCommandPool(commandPool);
            LOGI("[OK] Command pool created: %p", fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool());

            // Initialize command buffer pool
            framegen::vulkan::CommandBufferPoolConfig poolConfig = {};
            poolConfig.initialCount = 16;  // Pre-allocate 16
            poolConfig.maxCount = 64;      // Max 64
            poolConfig.queueFamilyIndex = result.graphicsQueueFamily;

            if (framegen::vulkan::CommandBufferPoolManager::Instance().Initialize(
                    result.device, fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), poolConfig)) {
                LOGI("[OK] Command buffer pool initialized (P1-10)");
            } else {
                LOGE("[FAIL] Command buffer pool initialization failed");
            }
        } else {
                LOGE("[FAIL] Create command pool failed: %d", createResult);
        }
    }

    // Return handles (order preserved for compatibility)
    jlong handles[4];
    handles[0] = reinterpret_cast<jlong>(result.physicalDevice);
    handles[1] = reinterpret_cast<jlong>(result.device);
    handles[2] = reinterpret_cast<jlong>(result.graphicsQueue);
    handles[3] = reinterpret_cast<jlong>(result.instance);

    jlongArray resultArray = env->NewLongArray(4);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    env->SetLongArrayRegion(resultArray, 0, 4, handles);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);

    return resultArray;
}

// ============================================================================
// Vulkan backend handle query: exposes the context-manager device triple so
// Java layers (e.g. official frame interpolation init) can target the same
// device the zero-copy pipeline runs on. Order: [device, physicalDevice,
// queue, queueFamilyIndex].
// ============================================================================

JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanBackendHandles(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    jlong handles[4];
    handles[0] = reinterpret_cast<jlong>(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
    handles[1] = reinterpret_cast<jlong>(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice());
    handles[2] = reinterpret_cast<jlong>(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue());
    handles[3] = static_cast<jlong>(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueueFamilyIndex());

    jlongArray resultArray = env->NewLongArray(4);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    env->SetLongArrayRegion(resultArray, 0, 4, handles);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    return resultArray;
}

// ============================================================================
// Vulkan backend cleanup JNI function (~72 lines)
// ============================================================================

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupVulkanBackendWithDevice__J(
    JNIEnv* env, jclass clazz, jlong device) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    VkDevice vkDevice = reinterpret_cast<VkDevice>(static_cast<uintptr_t>(device));
    if (vkDevice == VK_NULL_HANDLE && fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE) {
        vkDevice = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    }

    if (vkDevice == VK_NULL_HANDLE) {
        LOGW("[cleanupVulkanBackend] No Vulkan device to cleanup");
        return;
    }

    LOGI("[cleanupVulkanBackend] Starting Vulkan backend cleanup...");

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() != VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(vkDevice, &fenceInfo, nullptr, &fence);
        vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 0, nullptr, fence);
        vkWaitForFences(vkDevice, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(vkDevice, fence, nullptr);
    }

    vkDeviceWaitIdle(vkDevice);

    VkSwapchainKHR swapchain = GetSwapchain();
    if (swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), swapchain, nullptr);
        SetSwapchain(VK_NULL_HANDLE);
        LOGD("[cleanupVulkanBackend] Swapchain destroyed");
    }

    if (fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface() != VK_NULL_HANDLE && fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance() != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance(), fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface(), nullptr);
        SetVkSurface(VK_NULL_HANDLE);
        LOGD("[cleanupVulkanBackend] Surface destroyed");
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool() != VK_NULL_HANDLE) {
        vkDestroyCommandPool(vkDevice, fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), nullptr);
        SetVkCommandPool(VK_NULL_HANDLE);
        LOGD("[cleanupVulkanBackend] Command pool destroyed");
    }

    g_historyBufferPool.cleanup(vkDevice);
    g_uiCompositeResources.cleanup();

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE && vkDevice == fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice()) {
        vkDestroyDevice(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), nullptr);
        SetVkDevice(VK_NULL_HANDLE);
        SetVkQueue(VK_NULL_HANDLE);
        SetVkCommandPool(VK_NULL_HANDLE);
        LOGD("[cleanupVulkanBackend] Device destroyed");
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance() != VK_NULL_HANDLE) {
        vkDestroyInstance(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance(), nullptr);
        SetVkInstance(VK_NULL_HANDLE);
        SetVkPhysicalDevice(VK_NULL_HANDLE);
        LOGD("[cleanupVulkanBackend] Instance destroyed");
    }

    SetFSR4Initialized(false);
    g_officialFSRInitialized = false;
    g_fsr2HistoryInitialized = false;
    g_uiCompositeInitialized = false;
    SetFrameGenerationEnabled(false);

    SetSwapchainFormat(static_cast<VkFormat>(0));  // VK_FORMAT_UNDEFINED
    SetSwapchainExtent({0, 0});

    LOGI("[cleanupVulkanBackend] Vulkan backend cleanup complete");
}
