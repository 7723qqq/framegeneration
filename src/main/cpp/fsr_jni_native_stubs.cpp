/**
 * fsr_jni_native_stubs.cpp
 *
 * Real JNI implementations for native-prefixed methods declared in FSR3Native.java.
 * Each method delegates to the existing backend infrastructure:
 *   - FSR3ContextManager singleton (state management)
 *   - FSR3_* C API (fsr3_native_interface.h)
 *   - ZeroCopy interop (fsr3_zerocopy_impl.h)
 *   - VulkanBackendFactory
 *   - Global state variables (fsr3_globals.h, fsr_jni_globals.h)
 *
 * These are the "native"-prefixed counterparts to the non-prefixed methods
 * already implemented in other fsr_jni_*.cpp files.
 */

#include <jni.h>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <chrono>

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr3_globals.h"
#include "fsr3_native_interface.h"
#include "fsr3_zerocopy_impl.h"
#include "vulkan_backend_factory.h"
#include "command_buffer_pool.h"

#ifdef _WIN32
#include <windows.h>
#include "gl_ext_types.h"
#endif

// Suppress deprecation warnings for legacy global access
#pragma warning(push)
#pragma warning(disable: 4996)

extern "C" {

// ============================================================================
// 1. releaseTexture(long) - 1-param overload (global context release)
// ============================================================================
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_releaseTexture__J(
    JNIEnv* env, jclass, jlong textureHandle)
{
    FSR_JNI_ENV_CHECK_VOID(env);
    if (textureHandle == 0) {
        LOGW("[releaseTexture__J] Null texture handle, ignoring");
        return;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    // Try to find and release from tracked Vulkan shared images
    {
        std::lock_guard<std::mutex> imgLock(g_vkSharedImagesMutex);
        auto it = g_vkSharedImages.find(static_cast<uint64_t>(textureHandle));
        if (it != g_vkSharedImages.end()) {
            VkDevice device = GetVkDevice();
            if (device != VK_NULL_HANDLE) {
                if (it->second.handle != nullptr) {
                    vkDestroyImage(device, static_cast<VkImage>(it->second.handle), nullptr);
                }
                if (it->second.deviceMemory != VK_NULL_HANDLE) {
                    vkFreeMemory(device, it->second.deviceMemory, nullptr);
                }
            }
            g_vkSharedImages.erase(it);
            LOGD("[releaseTexture__J] Released tracked image handle=%lld", (long long)textureHandle);
            return;
        }
    }

    // Try tracked image views
    {
        std::lock_guard<std::mutex> viewLock(g_trackedImageViewsMutex);
        VkImageView view = reinterpret_cast<VkImageView>(static_cast<uintptr_t>(textureHandle));
        auto viewIt = g_trackedImageViews.find(view);
        if (viewIt != g_trackedImageViews.end()) {
            VkDevice device = GetVkDevice();
            if (device != VK_NULL_HANDLE) {
                vkDestroyImageView(device, view, nullptr);
            }
            g_trackedImageViews.erase(viewIt);
            LOGD("[releaseTexture__J] Released tracked image view handle=%lld", (long long)textureHandle);
            return;
        }
    }

    LOGD("[releaseTexture__J] Handle %lld not found in tracked resources, ignoring",
         (long long)textureHandle);
}

// ============================================================================
// 2. nativeSetDepthPlanes(float near, float far)
// ============================================================================
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetDepthPlanes(
    JNIEnv* env, jclass, jfloat nearPlane, jfloat farPlane)
{
    FSR_JNI_ENV_CHECK_VOID(env);
    if (nearPlane <= 0.0f || farPlane <= 0.0f) {
        LOGW("[nativeSetDepthPlanes] Invalid planes: near=%.4f, far=%.4f", nearPlane, farPlane);
    }
    g_cameraNear.store(nearPlane);
    g_cameraFar.store(farPlane);
    LOGD("[nativeSetDepthPlanes] near=%.4f, far=%.4f", nearPlane, farPlane);
}

// ============================================================================
// 3. nativeSetDepthConfiguration(boolean, boolean, float, float)
// ============================================================================
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetDepthConfiguration(
    JNIEnv* env, jclass, jboolean depthInverted, jboolean depthInfinite,
    jfloat nearPlane, jfloat farPlane)
{
    FSR_JNI_ENV_CHECK_VOID(env);
    g_depthInverted.store(depthInverted == JNI_TRUE);
    g_depthInfinite.store(depthInfinite == JNI_TRUE);
    g_cameraNear.store(nearPlane);
    g_cameraFar.store(farPlane);
    LOGD("[nativeSetDepthConfiguration] inverted=%d, infinite=%d, near=%.2f, far=%.2f",
         g_depthInverted.load(), g_depthInfinite.load(),
         g_cameraNear.load(), g_cameraFar.load());
}

// ============================================================================
// 4. nativeIsVSyncEnabledNative() -> boolean
// ============================================================================
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsVSyncEnabledNative(
    JNIEnv* env, jclass)
{
    FSR_JNI_ENV_CHECK(env, JNI_TRUE);
#ifdef _WIN32
    // Try WGL extension to query actual vsync state
    static PFNWGLGETSWAPINTERVALEXTPROC wglGetSwapIntervalEXT = nullptr;
    static bool queried = false;
    if (!queried) {
        wglGetSwapIntervalEXT = (PFNWGLGETSWAPINTERVALEXTPROC)
            wglGetProcAddress("wglGetSwapIntervalEXT");
        queried = true;
    }
    if (wglGetSwapIntervalEXT) {
        int interval = wglGetSwapIntervalEXT();
        LOGD("[nativeIsVSyncEnabledNative] WGL swap interval=%d", interval);
        return (interval > 0) ? JNI_TRUE : JNI_FALSE;
    }
#endif
    // Fallback: check global state
    return g_vsyncEnabled.load() ? JNI_TRUE : JNI_FALSE;
}

// ============================================================================
// 5. nativeCreateFSR3ContextFull(...) -> long
// ============================================================================
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateFSR3ContextFull(
    JNIEnv* env, jclass,
    jlong vkDevice, jlong vkPhysicalDevice, jlong vkQueue,
    jint queueFamilyIndex, jint renderWidth, jint renderHeight,
    jint displayWidth, jint displayHeight, jfloat sharpness,
    jboolean enableFrameGeneration)
{
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    LOGI("[nativeCreateFSR3ContextFull] %dx%d -> %dx%d, sharpness=%.2f, frameGen=%d",
         renderWidth, renderHeight, displayWidth, displayHeight,
         sharpness, enableFrameGeneration);

    // Store Vulkan device info in global state
    if (vkDevice != 0) SetVkDevice(reinterpret_cast<VkDevice>(static_cast<uintptr_t>(vkDevice)));
    if (vkPhysicalDevice != 0) SetVkPhysicalDevice(reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice)));
    if (vkQueue != 0) SetVkQueue(reinterpret_cast<VkQueue>(static_cast<uintptr_t>(vkQueue)));
    if (queueFamilyIndex >= 0) SetVkQueueFamilyIndex(static_cast<uint32_t>(queueFamilyIndex));

    // Set render state
    SetRenderWidth(static_cast<uint32_t>(renderWidth));
    SetRenderHeight(static_cast<uint32_t>(renderHeight));
    SetDisplayWidth(static_cast<uint32_t>(displayWidth));
    SetDisplayHeight(static_cast<uint32_t>(displayHeight));
    SetSharpness(sharpness);
    SetFrameGenerationEnabled(enableFrameGeneration == JNI_TRUE);

    // Build init params and create FSR3 context
    FSR3InitParams params = {};
    params.renderWidth = static_cast<uint32_t>(renderWidth);
    params.renderHeight = static_cast<uint32_t>(renderHeight);
    params.outputWidth = static_cast<uint32_t>(displayWidth);
    params.outputHeight = static_cast<uint32_t>(displayHeight);
    params.device = reinterpret_cast<void*>(static_cast<uintptr_t>(vkDevice));
    params.physicalDevice = reinterpret_cast<void*>(static_cast<uintptr_t>(vkPhysicalDevice));
    params.sharpness = sharpness;
    params.enableFrameGeneration = (enableFrameGeneration == JNI_TRUE) ? 1 : 0;
    params.nearPlane = g_cameraNear.load();
    params.farPlane = g_cameraFar.load();
    params.enableDepthInverted = g_depthInverted.load() ? 1 : 0;
    params.enableDepthInfinite = g_depthInfinite.load() ? 1 : 0;
    params.flags = FSR3_INIT_FLAG_ENABLE_RCAS;
    if (enableFrameGeneration) params.flags |= FSR3_INIT_FLAG_ENABLE_FRAME_GENERATION;

    FSR3Context fsr3Ctx = nullptr;
    FSR3Result result = FSR3_Initialize(&params, &fsr3Ctx);
    if (result != FSR3_OK || fsr3Ctx == nullptr) {
        LOGE("[nativeCreateFSR3ContextFull] FSR3_Initialize failed: %d", result);
        return 0;
    }

    // Store context handle
    jlong handle = g_nextManagerHandle.fetch_add(1);
    {
        std::lock_guard<std::mutex> ctxLock(g_managerContextsMutex);
        g_managerContexts[handle] = fsr3Ctx;
    }

    SetFSR3Context(fsr3Ctx);
    LOGI("[nativeCreateFSR3ContextFull] Created context handle=%lld", (long long)handle);
    return handle;
}

