// Extracted from fsr_jni_impl.cpp (lines 1217-1296, 4949-5019)
// Vulkan backend lifecycle: initialize + cleanup
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"  // For HistoryBufferPool, UICompositeResources, FencePool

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
