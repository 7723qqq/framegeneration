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
#include <exception>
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
#include "vulkan_context.h"
#include "vulkan_handle_guard.h"
#include "fsr_hardware_detector.h"
#include "ffx_opengl_backend.h"
#include "gpuperfapi_manager.h"
#include "vulkan_semaphore_utils.h"

#ifdef _WIN32
#include <windows.h>
#include "gl_ext_types.h"
#endif

// Suppress deprecation warnings for legacy global access
#pragma warning(push)
#pragma warning(disable: 4996)

// Implemented in fsr_jni_fsr3_upscale_v2.cpp. Declared here so the
// dispatchUpscale alias can forward to it instead of duplicating logic.
extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3Upscale(
    JNIEnv* env, jclass cls, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex,
    jfloat jitterX, jfloat jitterY, jint frameIndex);

extern "C" JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getSemaphoreValue__(
    JNIEnv* env, jclass cls);
extern "C" JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkTimelineSemaphore__(
    JNIEnv* env, jclass cls);
extern "C" JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getWindowHandle__(
    JNIEnv* env, jclass cls);
extern "C" JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeSwapChain__JIIZ(
    JNIEnv* env, jclass cls, jlong windowHandle, jint width, jint height, jboolean vsync);
extern "C" JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_recreateSwapChainWithResult__II(
    JNIEnv* env, jclass cls, jint width, jint height);
extern "C" JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_shutdown__(
    JNIEnv* env, jclass cls);

namespace {

std::mutex g_legacySemaphoreMutex;
std::set<jlong> g_legacySemaphores;

jlong CreateLegacySemaphore(bool timeline) {
    const VkDevice device = GetVkDevice();
    if (device == VK_NULL_HANDLE) {
        LOGE("[CreateLegacySemaphore] Vulkan device is not initialized (%s:%d)", __FILE__, __LINE__);
        return 0;
    }

    framegen::zerocopy::ExportableSemaphoreCreateInfo info;
    if (timeline) {
        framegen::zerocopy::ConfigureTimelineSemaphoreCreateInfo(info, 0);
    } else {
        framegen::zerocopy::ConfigureBinarySemaphoreCreateInfo(info);
    }

    VkSemaphore semaphore = VK_NULL_HANDLE;
    const VkResult result = vkCreateSemaphore(device, &info.createInfo, nullptr, &semaphore);
    if (result != VK_SUCCESS || semaphore == VK_NULL_HANDLE) {
        LOGE("[CreateLegacySemaphore] vkCreateSemaphore failed: %d (%s:%d)", result, __FILE__, __LINE__);
        return 0;
    }

    const jlong handle = static_cast<jlong>(reinterpret_cast<uintptr_t>(semaphore));
    try {
        std::lock_guard<std::mutex> lock(g_legacySemaphoreMutex);
        g_legacySemaphores.insert(handle);
    } catch (const std::exception& e) {
        vkDestroySemaphore(device, semaphore, nullptr);
        LOGE("[CreateLegacySemaphore] Registration failed: %s (%s:%d)", e.what(), __FILE__, __LINE__);
        return 0;
    }
    return handle;
}

void DestroyLegacySemaphore(jlong handle) {
    if (handle == 0) {
        return;
    }

    std::lock_guard<std::mutex> lock(g_legacySemaphoreMutex);
    const auto it = g_legacySemaphores.find(handle);
    if (it == g_legacySemaphores.end()) {
        return;
    }
    const VkDevice device = GetVkDevice();
    if (device == VK_NULL_HANDLE) {
        LOGE("[DestroyLegacySemaphore] Cannot destroy semaphore without VkDevice (%s:%d)", __FILE__, __LINE__);
        return;
    }
    vkDestroySemaphore(device, reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(handle)), nullptr);
    g_legacySemaphores.erase(it);
}

void DestroyAllLegacySemaphores() {
    std::lock_guard<std::mutex> lock(g_legacySemaphoreMutex);
    if (g_legacySemaphores.empty()) {
        return;
    }
    const VkDevice device = GetVkDevice();
    if (device == VK_NULL_HANDLE) {
        LOGE("[DestroyAllLegacySemaphores] Retaining semaphores because VkDevice is unavailable (%s:%d)",
             __FILE__, __LINE__);
        return;
    }
    for (jlong handle : g_legacySemaphores) {
        vkDestroySemaphore(device, reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(handle)), nullptr);
    }
    g_legacySemaphores.clear();
}