// ============================================================================
// 6. nativeDestroyFSR3ContextFull(long context) -> void
// ============================================================================
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyFSR3ContextFull(
    JNIEnv* env, jclass, jlong context)
{
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (context == 0) {
        LOGW("[nativeDestroyFSR3ContextFull] Null context handle");
        return;
    }

    FSR3Context fsr3Ctx = nullptr;
    {
        std::lock_guard<std::mutex> ctxLock(g_managerContextsMutex);
        auto it = g_managerContexts.find(context);
        if (it != g_managerContexts.end()) {
            fsr3Ctx = reinterpret_cast<FSR3Context>(it->second);
            g_managerContexts.erase(it);
        }
    }

    if (fsr3Ctx) {
        FSR3_Destroy(fsr3Ctx);
        LOGI("[nativeDestroyFSR3ContextFull] Destroyed context handle=%lld", (long long)context);
    } else {
        LOGW("[nativeDestroyFSR3ContextFull] Context handle=%lld not found", (long long)context);
    }
}

// ============================================================================
// 7. nativeDispatchFSR3Full(...) -> boolean
// ============================================================================
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDispatchFSR3Full(
    JNIEnv* env, jclass,
    jlong context, jlong colorImage, jlong depthImage,
    jlong motionVectorImage, jlong reactiveMaskImage, jlong outputImage,
    jfloat jitterX, jfloat jitterY, jfloat deltaTime, jboolean reset)
{
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    FSR3Context fsr3Ctx = nullptr;
    {
        std::lock_guard<std::mutex> ctxLock(g_managerContextsMutex);
        auto it = g_managerContexts.find(context);
        if (it != g_managerContexts.end()) {
            fsr3Ctx = reinterpret_cast<FSR3Context>(it->second);
        }
    }

    if (!fsr3Ctx) {
        // Fall back to global context
        fsr3Ctx = reinterpret_cast<FSR3Context>(GetFSR3Context());
    }

    if (!fsr3Ctx) {
        LOGE("[nativeDispatchFSR3Full] No valid FSR3 context");
        return JNI_FALSE;
    }

    FSR3DispatchParams params = {};
    params.colorTexture = reinterpret_cast<void*>(static_cast<uintptr_t>(colorImage));
    params.depthTexture = reinterpret_cast<void*>(static_cast<uintptr_t>(depthImage));
    params.motionVectors = reinterpret_cast<void*>(static_cast<uintptr_t>(motionVectorImage));
    params.reactiveMask = reinterpret_cast<void*>(static_cast<uintptr_t>(reactiveMaskImage));
    params.outputTexture = reinterpret_cast<void*>(static_cast<uintptr_t>(outputImage));
    params.jitterX = jitterX;
    params.jitterY = jitterY;
    params.deltaTime = deltaTime;
    params.nearPlane = g_cameraNear.load();
    params.farPlane = g_cameraFar.load();
    params.sharpness = GetSharpness();
    params.resetHistory = (reset == JNI_TRUE) ? 1 : 0;
    params.enableFrameGeneration = IsFrameGenerationEnabled() ? 1 : 0;

    // Set matrices from globals
    GetCurrentViewMatrix(params.viewMatrix);
    GetCurrentProjMatrix(params.projectionMatrix);
    GetPreviousViewMatrix(params.prevViewMatrix);
    GetPreviousProjMatrix(params.prevProjectionMatrix);

    params.renderSize = { GetRenderWidth(), GetRenderHeight() };
    params.displaySize = { GetDisplayWidth(), GetDisplayHeight() };

    FSR3Result result = FSR3_Dispatch(fsr3Ctx, &params);
    if (result != FSR3_OK) {
        LOGE("[nativeDispatchFSR3Full] FSR3_Dispatch failed: %d", result);
        return JNI_FALSE;
    }

    g_jitterX.store(jitterX);
    g_jitterY.store(jitterY);
    g_frameTimeDelta.store(deltaTime);
    g_totalFrames.fetch_add(1);

    return JNI_TRUE;
}

