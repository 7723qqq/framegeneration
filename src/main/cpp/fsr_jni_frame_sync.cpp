// Extracted from fsr_jni_impl.cpp (lines 1113-1155)
// Zero-copy frame synchronization management
//
// IMPORTANT: zero_frame_sync.h includes <dwmapi.h> which transitively includes
// <uxtheme.h> -> <commctrl.h>. <commctrl.h> uses `NEAR`/`near` macros that
// conflict with struct fields. Pre-include <windows.h> with WIN32_LEAN_AND_MEAN
// so commctrl.h is excluded from later transitive includes.
#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>
#include <dwmapi.h>

// Undefine Windows macros that conflict with our code
#ifdef ERROR
#undef ERROR
#endif
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "zero_frame_sync.h"  // For framegen::zerocopy::ZeroFrameSyncManager
#include "fsr3_zerocopy_impl.h"  // For framegen::zerocopy::GetZeroFrameSyncManager and GetZeroCopyResources

// ============================================================================
// Zero-copy frame sync lifecycle JNI functions (2 functions, ~45 lines)
// ============================================================================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFrameSync__IIII(
    JNIEnv* env, jclass clazz, jint renderW, jint renderH, jint displayW, jint displayH) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    auto& manager = framegen::zerocopy::GetZeroFrameSyncManager();
    if (manager.initialized) {
        LOGD("[initializeFrameSync] Already initialized, skipping");
        return JNI_TRUE;
    }

    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (res.device == VK_NULL_HANDLE || res.physicalDevice == VK_NULL_HANDLE) {
        LOGW("[initializeFrameSync] Vulkan device or physicalDevice not ready (device=%p, physDev=%p)",
             res.device, res.physicalDevice);
        return JNI_FALSE;
    }

    bool result = manager.Initialize(
        res.device,
        res.physicalDevice,
        VK_NULL_HANDLE,
        VK_NULL_HANDLE,
        0,
        renderW, renderH, displayW, displayH
    );

    if (!result) {
        LOGE("[initializeFrameSync] ZeroFrameSyncManager::Initialize failed: %dx%d -> %dx%d",
             renderW, renderH, displayW, displayH);
        return JNI_FALSE;
    }

    LOGI("[initializeFrameSync] Frame sync initialized: %dx%d -> %dx%d", renderW, renderH, displayW, displayH);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFrameSync__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    LOGI("[cleanupFrameSync] Cleaning up frame sync resources");
    framegen::zerocopy::GetZeroFrameSyncManager().Cleanup();
    LOGI("[cleanupFrameSync] Cleanup complete");
}
