/**
 * fsr1_sdk_impl.cpp
 *
 * FSR 1.0 implementation using official AMD FidelityFX SDK.
 * JNI signatures match Java FSR1Native declarations exactly.
 */

#include <jni.h>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <atomic>
#include <vulkan/vulkan.h>
#include "FidelityFX/host/ffx_fsr1.h"
#include "FidelityFX/host/ffx_interface.h"
#include "FidelityFX/host/backends/vk/ffx_vk.h"
#include "fsr3_globals.h"
#include "vulkan_handle_guard.h"
#include "fsr_log.h"

#ifdef _WIN32
#define LOGI(fmt, ...) do { char _buf[512]; snprintf(_buf, sizeof(_buf), "[FSR1-SDK] " fmt "\n", ##__VA_ARGS__); OutputDebugStringA(_buf); } while(0)
#define LOGW(fmt, ...) do { char _buf[512]; snprintf(_buf, sizeof(_buf), "[FSR1-SDK WARN] " fmt "\n", ##__VA_ARGS__); OutputDebugStringA(_buf); } while(0)
#define LOGE(fmt, ...) do { char _buf[512]; snprintf(_buf, sizeof(_buf), "[FSR1-SDK ERROR] " fmt "\n", ##__VA_ARGS__); OutputDebugStringA(_buf); } while(0)
#else
#define LOGI(fmt, ...) FSR_LOG_INFO("[FSR1-SDK] " fmt "", ##__VA_ARGS__)
#define LOGW(fmt, ...) FSR_LOG_INFO("[FSR1-SDK WARN] " fmt "", ##__VA_ARGS__)
#define LOGE(fmt, ...) FSR_LOG_INFO("[FSR1-SDK ERROR] " fmt "", ##__VA_ARGS__)
#endif

namespace {

struct FSR1SDKContext {
    FfxFsr1Context context;
    FfxInterface backendInterface;
    VkDeviceContext vkDeviceContext;
    void* scratchBuffer;
    size_t scratchBufferSize;
    bool initialized;
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float sharpness;

    FSR1SDKContext() : scratchBuffer(nullptr), scratchBufferSize(0), initialized(false),
                       renderWidth(0), renderHeight(0), outputWidth(0), outputHeight(0),
                       sharpness(0.5f) {
        memset(&context, 0, sizeof(context));
        memset(&backendInterface, 0, sizeof(backendInterface));
        memset(&vkDeviceContext, 0, sizeof(vkDeviceContext));
    }
};

FSR1SDKContext g_fsr1Context;
std::mutex g_fsr1Mutex;

FfxSurfaceFormat vkFormatToFfx(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM: return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_SRGB: return FFX_SURFACE_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_R32_SFLOAT: return FFX_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_R16_SFLOAT: return FFX_SURFACE_FORMAT_R16_FLOAT;
        case VK_FORMAT_R8_UNORM: return FFX_SURFACE_FORMAT_R8_UNORM;
        default: return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    }
}

FfxResource createFfxResource(VkImage image, VkFormat format, uint32_t width, uint32_t height,
                               FfxResourceStates state, const wchar_t* name) {
    FfxResourceDescription desc{};
    desc.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    desc.format = vkFormatToFfx(format);
    desc.width = width;
    desc.height = height;
    desc.depth = 1;
    desc.mipCount = 1;
    desc.flags = FFX_RESOURCE_FLAGS_NONE;
    desc.usage = (state == FFX_RESOURCE_STATE_UNORDERED_ACCESS) ? FFX_RESOURCE_USAGE_UAV : FFX_RESOURCE_USAGE_READ_ONLY;
    return ffxGetResourceVK(reinterpret_cast<void*>(image), desc, const_cast<wchar_t*>(name), state);
}

} // anonymous namespace

// ============================================================================
// JNI methods matching FSR1Native.java declarations exactly
// ============================================================================