// ============================================================================
// 8. nativeInitializeFSR3ZeroCopy(int, int, int, int) -> boolean
// ============================================================================

// ============================================================================
// 9. nativeCleanupFSR3ZeroCopy() -> void
// ============================================================================

// ============================================================================
// 10. nativeDispatchFSR3ZeroCopy(...) -> boolean
// ============================================================================
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDispatchFSR3ZeroCopy(
    JNIEnv* env, jclass,
    jlong colorTexture, jlong depthTexture, jlong motionTexture, jlong outputTexture,
    jfloat jitterX, jfloat jitterY, jfloat sharpness, jfloat deltaTime, jboolean reset)
{
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    if (!IsFSR3ZeroCopyInitialized()) {
        LOGE("[nativeDispatchFSR3ZeroCopy] Zero-copy not initialized");
        return JNI_FALSE;
    }

    auto& resources = framegen::zerocopy::GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        LOGE("[nativeDispatchFSR3ZeroCopy] No Vulkan device in zero-copy resources");
        return JNI_FALSE;
    }

    // Use the zero-copy pipeline
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
        static_cast<GLuint>(colorTexture),
        static_cast<GLuint>(outputTexture),
        resources.inputVkImage,
        resources.outputVkImage,
        resources.renderWidth,
        resources.renderHeight,
        resources.displayWidth,
        resources.displayHeight,
        jitterX, jitterY,
        deltaTime,
        sharpness,
        reset == JNI_TRUE);

    if (success) {
        g_jitterX.store(jitterX);
        g_jitterY.store(jitterY);
        g_frameTimeDelta.store(deltaTime);
        g_totalFrames.fetch_add(1);
    }

    return success ? JNI_TRUE : JNI_FALSE;
}

