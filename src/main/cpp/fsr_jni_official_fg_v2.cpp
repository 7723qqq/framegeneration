// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// Official FSR3 FG (extended)
// 2 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeOfficialFrameGenerationLegacy__JJJIIIIIZZZZ(
    JNIEnv* env, jclass clazz, jlong vkDevice, jlong vkPhysicalDevice, jlong vkQueue, jint flags,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean enableFrameGen, jboolean depthInverted, jboolean enableDebug, jboolean useOptimizedPath) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (vkDevice == 0 || vkPhysicalDevice == 0 || vkQueue == 0) {
        LOGE("[initializeOfficialFrameGeneration] Invalid Vulkan handles: device=0x%llX, physDev=0x%llX, queue=0x%llX",
             (unsigned long long)vkDevice, (unsigned long long)vkPhysicalDevice, (unsigned long long)vkQueue);
        return JNI_FALSE;
    }

    if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
        LOGE("[initializeOfficialFrameGeneration] Invalid dimensions: render=%dx%d, display=%dx%d",
             renderWidth, renderHeight, displayWidth, displayHeight);
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    SetVkDevice(reinterpret_cast<VkDevice>(static_cast<uintptr_t>(vkDevice)));
    SetVkPhysicalDevice(reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice)));
    SetVkQueue(reinterpret_cast<VkQueue>(static_cast<uintptr_t>(vkQueue)));

    uint32_t queueFamilyIndex = 0;
    {
        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &queueFamilyCount, nullptr);
        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &queueFamilyCount, queueFamilies.data());

        for (uint32_t i = 0; i < queueFamilyCount; i++) {
            if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                queueFamilyIndex = i;
                break;
            }
        }
    }

    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = queueFamilyIndex;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkResult result = vkCreateCommandPool(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &poolInfo, nullptr, &commandPool);
    if (result != VK_SUCCESS) {
        LOGE("[initializeOfficialFrameGeneration] vkCreateCommandPool failed: %d", result);
        return JNI_FALSE;
    }
    SetVkCommandPool(commandPool);

    SetSwapchainExtent({static_cast<uint32_t>(displayWidth), static_cast<uint32_t>(displayHeight)});
    SetSwapchainFormat(VK_FORMAT_R8G8B8A8_UNORM);  // VK_FORMAT_R8G8B8A8_UNORM

    SetFrameGenerationEnabled(enableFrameGen);
    g_officialFSRInitialized = true;

    LOGI("[initializeOfficialFrameGeneration] Official frame generation initialized: render=%dx%d, display=%dx%d, frameGen=%d, depthInverted=%d, debug=%d, optimized=%d",
         renderWidth, renderHeight, displayWidth, displayHeight,
         enableFrameGen, depthInverted, enableDebug, useOptimizedPath);

    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupOfficialFrameGenerationLegacy__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    LOGI("Cleaning up official frame generation resources");

    g_officialFSRInitialized = false;

    LOGI("Official frame generation cleanup complete");
}

