// Extracted from fsr_jni_impl.cpp (Round 7+)
// Internal helper functions (non-JNI) used by the modular JNI files.
//
// As of Round 8, this module only contains the two canonical implementations
// of the FSR2 history / UI composite initializers, which are called from
// fsr_jni_framegen_lifecycle.cpp. All other cross-module helpers live in
// their canonical modules (see fsr_jni_impl.cpp module index).

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"  // For g_historyBufferPool, g_uiCompositeResources
#include "vulkan_backend_factory.h"
#include "fsr3_core_manager.h"       // For fsr3::FSR3ContextManager

bool initializeFSR2HistorySystemInternal(int32_t renderWidth, int32_t renderHeight) {
    LOGI("[initializeFSR2HistorySystemInternal] Initializing FSR2 history system: %dx%d", renderWidth, renderHeight);

    if (renderWidth <= 0 || renderHeight <= 0) {
        LOGE("[initializeFSR2HistorySystemInternal] Invalid dimensions: %dx%d", renderWidth, renderHeight);
        return false;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR2HistorySystemInternal] Vulkan device not initialized");
        return false;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR2HistorySystemInternal] Vulkan physical device not initialized");
        return false;
    }

    if (!g_historyBufferPool.initialize(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), renderWidth, renderHeight)) {
        LOGE("[initializeFSR2HistorySystemInternal] Failed to initialize history buffer pool");
        return false;
    }

    LOGI("[initializeFSR2HistorySystemInternal] FSR2 history system initialized successfully");
    return true;
}

bool initializeUICompositeInternal(int32_t displayWidth, int32_t displayHeight) {
    LOGI("[initializeUICompositeInternal] Initializing UI composite: %dx%d", displayWidth, displayHeight);

    if (displayWidth <= 0 || displayHeight <= 0) {
        LOGE("[initializeUICompositeInternal] Invalid dimensions: %dx%d", displayWidth, displayHeight);
        return false;
    }

    if (!g_uiCompositeResources.initialize(displayWidth, displayHeight)) {
        LOGE("[initializeUICompositeInternal] Failed to initialize UI composite resources");
        return false;
    }

    LOGI("[initializeUICompositeInternal] UI composite initialized successfully");
    return true;
}