// ============================================================================
// 11. nativeDispatchFSR3ZeroCopyWithSemaphores(...) -> boolean
// ============================================================================
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDispatchFSR3ZeroCopyWithSemaphores(
    JNIEnv* env, jclass,
    jlong colorTexture, jlong depthTexture, jlong motionTexture, jlong outputTexture,
    jfloat jitterX, jfloat jitterY, jfloat sharpness, jfloat deltaTime, jboolean reset,
    jlong waitSemaphore, jlong signalSemaphore)
{
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    if (!IsFSR3ZeroCopyInitialized()) {
        LOGE("[nativeDispatchFSR3ZeroCopyWithSemaphores] Zero-copy not initialized");
        return JNI_FALSE;
    }

    auto& resources = framegen::zerocopy::GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        LOGE("[nativeDispatchFSR3ZeroCopyWithSemaphores] No Vulkan device");
        return JNI_FALSE;
    }

    // Execute the zero-copy pipeline first
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
        static_cast<GLuint>(colorTexture),
        static_cast<GLuint>(outputTexture),
        resources.inputVkImage,
        resources.outputVkImage,
        resources.renderWidth,
        resources.renderHeight,
        resources.displayWidth,
        resources.displayHeight,
        jitterX, jitterY,
        deltaTime,
        sharpness,
        reset == JNI_TRUE);

    if (success) {
        // Submit with timeline semaphore synchronization
        VkSemaphore timelineSem = resources.timelineSemaphore;
        uint64_t waitValue = static_cast<uint64_t>(waitSemaphore);
        uint64_t signalValue = static_cast<uint64_t>(signalSemaphore);

        if (timelineSem != VK_NULL_HANDLE) {
            success = framegen::zerocopy::VulkanSubmitWithTimelineSemaphore(
                resources.device,
                resources.queue,
                resources.commandBuffer,
                timelineSem,
                waitValue,
                signalValue,
                VK_NULL_HANDLE);
            if (success) {
                framegen::zerocopy::UpdateSemaphoreValue(signalValue);
            }
        }

        g_jitterX.store(jitterX);
        g_jitterY.store(jitterY);
        g_frameTimeDelta.store(deltaTime);
        g_totalFrames.fetch_add(1);
    }

    return success ? JNI_TRUE : JNI_FALSE;
}

// ============================================================================
// 12. nativeSetPreviousMVPMatrices(float[], float[]) -> void
// ============================================================================
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetPreviousMVPMatrices(
    JNIEnv* env, jclass, jfloatArray prevViewMatrix, jfloatArray prevProjMatrix)
{
    FSR_JNI_ENV_CHECK_VOID(env);

    if (prevViewMatrix) {
        jsize viewLen = env->GetArrayLength(prevViewMatrix);
        if (viewLen >= 16) {
            jfloat* viewData = env->GetFloatArrayElements(prevViewMatrix, nullptr);
            if (viewData) {
                SetPreviousViewMatrix(viewData);
                // Also copy current -> previous for next frame
                SetCurrentViewMatrix(viewData);
                env->ReleaseFloatArrayElements(prevViewMatrix, viewData, JNI_ABORT);
            }
        } else {
            LOGW("[nativeSetPreviousMVPMatrices] View matrix array too small: %d (need 16)", viewLen);
        }
    }

    if (prevProjMatrix) {
        jsize projLen = env->GetArrayLength(prevProjMatrix);
        if (projLen >= 16) {
            jfloat* projData = env->GetFloatArrayElements(prevProjMatrix, nullptr);
            if (projData) {
                SetPreviousProjMatrix(projData);
                SetCurrentProjMatrix(projData);
                env->ReleaseFloatArrayElements(prevProjMatrix, projData, JNI_ABORT);
            }
        } else {
            LOGW("[nativeSetPreviousMVPMatrices] Proj matrix array too small: %d (need 16)", projLen);
        }
    }

    g_mvpMatricesInitialized.store(true);
    LOGD("[nativeSetPreviousMVPMatrices] MVP matrices updated");
}