extern "C" {

// FSR1Native.nativeInitialize(int renderWidth, int renderHeight, int outputWidth, int outputHeight, float sharpness)
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR1Native_nativeInitialize__IIIIF(
    JNIEnv* env, jclass clazz,
    jint renderWidth, jint renderHeight,
    jint outputWidth, jint outputHeight,
    jfloat sharpness)
{
    std::lock_guard<std::mutex> lock(g_fsr1Mutex);

    LOGI("[nativeInitialize] render=%dx%d output=%dx%d sharpness=%.2f",
         renderWidth, renderHeight, outputWidth, outputHeight, sharpness);

    if (g_fsr1Context.initialized) {
        ffxFsr1ContextDestroy(&g_fsr1Context.context);
        g_fsr1Context.initialized = false;
    }

    VkDevice device = vulkan_handle_guard::SafeGetVkDevice();
    VkPhysicalDevice physicalDevice = vulkan_handle_guard::SafeGetVkPhysicalDevice();
    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        LOGE("[nativeInitialize] Vulkan device not initialized");
        return JNI_FALSE;
    }

    g_fsr1Context.vkDeviceContext.vkDevice = device;
    g_fsr1Context.vkDeviceContext.vkPhysicalDevice = physicalDevice;
    g_fsr1Context.vkDeviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

    size_t scratchSize = ffxGetScratchMemorySizeVK(physicalDevice, FFX_FSR1_CONTEXT_COUNT);
    g_fsr1Context.scratchBuffer = malloc(scratchSize);
    if (!g_fsr1Context.scratchBuffer) {
        LOGE("[nativeInitialize] Failed to allocate scratch buffer");
        return JNI_FALSE;
    }
    g_fsr1Context.scratchBufferSize = scratchSize;

    FfxErrorCode result = ffxGetInterfaceVK(
        &g_fsr1Context.backendInterface,
        ffxGetDeviceVK(&g_fsr1Context.vkDeviceContext),
        g_fsr1Context.scratchBuffer, scratchSize, FFX_FSR1_CONTEXT_COUNT);

    if (result != FFX_OK) {
        LOGE("[nativeInitialize] ffxGetInterfaceVK failed: %d", result);
        free(g_fsr1Context.scratchBuffer);
        g_fsr1Context.scratchBuffer = nullptr;
        return JNI_FALSE;
    }

    FfxFsr1ContextDescription desc{};
    desc.flags = FFX_FSR1_ENABLE_RCAS | FFX_FSR1_ENABLE_SRGB_CONVERSIONS;
    desc.outputFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    desc.maxRenderSize.width = static_cast<uint32_t>(renderWidth);
    desc.maxRenderSize.height = static_cast<uint32_t>(renderHeight);
    desc.displaySize.width = static_cast<uint32_t>(outputWidth);
    desc.displaySize.height = static_cast<uint32_t>(outputHeight);
    desc.backendInterface = g_fsr1Context.backendInterface;

    result = ffxFsr1ContextCreate(&g_fsr1Context.context, &desc);
    if (result != FFX_OK) {
        LOGE("[nativeInitialize] ffxFsr1ContextCreate failed: %d", result);
        free(g_fsr1Context.scratchBuffer);
        g_fsr1Context.scratchBuffer = nullptr;
        return JNI_FALSE;
    }

    g_fsr1Context.renderWidth = static_cast<uint32_t>(renderWidth);
    g_fsr1Context.renderHeight = static_cast<uint32_t>(renderHeight);
    g_fsr1Context.outputWidth = static_cast<uint32_t>(outputWidth);
    g_fsr1Context.outputHeight = static_cast<uint32_t>(outputHeight);
    g_fsr1Context.sharpness = sharpness;
    g_fsr1Context.initialized = true;

    LOGI("[nativeInitialize] FSR 1.0 initialized via FFX SDK");
    return JNI_TRUE;
}

// FSR1Native.nativeCleanup()
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR1Native_nativeCleanup__(
    JNIEnv* env, jclass clazz)
{
    std::lock_guard<std::mutex> lock(g_fsr1Mutex);
    if (!g_fsr1Context.initialized) return;

    ffxFsr1ContextDestroy(&g_fsr1Context.context);
    if (g_fsr1Context.scratchBuffer) {
        free(g_fsr1Context.scratchBuffer);
        g_fsr1Context.scratchBuffer = nullptr;
    }
    g_fsr1Context.initialized = false;
    LOGI("[nativeCleanup] FSR 1.0 cleaned up");
}

