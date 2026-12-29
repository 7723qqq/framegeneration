// Extracted from fsr_jni_impl.cpp
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"

// Line 9270-9297
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeReactiveMaskSystem__II(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (width <= 0 || height <= 0) {
        LOGE("[initializeReactiveMaskSystem] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeReactiveMaskSystem] Vulkan device not initialized");
        return JNI_FALSE;
    }

    if (g_reactiveMaskInitialized.load()) {
        LOGW("[initializeReactiveMaskSystem] Reactive mask system already initialized");
        return JNI_TRUE;
    }

    g_reactiveMaskWidth = static_cast<uint32_t>(width);
    g_reactiveMaskHeight = static_cast<uint32_t>(height);
    g_reactiveMaskInitialized.store(true);
    g_reactiveMaskCleared.store(true);

    LOGI("[initializeReactiveMaskSystem] Reactive mask system initialized: %dx%d", width, height);
    return JNI_TRUE;
}

// Line 9299-9311
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setReactiveMaskThresholds__FF(
    JNIEnv* env, jclass clazz, jfloat high, jfloat low) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    float clampedHigh = std::max(0.0f, std::min(1.0f, high));
    float clampedLow = std::max(0.0f, std::min(1.0f, low));

    g_reactiveMaskThresholdHigh.store(clampedHigh);
    g_reactiveMaskThresholdLow.store(clampedLow);

    LOGI("[setReactiveMaskThresholds] Thresholds set: high=%.4f, low=%.4f", clampedHigh, clampedLow);
}

// Line 9313-9345
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFP8Supported(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGW("[isFP8Supported] Physical device not initialized");
        return JNI_FALSE;
    }

    if (g_fsrFP8Supported.load()) {
        return JNI_TRUE;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &props);

    uint32_t vendorID = props.vendorID;
    uint32_t deviceID = props.deviceID;

    if (vendorID == 0x1002) {
        if ((deviceID >= 0x7400 && deviceID <= 0x74FF) ||
            (deviceID >= 0x14300 && deviceID <= 0x143FF)) {
            g_fsrFP8Supported.store(true);
            LOGI("[isFP8Supported] FP8 supported on AMD RDNA3+ GPU: 0x%04X", deviceID);
            return JNI_TRUE;
        }
    }

    LOGI("[isFP8Supported] FP8 not supported on device: vendor=0x%04X, device=0x%04X",
         vendorID, deviceID);
    return JNI_FALSE;
}

// Line 9347-9364
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsVulkanGLSharingSupported(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[isVulkanGLSharingSupported] Vulkan device not initialized");
        return JNI_FALSE;
    }

    if (!g_glSharingExtensionsEnabled) {
        LOGW("[isVulkanGLSharingSupported] GL sharing extensions not enabled");
        return JNI_FALSE;
    }

    LOGI("[isVulkanGLSharingSupported] Vulkan/GL sharing supported");
    return JNI_TRUE;
}

// Line 9366-9375
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetAutoDetectTransparency(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    g_autoDetectTransparency.store(enabled == JNI_TRUE);

    LOGI("[setAutoDetectTransparency] Auto detect transparency %s",
         enabled ? "enabled" : "disabled");
}

// Line 9377-9390
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeClearReactiveMask(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!g_reactiveMaskInitialized.load()) {
        LOGW("[clearReactiveMask] Reactive mask system not initialized");
        return;
    }

    g_reactiveMaskCleared.store(true);

    LOGD("[clearReactiveMask] Reactive mask cleared");
}

// Line 9392-9416
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupReactiveMaskSystem__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!g_reactiveMaskInitialized.load()) {
        LOGW("[cleanupReactiveMaskSystem] Reactive mask system not initialized");
        return;
    }

    g_reactiveMaskInitialized.store(false);
    g_reactiveMaskCleared.store(false);
    g_reactiveMaskWidth = 0;
    g_reactiveMaskHeight = 0;

    if (g_reactiveMaskTexture.load() != 0) {
        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE) {
            VkImage image = reinterpret_cast<VkImage>(static_cast<uintptr_t>(g_reactiveMaskTexture.load()));
            vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        }
        g_reactiveMaskTexture.store(0);
    }

    LOGI("[cleanupReactiveMaskSystem] Reactive mask system cleaned up");
}