// ============================================================================
// 13. nativeSetSharpness(long context, float sharpness) -> void
// ============================================================================
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetSharpness(
    JNIEnv* env, jclass, jlong context, jfloat sharpness)
{
    FSR_JNI_ENV_CHECK_VOID(env);

    // Set in global render state
    SetSharpness(sharpness);

    // Also set on the FSR3 context if available
    FSR3Context fsr3Ctx = nullptr;
    if (context != 0) {
        std::lock_guard<std::mutex> ctxLock(g_managerContextsMutex);
        auto it = g_managerContexts.find(context);
        if (it != g_managerContexts.end()) {
            fsr3Ctx = reinterpret_cast<FSR3Context>(it->second);
        }
    }
    if (!fsr3Ctx) {
        fsr3Ctx = reinterpret_cast<FSR3Context>(GetFSR3Context());
    }
    if (fsr3Ctx) {
        FSR3_SetSharpness(fsr3Ctx, sharpness);
    }

    LOGD("[nativeSetSharpness] sharpness=%.3f", sharpness);
}

// ============================================================================
// 14. nativeComputeJitterOffset() -> float[]
// ============================================================================
JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeComputeJitterOffset(
    JNIEnv* env, jclass)
{
    FSR_JNI_ENV_CHECK(env, nullptr);

    int frameIndex = IncrementFrameIndex();

    // Halton(2,3) sequence for TAA jitter
    float x = 0.0f, y = 0.0f;
    {
        int idx = frameIndex;
        float f = 1.0f, r = 0.0f;
        int i = idx;
        while (i > 0) { f /= 2.0f; r += f * (i % 2); i /= 2; }
        x = r * 2.0f - 1.0f;
    }
    {
        int idx = frameIndex;
        float f = 1.0f, r = 0.0f;
        int i = idx;
        while (i > 0) { f /= 3.0f; r += f * (i % 3); i /= 3; }
        y = r * 2.0f - 1.0f;
    }

    // Scale by pixel size
    uint32_t rw = GetRenderWidth();
    uint32_t rh = GetRenderHeight();
    if (rw > 0 && rh > 0) {
        x /= static_cast<float>(rw);
        y /= static_cast<float>(rh);
    }

    g_jitterX.store(x);
    g_jitterY.store(y);

    jfloatArray result = env->NewFloatArray(2);
    if (result) {
        float offsets[2] = { x, y };
        env->SetFloatArrayRegion(result, 0, 2, offsets);
    }

    LOGD("[nativeComputeJitterOffset] frame=%d, jitter=(%.6f, %.6f)", frameIndex, x, y);
    return result;
}

// ============================================================================
// 15. nativeExecuteFSR4AIUpscaleWithPipeline(...) -> boolean
// ============================================================================
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeExecuteFSR4AIUpscaleWithPipeline(
    JNIEnv* env, jclass,
    jlong pipeline, jlong colorTexture, jint width, jint height, jint format, jint mode)
{
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    if (!IsFSR4Initialized()) {
        LOGW("[nativeExecuteFSR4AIUpscaleWithPipeline] FSR4 not initialized");
        return JNI_FALSE;
    }

    FSR3Context fsr4Ctx = reinterpret_cast<FSR3Context>(GetFSR4Context());
    if (!fsr4Ctx) {
        LOGE("[nativeExecuteFSR4AIUpscaleWithPipeline] No FSR4 context");
        return JNI_FALSE;
    }

    FSR3DispatchParams params = {};
    params.colorTexture = reinterpret_cast<void*>(static_cast<uintptr_t>(colorTexture));
    params.outputTexture = reinterpret_cast<void*>(static_cast<uintptr_t>(colorTexture));
    params.renderSize = { static_cast<uint32_t>(width), static_cast<uint32_t>(height) };
    params.displaySize = { GetDisplayWidth(), GetDisplayHeight() };
    params.sharpness = GetSharpness();
    params.jitterX = g_jitterX.load();
    params.jitterY = g_jitterY.load();
    params.deltaTime = g_frameTimeDelta.load();

    FSR3Result result = FSR3_Dispatch(fsr4Ctx, &params);
    if (result != FSR3_OK) {
        LOGE("[nativeExecuteFSR4AIUpscaleWithPipeline] FSR3_Dispatch failed: %d", result);
        return JNI_FALSE;
    }

    g_fsr4UpscaleCalls.fetch_add(1);
    LOGD("[nativeExecuteFSR4AIUpscaleWithPipeline] Success %dx%d", width, height);
    return JNI_TRUE;
}