// FSR1Native.nativeUpscaleFSR1(long inputTexture, long outputTexture, int srcWidth, int srcHeight, int dstWidth, int dstHeight, float sharpness)
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleFSR1(
    JNIEnv* env, jclass clazz,
    jlong inputTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight,
    jint dstWidth, jint dstHeight,
    jfloat sharpness)
{
    std::lock_guard<std::mutex> lock(g_fsr1Mutex);
    if (!g_fsr1Context.initialized) {
        LOGE("[nativeUpscaleFSR1] Not initialized");
        return JNI_FALSE;
    }

    FfxResource colorResource = createFfxResource(
        reinterpret_cast<VkImage>(inputTexture), VK_FORMAT_R8G8B8A8_UNORM,
        static_cast<uint32_t>(srcWidth), static_cast<uint32_t>(srcHeight),
        FFX_RESOURCE_STATE_COMPUTE_READ, L"FSR1_Input");

    FfxResource outputResource = createFfxResource(
        reinterpret_cast<VkImage>(outputTexture), VK_FORMAT_R8G8B8A8_UNORM,
        static_cast<uint32_t>(dstWidth), static_cast<uint32_t>(dstHeight),
        FFX_RESOURCE_STATE_UNORDERED_ACCESS, L"FSR1_Output");

    FfxFsr1DispatchDescription dispatchDesc{};
    dispatchDesc.commandList = VK_NULL_HANDLE;
    dispatchDesc.color = colorResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.renderSize.width = static_cast<uint32_t>(srcWidth);
    dispatchDesc.renderSize.height = static_cast<uint32_t>(srcHeight);
    dispatchDesc.enableSharpening = (sharpness > 0.0f);
    dispatchDesc.sharpness = sharpness;

    FfxErrorCode result = ffxFsr1ContextDispatch(&g_fsr1Context.context, &dispatchDesc);
    if (result != FFX_OK) {
        LOGE("[nativeUpscaleFSR1] ffxFsr1ContextDispatch failed: %d", result);
        return JNI_FALSE;
    }

    return JNI_TRUE;
}

// FSR1Native.nativeUpscaleBilinear(long inputTexture, long outputTexture, int srcWidth, int srcHeight, int dstWidth, int dstHeight)
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleBilinear(
    JNIEnv* env, jclass clazz,
    jlong inputTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight,
    jint dstWidth, jint dstHeight)
{
    // Bilinear upscaling is a simple fallback - use FSR1 with zero sharpness
    return Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleFSR1(
        env, clazz, inputTexture, outputTexture,
        srcWidth, srcHeight, dstWidth, dstHeight, 0.0f);
}

// FSR1Native.nativeCopyTexture(long inputTexture, long outputTexture, int width, int height)
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR1Native_nativeCopyTexture(
    JNIEnv* env, jclass clazz,
    jlong inputTexture, jlong outputTexture,
    jint width, jint height)
{
    // Texture copy - use FSR1 with native resolution
    return Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleFSR1(
        env, clazz, inputTexture, outputTexture,
        width, height, width, height, 0.0f);
}

// FSR1Native.nativeUpscaleOpenGL(long inputTexture, long outputTexture, int srcWidth, int srcHeight, int dstWidth, int dstHeight, float sharpness)
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeUpscaleOpenGL(
    JNIEnv* env, jclass clazz,
    jlong inputTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight,
    jint dstWidth, jint dstHeight,
    jfloat sharpness)
{
    // OpenGL upscaling delegates to the same Vulkan-based implementation
    return Java_com_framegeneration_fsr3_FSR1Native_nativeUpscaleFSR1(
        env, clazz, inputTexture, outputTexture,
        srcWidth, srcHeight, dstWidth, dstHeight, sharpness);
}

// FSR1Native.nativeCopyTextureOpenGL(long inputTexture, long outputTexture, int width, int height)
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCopyTextureOpenGL(
    JNIEnv* env, jclass clazz,
    jlong inputTexture, jlong outputTexture,
    jint width, jint height)
{
    return Java_com_framegeneration_fsr3_FSR1Native_nativeCopyTexture(
        env, clazz, inputTexture, outputTexture, width, height);
}

// FSR1Native.nativeCleanupOpenGL()
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupOpenGL(
    JNIEnv* env, jclass clazz)
{
    // OpenGL cleanup delegates to main cleanup
    Java_com_framegeneration_fsr3_FSR1Native_nativeCleanup(env, clazz);
}

} // extern "C"