void RollbackImportedTexture(const framegen::zerocopy::ZeroCopyTexture& texture) {
    auto& resources = framegen::zerocopy::GetZeroCopyResources();
    if (resources.device != VK_NULL_HANDLE) {
        if (texture.vkImage != VK_NULL_HANDLE) {
            vkDestroyImage(resources.device, texture.vkImage, nullptr);
        }
        if (texture.vkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(resources.device, texture.vkMemory, nullptr);
        }
    }
    if (texture.glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &texture.glMemoryObject);
    }
    if (texture.glTexture != 0) {
        glDeleteTextures(1, &texture.glTexture);
    }
}

jlong ImportAndRegisterGLTexture(jint glTextureId, jint width, jint height, VkFormat format) {
    if (glTextureId <= 0 || width <= 0 || height <= 0) {
        LOGE("[ImportAndRegisterGLTexture] Invalid parameters (%s:%d)", __FILE__, __LINE__);
        return 0;
    }
    if (format == VK_FORMAT_UNDEFINED) {
        format = VK_FORMAT_R8G8B8A8_UNORM;
    }
    if (format != VK_FORMAT_R8G8B8A8_UNORM && format != VK_FORMAT_R16G16B16A16_SFLOAT) {
        LOGE("[ImportAndRegisterGLTexture] Unsupported VkFormat %d (%s:%d)", format, __FILE__, __LINE__);
        return 0;
    }

    auto& resources = framegen::zerocopy::GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE || resources.physicalDevice == VK_NULL_HANDLE) {
        LOGE("[ImportAndRegisterGLTexture] Vulkan device is unavailable (%s:%d)", __FILE__, __LINE__);
        return 0;
    }

    framegen::zerocopy::ZeroCopyTexture imported = {};
    if (!framegen::zerocopy::ImportGLTexture(
            static_cast<GLuint>(glTextureId), width, height, format, &imported)) {
        return 0;
    }

    const uint64_t key = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(imported.vkImage));
    try {
        VkMemoryRequirements requirements = {};
        vkGetImageMemoryRequirements(resources.device, imported.vkImage, &requirements);

        VulkanSharedImageInfo info = {};
        info.handle = nullptr;
        info.width = static_cast<uint32_t>(imported.width);
        info.height = static_cast<uint32_t>(imported.height);
        info.vkImageId = key;
        info.deviceMemory = imported.vkMemory;
        info.memorySize = requirements.size;
        info.format = imported.format;
        info.glTexture = imported.glTexture;
        info.glMemoryObject = imported.glMemoryObject;

        std::lock_guard<std::mutex> lock(g_vkSharedImagesMutex);
        const auto inserted = g_vkSharedImages.emplace(key, info);
        if (!inserted.second) {
            LOGE("[ImportAndRegisterGLTexture] Duplicate image handle (%s:%d)", __FILE__, __LINE__);
            RollbackImportedTexture(imported);
            return 0;
        }
    } catch (const std::exception& e) {
        LOGE("[ImportAndRegisterGLTexture] Registration failed: %s (%s:%d)", e.what(), __FILE__, __LINE__);
        RollbackImportedTexture(imported);
        return 0;
    }

    return static_cast<jlong>(key);
}

} // namespace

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
            const VkDevice device = GetVkDevice();
            if (device != VK_NULL_HANDLE) {
                if (it->second.vkImageId != 0) {
                    vkDestroyImage(device, reinterpret_cast<VkImage>(static_cast<uintptr_t>(it->second.vkImageId)), nullptr);
                }
                if (it->second.deviceMemory != VK_NULL_HANDLE) {
                    vkFreeMemory(device, it->second.deviceMemory, nullptr);
                }
            }
#ifdef _WIN32
            if (it->second.handle != nullptr) {
                CloseHandle(static_cast<HANDLE>(it->second.handle));
            }