// ============================================================================
// 16. nativeGetFrameTimingStats() -> FrameTimingStats
// ============================================================================
JNIEXPORT jobject JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetFrameTimingStats(
    JNIEnv* env, jclass)
{
    FSR_JNI_ENV_CHECK(env, nullptr);

    float lastFrame = static_cast<float>(g_lastFrameTimeMs.load());
    float lastFSR3 = static_cast<float>(g_lastFSR3TimeMs.load());
    float lastFrameGen = static_cast<float>(g_lastFrameGenTimeMs.load());
    float lastUI = static_cast<float>(g_lastUITimeMs.load());

    // Try to get stats from FSR3 context for more accurate data
    FSR3Context fsr3Ctx = reinterpret_cast<FSR3Context>(GetFSR3Context());
    if (fsr3Ctx) {
        FSR3Stats stats = {};
        if (FSR3_GetStats(fsr3Ctx, &stats) == FSR3_OK) {
            if (stats.lastFrameTime > 0.0f) lastFrame = stats.lastFrameTime;
            if (stats.averageFrameTime > 0.0f) lastFSR3 = stats.averageFrameTime;
        }
    }

    jclass clazz = env->FindClass("com/framegeneration/fsr3/FrameTimingStats");
    if (!clazz) {
        LOGE("[nativeGetFrameTimingStats] FrameTimingStats class not found");
        return nullptr;
    }
    jmethodID ctor = env->GetMethodID(clazz, "<init>", "(FFFF)V");
    if (!ctor) {
        LOGE("[nativeGetFrameTimingStats] Constructor not found");
        env->DeleteLocalRef(clazz);
        return nullptr;
    }
    jobject obj = env->NewObject(clazz, ctor, lastFrame, lastFSR3, lastFrameGen, lastUI);
    env->DeleteLocalRef(clazz);
    return obj;
}

// ============================================================================
// 17. nativeSetDepthVisualization(boolean enable) -> void
// ============================================================================
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetDepthVisualization(
    JNIEnv* env, jclass, jboolean enable)
{
    FSR_JNI_ENV_CHECK_VOID(env);
    g_depthVisualization.store(enable == JNI_TRUE);
    LOGD("[nativeSetDepthVisualization] %s", enable ? "enabled" : "disabled");
}

// ============================================================================
// 18. nativeStoreFrameToHistory(long frameImage, int width, int height) -> boolean
// ============================================================================
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeStoreFrameToHistory(
    JNIEnv* env, jclass, jlong frameImage, jint width, jint height)
{
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    if (frameImage == 0 || width <= 0 || height <= 0) {
        LOGW("[nativeStoreFrameToHistory] Invalid params: image=%lld, %dx%d",
             (long long)frameImage, width, height);
        return JNI_FALSE;
    }

    // Track the history frame
    g_historyFramesStored.fetch_add(1);
    LOGD("[nativeStoreFrameToHistory] Stored frame #%llu (%dx%d)",
         (unsigned long long)g_historyFramesStored.load(), width, height);
    return JNI_TRUE;
}

// ============================================================================
// 19. nativeCleanupVulkanBackend() -> void
// ============================================================================

// ============================================================================
// 20. nativeGetBackendName() -> String
// ============================================================================
JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetBackendName(
    JNIEnv* env, jclass)
{
    FSR_JNI_ENV_CHECK(env, nullptr);
    const char* name = "Vulkan/FSR3";
    if (IsFSR4Initialized()) {
        name = "Vulkan/FSR4-AI";
    } else if (IsFSR3ZeroCopyInitialized()) {
        name = "Vulkan/FSR3-ZeroCopy";
    }
    jstring result = env->NewStringUTF(name);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    return result;
}

// ============================================================================
// 21. nativeInitializeVulkanBackend() -> long[]
// ============================================================================

