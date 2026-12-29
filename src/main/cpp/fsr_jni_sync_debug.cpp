// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// Sync/MVP/Debug (extended)
// 18 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFrameGeneration(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    SetFrameGenerationEnabled(enabled == JNI_TRUE);
    LOGI("Frame generation: %s", IsFrameGenerationEnabled() ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetMotionVectorVisualization(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_motionVectorVisualization = (enabled == JNI_TRUE);
    LOGI("[setMotionVectorVisualization] %s",
          g_motionVectorVisualization ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setDepthVisualization(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_depthVisualization = (enabled == JNI_TRUE);
    LOGI("[setDepthVisualization] %s", g_depthVisualization ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_SetDepthVisualization(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    Java_com_framegeneration_fsr3_FSR3Native_setDepthVisualization(env, clazz, enabled);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetReactiveMaskVisualization(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_reactiveMaskVisualization = (enabled == JNI_TRUE);
    LOGI("[setReactiveMaskVisualization] %s",
          g_reactiveMaskVisualization ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetPerformanceOverlay(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_performanceOverlayEnabled = (enabled == JNI_TRUE);
    LOGI("[setPerformanceOverlay] %s", g_performanceOverlayEnabled ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupDebugVisualization__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_debugVisualizationInitialized = false;
    LOGI("[cleanupDebugVisualization] Debug visualization cleaned up");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFrameGenerationEnabled(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    bool wasEnabled = IsFrameGenerationEnabled();
    SetFrameGenerationEnabled(enabled == JNI_TRUE);
    
    if (wasEnabled != (enabled == JNI_TRUE)) {
        RequestResetHistory();
        SetFrameIndex(0);
        LOGI("[setFrameGenerationEnabled] Frame generation %s, history reset", 
             enabled ? "enabled" : "disabled");
    } else {
        LOGD("[setFrameGenerationEnabled] Frame generation already %s", 
             enabled ? "enabled" : "disabled");
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setInterpolationRatio(
    JNIEnv* env, jclass clazz, jint ratio) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    g_interpolationRatio.store(static_cast<int32_t>(ratio));
    
    LOGD("[setInterpolationRatio] Interpolation ratio set to %d", ratio);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeDebugVisualization__II(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (width <= 0 || height <= 0) {
        LOGE("[initializeDebugVisualization] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeDebugVisualization] Vulkan device not initialized");
        return JNI_FALSE;
    }
    
    g_debugVisualizationWidth = width;
    g_debugVisualizationHeight = height;
    g_debugVisualizationInitialized = true;
    
    LOGI("[initializeDebugVisualization] Debug visualization initialized: %dx%d", width, height);
    return JNI_TRUE;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getPerformanceStats(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(8);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        return nullptr;
    }
    
    float stats[8] = {
        static_cast<float>(GetFrameIndex()),
        GetSharpness(),
        static_cast<float>(GetRenderWidth()),
        static_cast<float>(GetRenderHeight()),
        static_cast<float>(GetDisplayWidth()),
        static_cast<float>(GetDisplayHeight()),
        IsFrameGenerationEnabled() ? 1.0f : 0.0f,
        static_cast<float>(GetFSRVersion())
    };
    
    env->SetFloatArrayRegion(result, 0, 8, stats);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    return result;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setPresentMode__Z(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    g_vsyncEnabled.store(enabled == JNI_TRUE);
    
    LOGI("[setPresentMode] VSync %s", enabled ? "enabled" : "disabled");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_IsVSyncEnabledNative(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    return g_vsyncEnabled.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroySwapChain__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[destroySwapChain] Vulkan device not initialized");
        return;
    }
    
    vkDeviceWaitIdle(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
    
    for (auto imageView : g_swapchainImageViews) {
        if (imageView != VK_NULL_HANDLE) {
            vkDestroyImageView(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), imageView, nullptr);
        }
    }
    g_swapchainImageViews.clear();
    g_swapchainImages.clear();

    VkSwapchainKHR swapchain = GetSwapchain();
    if (swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), swapchain, nullptr);
        SetSwapchain(VK_NULL_HANDLE);
    }
    
    SetSwapchainExtent({0, 0});
    SetSwapchainFormat(static_cast<VkFormat>(0));  // VK_FORMAT_UNDEFINED
    g_swapchainReady = false;
    
    LOGI("[destroySwapChain] SwapChain destroyed successfully");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setMVPMatrices(
    JNIEnv* env, jclass clazz, jfloatArray viewMatrix, jfloatArray projMatrix) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (viewMatrix == nullptr || projMatrix == nullptr) {
        LOGE("[setMVPMatrices] Both matrices are required");
        return;
    }
    const jsize viewLength = env->GetArrayLength(viewMatrix);
    const jsize projLength = env->GetArrayLength(projMatrix);
    if (!fsr3::jni::HasRequiredArrayLength(viewLength, 16) ||
        !fsr3::jni::HasRequiredArrayLength(projLength, 16)) {
        LOGE("[setMVPMatrices] Both matrices must contain at least 16 floats");
        return;
    }

    jfloat* viewData = env->GetFloatArrayElements(viewMatrix, nullptr);
    if (viewData == nullptr) {
        LOGE("[setMVPMatrices] Failed to access view matrix");
        return;
    }
    auto releaseView = fsr3::util::MakeScopeGuard([&]() {
        env->ReleaseFloatArrayElements(viewMatrix, viewData, JNI_ABORT);
    });
    jfloat* projData = env->GetFloatArrayElements(projMatrix, nullptr);
    if (projData == nullptr) {
        LOGE("[setMVPMatrices] Failed to access projection matrix");
        return;
    }
    auto releaseProj = fsr3::util::MakeScopeGuard([&]() {
        env->ReleaseFloatArrayElements(projMatrix, projData, JNI_ABORT);
    });

    if (!SetCurrentMVPMatrices(viewData, projData, viewLength, projLength)) {
        LOGE("[setMVPMatrices] Matrix validation failed");
        return;
    }
    LOGD("[setMVPMatrices] MVP matrices updated");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setPreviousMVPMatrices(
    JNIEnv* env, jclass clazz, jfloatArray viewMatrix, jfloatArray projMatrix) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (viewMatrix == nullptr || projMatrix == nullptr) {
        LOGE("[setPreviousMVPMatrices] Both matrices are required");
        return;
    }
    const jsize viewLength = env->GetArrayLength(viewMatrix);
    const jsize projLength = env->GetArrayLength(projMatrix);
    if (!fsr3::jni::HasRequiredArrayLength(viewLength, 16) ||
        !fsr3::jni::HasRequiredArrayLength(projLength, 16)) {
        LOGE("[setPreviousMVPMatrices] Both matrices must contain at least 16 floats");
        return;
    }

    jfloat* viewData = env->GetFloatArrayElements(viewMatrix, nullptr);
    if (viewData == nullptr) {
        LOGE("[setPreviousMVPMatrices] Failed to access view matrix");
        return;
    }
    auto releaseView = fsr3::util::MakeScopeGuard([&]() {
        env->ReleaseFloatArrayElements(viewMatrix, viewData, JNI_ABORT);
    });
    jfloat* projData = env->GetFloatArrayElements(projMatrix, nullptr);
    if (projData == nullptr) {
        LOGE("[setPreviousMVPMatrices] Failed to access projection matrix");
        return;
    }
    auto releaseProj = fsr3::util::MakeScopeGuard([&]() {
        env->ReleaseFloatArrayElements(projMatrix, projData, JNI_ABORT);
    });

    if (!SetPreviousMVPMatrices(viewData, projData, viewLength, projLength)) {
        LOGE("[setPreviousMVPMatrices] Matrix validation failed");
        return;
    }
    LOGD("[setPreviousMVPMatrices] Previous MVP matrices updated");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setVulkanSyncDevice(
    JNIEnv* env, jclass clazz, jlong device, jlong physicalDevice, jlong queue, jint queueFamilyIndex) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    SetVkDevice(reinterpret_cast<VkDevice>(static_cast<uintptr_t>(device)));
    SetVkPhysicalDevice(reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(physicalDevice)));
    SetVkQueue(reinterpret_cast<VkQueue>(static_cast<uintptr_t>(queue)));
    g_graphicsQueueFamilyIndex = static_cast<uint32_t>(queueFamilyIndex);
    
    LOGI("[setVulkanSyncDevice] Vulkan sync device set: device=0x%llX, physDev=0x%llX, queue=0x%llX, family=%u",
         static_cast<unsigned long long>(device),
         static_cast<unsigned long long>(physicalDevice),
         static_cast<unsigned long long>(queue),
         g_graphicsQueueFamilyIndex);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeWaitForGPU__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[waitForGPUIdle] Vulkan device not initialized");
        return;
    }
    
    VkResult result = vkDeviceWaitIdle(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
    if (result != VK_SUCCESS) {
        LOGE("[waitForGPUIdle] vkDeviceWaitIdle failed: %d", result);
    } else {
        LOGD("[waitForGPUIdle] GPU idle");
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setUseAlphaBlend(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    g_useAlphaBlend.store(enabled == JNI_TRUE);
    
    LOGI("[setUseAlphaBlend] Alpha blend %s", enabled ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupDepthBufferSystem__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[cleanupDepthBufferSystem] Vulkan device not initialized");
        return;
    }
    
    g_depthBufferWidth = 0;
    g_depthBufferHeight = 0;
    g_depthInverted = false;
    g_depthInfinite = false;
    g_cameraNear = 0.1f;
    g_cameraFar = 1000.0f;
    g_depthBufferInitialized = false;
    
    LOGI("[cleanupDepthBufferSystem] Depth buffer system cleaned up");
}