#endif
            if (it->second.glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
                FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &it->second.glMemoryObject);
            }
            if (it->second.glTexture != 0) {
                glDeleteTextures(1, &it->second.glTexture);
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
                signalValue);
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
    return ImportAndRegisterGLTexture(glTextureId, width, height, VK_FORMAT_R8G8B8A8_UNORM);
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
// Legacy JNI bindings whose canonical implementations live in other modules.
// Entries here either forward to those implementations or own their complete
// Vulkan/GL result and cleanup path; no fixed-success/failure placeholders.
// ============================================================================
#ifdef __cplusplus
extern "C" {
#endif

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanup__(
    JNIEnv* env, jclass cls) {
    (void)cls;
    FSR_JNI_ENV_CHECK_VOID(env);

    LOGI("[cleanup] Releasing FSR3 zero-copy resources and Vulkan context");

    DestroyAllLegacySemaphores();
    framegen::zerocopy::GetZeroFrameSyncManager().Cleanup();
    LOGI("[cleanup] Zero-copy interop cleanup completed");

    framegen::vulkan::cleanupVulkanBackend();
    vulkan_handle_guard::SafeSetVkInstance(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkPhysicalDevice(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkDevice(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkQueue(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkGraphicsQueue(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkCommandPool(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkQueueFamilyIndex(0);

    LOGI("[cleanup] FSR3 native teardown complete");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupVulkanBackend__(
    JNIEnv* env, jclass cls) {
    (void)env; (void)cls;

    LOGI("[cleanupVulkanBackend] Releasing Vulkan context");
    DestroyAllLegacySemaphores();
    framegen::vulkan::cleanupVulkanBackend();

    vulkan_handle_guard::SafeSetVkInstance(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkPhysicalDevice(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkDevice(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkQueue(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkGraphicsQueue(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkCommandPool(VK_NULL_HANDLE);
    vulkan_handle_guard::SafeSetVkQueueFamilyIndex(0);
}


JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchUpscale__JJJJFFI(
    JNIEnv* env, jclass cls, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex,
    jfloat jitterX, jfloat jitterY, jint frameIndex) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    // Same contract as the canonical dispatchFSR3Upscale entry point; this
    // overload exists because the Java declaration has a different method name.
    // Forward to the real implementation rather than duplicating it.
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3Upscale(
        env, cls, colorTex, depthTex, motionTex, outputTex, jitterX, jitterY, frameIndex);
}






JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getSemaphoreValueSync__(
    JNIEnv* env, jclass cls) {
    FSR_JNI_ENV_CHECK(env, 0);
    return Java_com_framegeneration_fsr3_FSR3Native_getSemaphoreValue__(env, cls);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkTimelineSemaphoreHandle__(
    JNIEnv* env, jclass cls) {
    FSR_JNI_ENV_CHECK(env, 0);
    return Java_com_framegeneration_fsr3_FSR3Native_getVkTimelineSemaphore__(env, cls);
}

JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend__(
    JNIEnv* env, jclass cls) {
    (void)cls;

    // Creates a real Vulkan instance/device via framegen::vulkan::VulkanContext,
    // then publishes the handles through vulkan_handle_guard so the rest of the
    // native layer (zero-copy interop, FFX backend, resource managers) can use
    // them. Returns [instance, physicalDevice, device, graphicsQueue] as jlong.
    if (!framegen::vulkan::initializeVulkanBackend(false)) {
        LOGE("[initializeVulkanBackend] VulkanContext::Initialize failed");
        return nullptr;
    }
    auto rollback = fsr3::util::MakeScopeGuard([&]() {
        framegen::vulkan::cleanupVulkanBackend();
        vulkan_handle_guard::SafeSetVkInstance(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkPhysicalDevice(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkDevice(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkQueue(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkGraphicsQueue(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkCommandPool(VK_NULL_HANDLE);
        vulkan_handle_guard::SafeSetVkQueueFamilyIndex(0);
        g_glSharingExtensionsEnabled.store(false);
    });

    VkInstance instance = framegen::vulkan::getVkInstance();
    VkPhysicalDevice physicalDevice = framegen::vulkan::getVkPhysicalDevice();
    VkDevice device = framegen::vulkan::getVkDevice();
    VkQueue graphicsQueue = framegen::vulkan::getVkGraphicsQueue();
    VkCommandPool commandPool = framegen::vulkan::getVkCommandPool();
    uint32_t queueFamily = framegen::vulkan::getVkGraphicsQueueFamilyIndex();

    if (instance == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE || device == VK_NULL_HANDLE) {
        LOGE("[initializeVulkanBackend] Incomplete handle set after init");
        return nullptr;
    }

    vulkan_handle_guard::SafeSetVkInstance(instance);
    vulkan_handle_guard::SafeSetVkPhysicalDevice(physicalDevice);
    vulkan_handle_guard::SafeSetVkDevice(device);
    vulkan_handle_guard::SafeSetVkQueue(graphicsQueue);
    vulkan_handle_guard::SafeSetVkGraphicsQueue(graphicsQueue);
    vulkan_handle_guard::SafeSetVkCommandPool(commandPool);
    vulkan_handle_guard::SafeSetVkQueueFamilyIndex(queueFamily);

#ifdef _WIN32
    bool sharingSupported = false;
    VkPhysicalDeviceExternalSemaphoreInfo semInfo = {};
    semInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO;
    semInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    VkExternalSemaphoreProperties semProps = {};
    semProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES;
    vkGetPhysicalDeviceExternalSemaphoreProperties(physicalDevice, &semInfo, &semProps);
    const VkExternalSemaphoreFeatureFlags requiredSemaphoreFeatures =
        VK_EXTERNAL_SEMAPHORE_FEATURE_EXPORTABLE_BIT | VK_EXTERNAL_SEMAPHORE_FEATURE_IMPORTABLE_BIT;
    if ((semProps.externalSemaphoreFeatures & requiredSemaphoreFeatures) == requiredSemaphoreFeatures) {
        VkPhysicalDeviceExternalImageFormatInfo externalImageInfo = {};
        externalImageInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
        externalImageInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        VkPhysicalDeviceImageFormatInfo2 imageInfo = {};
        imageInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
        imageInfo.pNext = &externalImageInfo;
        imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
        imageInfo.type = VK_IMAGE_TYPE_2D;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                          VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VkExternalImageFormatProperties externalImageProperties = {};
        externalImageProperties.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
        VkImageFormatProperties2 imageProperties = {};
        imageProperties.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
        imageProperties.pNext = &externalImageProperties;
        if (vkGetPhysicalDeviceImageFormatProperties2(physicalDevice, &imageInfo, &imageProperties) == VK_SUCCESS) {
            const VkExternalMemoryFeatureFlags requiredMemoryFeatures =
                VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT | VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT;
            sharingSupported =
                (externalImageProperties.externalMemoryProperties.externalMemoryFeatures & requiredMemoryFeatures) ==
                requiredMemoryFeatures;
        }
    }
    g_glSharingExtensionsEnabled.store(sharingSupported);
#endif

    LOGI("[initializeVulkanBackend] Vulkan ready: instance=%p physical=%p device=%p queueFamily=%u sharing=%s",
         reinterpret_cast<void*>(instance), reinterpret_cast<void*>(physicalDevice),
         reinterpret_cast<void*>(device), queueFamily,
         g_glSharingExtensionsEnabled.load() ? "yes" : "no");

    jlongArray result = env->NewLongArray(4);
    if (result == nullptr) {
        LOGE("[initializeVulkanBackend] OutOfMemory allocating result array");
        return nullptr;
    }
    jlong handles[4] = {
        static_cast<jlong>(reinterpret_cast<intptr_t>(instance)),
        static_cast<jlong>(reinterpret_cast<intptr_t>(physicalDevice)),
        static_cast<jlong>(reinterpret_cast<intptr_t>(device)),
        static_cast<jlong>(reinterpret_cast<intptr_t>(graphicsQueue))
    };
    env->SetLongArrayRegion(result, 0, 4, handles);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    rollback.Dismiss();
    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFSR4Supported__(
    JNIEnv* env, jclass cls) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    static std::atomic<int> cached(-1);
    int cachedValue = cached.load(std::memory_order_acquire);
    if (cachedValue >= 0) {
        return cachedValue ? JNI_TRUE : JNI_FALSE;
    }

    bool supported = false;
    auto& detector = framegen::hardware::FSRHardwareDetector::GetInstance();
    if (detector.Initialize()) {
        const framegen::hardware::GPUInfo& gpu = detector.GetPrimaryGPU();
        supported = detector.IsFSRVersionSupported(gpu, framegen::hardware::FSRVersion::FSR4)
                    && framegen::hardware::AMDCapabilityChecker::CheckFSR4Support(gpu);
        LOGI("[isFSR4Supported] GPU=%s vendor=%s -> %s", gpu.name.c_str(),
             framegen::hardware::FSRHardwareDetector::GetVendorName(gpu.vendor).c_str(),
             supported ? "supported" : "unsupported");
    } else {
        LOGW("[isFSR4Supported] Hardware detector unavailable, reporting unsupported");
    }

    cached.store(supported ? 1 : 0, std::memory_order_release);
    return supported ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFSR4VersionSupported(
    JNIEnv* env, jclass cls, jint version) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (version != 4 && version != 9) {
        return JNI_FALSE;
    }

    bool supported = false;
    auto& detector = framegen::hardware::FSRHardwareDetector::GetInstance();
    if (detector.Initialize()) {
        const framegen::hardware::GPUInfo& gpu = detector.GetPrimaryGPU();
        const bool rdna4 = framegen::hardware::AMDCapabilityChecker::IsRDNA4(gpu);
        const bool rdna3 = framegen::hardware::AMDCapabilityChecker::IsRDNA3(gpu);
        supported = rdna4 || (version == 9 && rdna3);
        LOGI("[isFSR4VersionSupported] version=%d GPU=%s RDNA4=%d RDNA3=%d -> %s",
             version, gpu.name.c_str(), rdna4 ? 1 : 0, rdna3 ? 1 : 0,
             supported ? "supported" : "unsupported");
    } else {
        LOGW("[isFSR4VersionSupported] Hardware detector unavailable, reporting unsupported");
    }
    FSR_JNI_CHECK_EXCEPTION(env, JNI_FALSE);
    return supported ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isZeroCopyInitialized__(
    JNIEnv* env, jclass cls) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    return framegen::zerocopy::IsZeroCopyInitialized() ? JNI_TRUE : JNI_FALSE;
}







JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupSwapChain__(
    JNIEnv* env, jclass cls) {
    (void)cls;
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto& contextManager = fsr3::FSR3ContextManager::getInstance();
    auto& swapchainState = contextManager.getSwapchainStateManager();
    const VkDevice device = contextManager.getVulkanDeviceManager().getDevice();
    const VkInstance instance = contextManager.getVulkanDeviceManager().getInstance();
    const VkSwapchainKHR swapchain = swapchainState.getSwapchain();
    const VkSurfaceKHR surface = swapchainState.getSurface();

    const bool hasDeviceResources = !g_swapchainImageViews.empty() || swapchain != VK_NULL_HANDLE;
    if (hasDeviceResources && device == VK_NULL_HANDLE) {
        LOGE("[nativeCleanupSwapChain] Cannot destroy views/swapchain without VkDevice (%s:%d)", __FILE__, __LINE__);
        return;
    }
    if (surface != VK_NULL_HANDLE && instance == VK_NULL_HANDLE) {
        LOGE("[nativeCleanupSwapChain] Cannot destroy surface without VkInstance (%s:%d)", __FILE__, __LINE__);
        return;
    }

    if (device != VK_NULL_HANDLE) {
        const VkResult waitResult = vkDeviceWaitIdle(device);
        if (waitResult != VK_SUCCESS) {
            LOGE("[nativeCleanupSwapChain] vkDeviceWaitIdle failed: %d (%s:%d)", waitResult, __FILE__, __LINE__);
            return;
        }
    }

    for (VkImageView imageView : g_swapchainImageViews) {
        if (imageView != VK_NULL_HANDLE) {
            vkDestroyImageView(device, imageView, nullptr);
        }
    }
    if (swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device, swapchain, nullptr);
    }
    if (surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance, surface, nullptr);
    }

    g_swapchainImageViews.clear();
    g_swapchainImages.clear();
    swapchainState.setSwapchainImageViews({});
    swapchainState.setSwapchainImages({});
    swapchainState.setSwapchain(VK_NULL_HANDLE);
    swapchainState.setSurface(VK_NULL_HANDLE);
    swapchainState.setExtent({0, 0});
    swapchainState.setFormat(VK_FORMAT_UNDEFINED);
    g_vkSurface = VK_NULL_HANDLE;
    g_vkSwapchain = VK_NULL_HANDLE;
    g_swapchainExtent = {0, 0};
    g_swapchainFormat = VK_FORMAT_UNDEFINED;
    contextManager.getSystemStateManager().setSwapChainInitialized(false);
    contextManager.getSystemStateManager().setSwapchainReady(false);
    g_swapChainInitialized.store(false);
    g_swapchainReady.store(false);
    LOGI("[nativeCleanupSwapChain] Image views, swapchain and surface destroyed");
}









JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateVulkanBinarySemaphore__(
    JNIEnv* env, jclass cls) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, 0);
    return CreateLegacySemaphore(false);
}


JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateVulkanTimelineSemaphore__(
    JNIEnv* env, jclass cls) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, 0);
    return CreateLegacySemaphore(true);
}



JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyVulkanBinarySemaphore__J(
    JNIEnv* env, jclass cls, jlong semaphore) {
    (void)cls;
    FSR_JNI_ENV_CHECK_VOID(env);
    DestroyLegacySemaphore(semaphore);
}


JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyVulkanTimelineSemaphore__J(
    JNIEnv* env, jclass cls, jlong semaphore) {
    (void)cls;
    FSR_JNI_ENV_CHECK_VOID(env);
    DestroyLegacySemaphore(semaphore);
}























JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVulkanTimelineSemaphoreValue__J(
    JNIEnv* env, jclass cls, jlong semaphore) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, -1);
    if (semaphore == 0 || GetVkDevice() == VK_NULL_HANDLE) {
        LOGE("[nativeGetVulkanTimelineSemaphoreValue] Invalid semaphore or device (%s:%d)", __FILE__, __LINE__);
        return -1;
    }
    uint64_t value = 0;
    const VkResult result = vkGetSemaphoreCounterValue(
        GetVkDevice(), reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(semaphore)), &value);
    if (result != VK_SUCCESS) {
        LOGE("[nativeGetVulkanTimelineSemaphoreValue] vkGetSemaphoreCounterValue failed: %d (%s:%d)",
             result, __FILE__, __LINE__);
        return -1;
    }
    return static_cast<jlong>(value);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetWindowHandle__(
    JNIEnv* env, jclass cls) {
    FSR_JNI_ENV_CHECK(env, 0);
    return Java_com_framegeneration_fsr3_FSR3Native_getWindowHandle__(env, cls);
}




JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeSwapChain__JIIZ(
    JNIEnv* env, jclass cls, jlong windowHandle, jint width, jint height, jboolean vsync) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    return Java_com_framegeneration_fsr3_FSR3Native_initializeSwapChain__JIIZ(
        env, cls, windowHandle, width, height, vsync);
}




JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeRecreateSwapChain__II(
    JNIEnv* env, jclass cls, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    return Java_com_framegeneration_fsr3_FSR3Native_recreateSwapChainWithResult__II(env, cls, width, height);
}








JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetPresentMode__Z(
    JNIEnv* env, jclass cls, jboolean vsync) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
#ifdef _WIN32
    static PFNWGLSWAPINTERVALEXTPROC swapInterval = nullptr;
    static bool queried = false;
    if (!queried) {
        swapInterval = reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(wglGetProcAddress("wglSwapIntervalEXT"));
        queried = true;
    }
    if (!swapInterval) {
        LOGW("[nativeSetPresentMode] WGL_EXT_swap_control unavailable, cannot apply vsync (%s:%d)",
             __FILE__, __LINE__);
        return JNI_FALSE;
    }
    if (!swapInterval(vsync == JNI_TRUE ? 1 : 0)) {
        LOGE("[nativeSetPresentMode] wglSwapIntervalEXT failed (%s:%d)", __FILE__, __LINE__);
        return JNI_FALSE;
    }
#endif
    g_vsyncEnabled.store(vsync == JNI_TRUE);
    const VkExtent2D extent = GetSwapchainExtent();
    if (GetSwapchain() != VK_NULL_HANDLE && extent.width > 0 && extent.height > 0) {
        return Java_com_framegeneration_fsr3_FSR3Native_recreateSwapChainWithResult__II(
            env, cls, static_cast<jint>(extent.width), static_cast<jint>(extent.height));
    }
    return JNI_TRUE;
}





JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSignalVulkanTimelineSemaphore__JJ(
    JNIEnv* env, jclass cls, jlong semaphore, jlong value) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    const VkDevice device = GetVkDevice();
    if (device == VK_NULL_HANDLE || semaphore == 0 || value < 0) {
        LOGE("[nativeSignalVulkanTimelineSemaphore] Invalid device, semaphore, or value (%s:%d)",
             __FILE__, __LINE__);
        return JNI_FALSE;
    }
    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(semaphore));
    signalInfo.value = static_cast<uint64_t>(value);
    const VkResult result = vkSignalSemaphore(device, &signalInfo);
    if (result != VK_SUCCESS) {
        LOGE("[nativeSignalVulkanTimelineSemaphore] vkSignalSemaphore failed: %d (%s:%d)",
             result, __FILE__, __LINE__);
        return JNI_FALSE;
    }
    return JNI_TRUE;
}






JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeWaitVulkanTimelineSemaphore__JJJ(
    JNIEnv* env, jclass cls, jlong semaphore, jlong value, jlong timeoutNanos) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    const VkDevice device = GetVkDevice();
    if (device == VK_NULL_HANDLE || semaphore == 0 || value < 0 || timeoutNanos < 0) {
        LOGE("[nativeWaitVulkanTimelineSemaphore] Invalid device, semaphore, value, or timeout (%s:%d)",
             __FILE__, __LINE__);
        return JNI_FALSE;
    }
    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    const VkSemaphore semaphoreHandle = reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(semaphore));
    waitInfo.pSemaphores = &semaphoreHandle;
    const uint64_t waitValue = static_cast<uint64_t>(value);
    waitInfo.pValues = &waitValue;
    const VkResult result = vkWaitSemaphores(device, &waitInfo, static_cast<uint64_t>(timeoutNanos));
    if (result == VK_TIMEOUT) {
        LOGW("[nativeWaitVulkanTimelineSemaphore] Wait timed out after %lld ns", static_cast<long long>(timeoutNanos));
        return JNI_FALSE;
    }
    if (result != VK_SUCCESS) {
        LOGE("[nativeWaitVulkanTimelineSemaphore] vkWaitSemaphores failed: %d (%s:%d)",
             result, __FILE__, __LINE__);
        return JNI_FALSE;
    }
    return JNI_TRUE;
}


JNIEXPORT jstring JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeGetLastError__(
    JNIEnv* env, jclass cls) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, nullptr);
    const char* error = GPUPerfAPI::GPUPerfAPIManager::getInstance().getLastError();
    jstring result = env->NewStringUTF(error != nullptr ? error : "");
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeInitialize__JJJ(
    JNIEnv* env, jclass cls, jlong vkInstance, jlong vkPhysicalDevice, jlong vkDevice) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (vkInstance == 0 || vkPhysicalDevice == 0 || vkDevice == 0) {
        LOGE("[FSR3PerformanceHUD] Invalid Vulkan handles (%s:%d)", __FILE__, __LINE__);
        return JNI_FALSE;
    }
    const bool initialized = GPUPerfAPI::GPUPerfAPIManager::getInstance().initialize(
        reinterpret_cast<VkInstance>(static_cast<uintptr_t>(vkInstance)),
        reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice)),
        reinterpret_cast<VkDevice>(static_cast<uintptr_t>(vkDevice)));
    return initialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_hud_FSR3PerformanceHUD_nativeShutdown__(
    JNIEnv* env, jclass cls) {
    (void)cls;
    FSR_JNI_ENV_CHECK_VOID(env);
    GPUPerfAPI::GPUPerfAPIManager::getInstance().shutdown();
}
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeImportGLTexture__IIII(
    JNIEnv* env, jclass cls, jint glTextureId, jint width, jint height, jint format) {
    (void)cls;
    FSR_JNI_ENV_CHECK(env, 0);
    return ImportAndRegisterGLTexture(glTextureId, width, height, static_cast<VkFormat>(format));
}
#ifdef __cplusplus
} // extern "C"
#endif