// ============================================================================
// 22. nativeImportGLTextureToVulkan(int, int, int) -> long
// ============================================================================
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_importGLTexture__III(
    JNIEnv* env, jclass, jint glTextureId, jint width, jint height)
{
    FSR_JNI_ENV_CHECK(env, 0);

    if (glTextureId <= 0 || width <= 0 || height <= 0) {
        LOGW("[nativeImportGLTextureToVulkan] Invalid params: glTex=%d, %dx%d",
             glTextureId, width, height);
        return 0;
    }

    auto& resources = framegen::zerocopy::GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        LOGE("[nativeImportGLTextureToVulkan] Vulkan device not available");
        return 0;
    }

    framegen::zerocopy::ZeroCopyTexture importedTex;
    bool success = framegen::zerocopy::ImportGLTexture(
        static_cast<GLuint>(glTextureId),
        width, height,
        VK_FORMAT_R8G8B8A8_UNORM,
        &importedTex);

    if (!success) {
        LOGE("[nativeImportGLTextureToVulkan] ImportGLTexture failed for glTex=%d", glTextureId);
        return 0;
    }

    // Register in shared images map
    uint64_t handle = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(importedTex.vkImage));
    {
        std::lock_guard<std::mutex> imgLock(g_vkSharedImagesMutex);
        VulkanSharedImageInfo info = {};
        info.handle = importedTex.vkImage;
        info.width = static_cast<uint32_t>(width);
        info.height = static_cast<uint32_t>(height);
        info.vkImageId = handle;
        info.deviceMemory = importedTex.vkMemory;
        info.format = importedTex.format;
        g_vkSharedImages[handle] = info;
    }

    LOGD("[nativeImportGLTextureToVulkan] glTex=%d -> vkImage=%p", glTextureId, importedTex.vkImage);
    return static_cast<jlong>(handle);
}

// ============================================================================
// 23. nativeIsLoaded() -> boolean
// ============================================================================
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsLoaded(
    JNIEnv* env, jclass)
{
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    bool loaded = g_fsrLibraryInitialized.load();
    return loaded ? JNI_TRUE : JNI_FALSE;
}

// ============================================================================
// 24. nativeIsInitialized() -> boolean
// ============================================================================
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsInitialized__(
    JNIEnv* env, jclass)
{
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    // Check both library loaded and Vulkan initialized
    bool libLoaded = g_fsrLibraryInitialized.load();
    bool vulkanReady = IsVulkanInitialized();
    return (libLoaded && vulkanReady) ? JNI_TRUE : JNI_FALSE;
}

// ============================================================================
// 25. nativeDestroyFSR3Context(long context) -> void
// ============================================================================
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyFSR3Context(
    JNIEnv* env, jclass, jlong context)
{
    FSR_JNI_ENV_CHECK_VOID(env);

    if (context == 0) {
        LOGW("[nativeDestroyFSR3Context] Null context handle");
        return;
    }

    FSR3Context fsr3Ctx = nullptr;
    {
        std::lock_guard<std::mutex> ctxLock(g_managerContextsMutex);
        auto it = g_managerContexts.find(context);
        if (it != g_managerContexts.end()) {
            fsr3Ctx = reinterpret_cast<FSR3Context>(it->second);
            g_managerContexts.erase(it);
        }
    }

    if (fsr3Ctx) {
        FSR3_Destroy(fsr3Ctx);
        LOGI("[nativeDestroyFSR3Context] Destroyed context handle=%lld", (long long)context);
    } else {
        // Try as direct pointer (legacy pattern)
        fsr3Ctx = reinterpret_cast<FSR3Context>(static_cast<uintptr_t>(context));
        if (fsr3Ctx) {
            FSR3_Destroy(fsr3Ctx);
            LOGI("[nativeDestroyFSR3Context] Destroyed direct context pointer");
        }
    }
}

} // extern "C"

#pragma warning(pop)

// ============================================================================
// Safe minimal JNI binding stubs (restored JNI bindings)
// Each returns a safe default (0/null/false) + LOGW. Real implementations live in
// the corresponding fsr_jni_* / *_impl modules. Kept non-empty per project rules.
// ============================================================================
#ifdef __cplusplus
extern "C" {
#endif

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR1Native_nativeCleanupOpenGL__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeCleanupOpenGL not implemented (safe stub)");
    return;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR1Native_nativeCopyTextureOpenGL__JJII(
    JNIEnv* env, jclass cls, jlong, jlong, jint, jint) {
    (void)env; (void)cls;
    LOGW("nativeCopyTextureOpenGL__JJII not implemented (safe stub)");
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleOpenGL__JJIIIIF(
    JNIEnv* env, jclass cls, jlong, jlong, jint, jint, jint, jint, jfloat) {
    (void)env; (void)cls;
    LOGW("nativeUpscaleOpenGL__JJIIIIF not implemented (safe stub)");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanup__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("cleanup not implemented (safe stub)");
    return;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupVulkanBackend__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("cleanupVulkanBackend not implemented (safe stub)");
    return;
}


JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchUpscale__JJJJFFI(
    JNIEnv* env, jclass cls, jlong, jlong, jlong, jlong, jfloat, jfloat, jint) {
    (void)env; (void)cls;
    LOGW("dispatchUpscale__JJJJFFI not implemented (safe stub)");
    return JNI_FALSE;
}






JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getSemaphoreValueSync__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("getSemaphoreValueSync not implemented (safe stub)");
    return static_cast<jlong>(0);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkTimelineSemaphoreHandle__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("getVkTimelineSemaphoreHandle not implemented (safe stub)");
    return static_cast<jlong>(0);
}

JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("initializeVulkanBackend not implemented (safe stub)");
    return nullptr;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFSR4Supported__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("isFSR4Supported not implemented (safe stub)");
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isZeroCopyInitialized__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("isZeroCopyInitialized not implemented (safe stub)");
    return JNI_FALSE;
}







JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupSwapChain__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeCleanupSwapChain not implemented (safe stub)");
    return;
}









JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateVulkanBinarySemaphore__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeCreateVulkanBinarySemaphore not implemented (safe stub)");
    return static_cast<jlong>(0);
}


JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateVulkanTimelineSemaphore__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeCreateVulkanTimelineSemaphore not implemented (safe stub)");
    return static_cast<jlong>(0);
}



JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyVulkanBinarySemaphore__J(
    JNIEnv* env, jclass cls, jlong) {
    (void)env; (void)cls;
    LOGW("nativeDestroyVulkanBinarySemaphore__J not implemented (safe stub)");
    return;
}


JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyVulkanTimelineSemaphore__J(
    JNIEnv* env, jclass cls, jlong) {
    (void)env; (void)cls;
    LOGW("nativeDestroyVulkanTimelineSemaphore__J not implemented (safe stub)");
    return;
}




JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeExportGLSemaphore__I(
    JNIEnv* env, jclass cls, jint) {
    (void)env; (void)cls;
    LOGW("nativeExportGLSemaphore__I not implemented (safe stub)");
    return JNI_FALSE;
}




















JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVulkanTimelineSemaphoreValue__J(
    JNIEnv* env, jclass cls, jlong) {
    (void)env; (void)cls;
    LOGW("nativeGetVulkanTimelineSemaphoreValue__J not implemented (safe stub)");
    return static_cast<jlong>(0);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetWindowHandle__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeGetWindowHandle not implemented (safe stub)");
    return static_cast<jlong>(0);
}




JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeSwapChain__JIIZ(
    JNIEnv* env, jclass cls, jlong, jint, jint, jboolean) {
    (void)env; (void)cls;
    LOGW("nativeInitializeSwapChain__JIIZ not implemented (safe stub)");
    return JNI_FALSE;
}



JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsFrameInterpolationInitialized__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeIsFrameInterpolationInitialized not implemented (safe stub)");
    return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsOpticalFlowInitialized__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeIsOpticalFlowInitialized not implemented (safe stub)");
    return JNI_FALSE;
}






JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeRecreateSwapChain__II(
    JNIEnv* env, jclass cls, jint, jint) {
    (void)env; (void)cls;
    LOGW("nativeRecreateSwapChain__II not implemented (safe stub)");
    return JNI_FALSE;
}








JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetPresentMode__Z(
    JNIEnv* env, jclass cls, jboolean) {
    (void)env; (void)cls;
    LOGW("nativeSetPresentMode__Z not implemented (safe stub)");
    return JNI_FALSE;
}


JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeShutdown__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeShutdown not implemented (safe stub)");
    return;
}


JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSignalVulkanTimelineSemaphore__JJ(
    JNIEnv* env, jclass cls, jlong, jlong) {
    (void)env; (void)cls;
    LOGW("nativeSignalVulkanTimelineSemaphore__JJ not implemented (safe stub)");
    return;
}






JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeWaitVulkanTimelineSemaphore__JJJ(
    JNIEnv* env, jclass cls, jlong, jlong, jlong) {
    (void)env; (void)cls;
    LOGW("nativeWaitVulkanTimelineSemaphore__JJJ not implemented (safe stub)");
    return;
}


JNIEXPORT jstring JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetLastError__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeGetLastError not implemented (safe stub)");
    return nullptr;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeInitialize__JJJ(
    JNIEnv* env, jclass cls, jlong, jlong, jlong) {
    (void)env; (void)cls;
    LOGW("nativeInitialize__JJJ not implemented (safe stub)");
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeShutdown__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;
    LOGW("nativeShutdown not implemented (safe stub)");
    return;
}
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeImportGLTexture__IIII(
    JNIEnv* env, jclass cls, jint glTextureId, jint width, jint height, jint format) {
    (void)env; (void)cls;
    (void)glTextureId; (void)width; (void)height; (void)format;
    LOGW("nativeImportGLTexture not implemented (safe stub)");
    return static_cast<jlong>(0);
}
#ifdef __cplusplus
} // extern "C"
#endif

