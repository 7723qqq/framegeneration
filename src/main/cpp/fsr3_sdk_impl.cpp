/**
 * fsr3_sdk_impl.cpp
 *
 * FSR 3.1 implementation using official AMD FidelityFX SDK 2.2.0.
 * JNI signatures match Java FSR3Native declarations exactly.
 */

#include <jni.h>

// JNI entry points need C linkage for JVM name binding (see fsr_jni_base.h).
#undef JNIEXPORT
#if defined(__cplusplus)
#define JNIEXPORT extern "C" FSR_JNI_API
#else
#define JNIEXPORT FSR_JNI_API
#endif
#if defined(_WIN32)
#define FSR_JNI_API __declspec(dllexport)
#else
#define FSR_JNI_API __attribute__((visibility("default")))
#endif
#include <cstring>
#include <cstdio>
#include <mutex>
#include <atomic>
#include <vulkan/vulkan.h>
#include "FidelityFX/ffx_api.h"
#include "FidelityFX/ffx_api_types.h"
#include "FidelityFX/ffx_upscale.h"
#include <ffx_interface.h>
#include "fsr3_vulkan_helpers_sdk22.h"
#include "fsr3_globals.h"
#include "fsr_log.h"

#ifdef _WIN32
#define LOGI(fmt, ...) do { char _buf[512]; snprintf(_buf, sizeof(_buf), "[FSR3-SDK] " fmt "\n", ##__VA_ARGS__); OutputDebugStringA(_buf); } while(0)
#define LOGW(fmt, ...) do { char _buf[512]; snprintf(_buf, sizeof(_buf), "[FSR3-SDK WARN] " fmt "\n", ##__VA_ARGS__); OutputDebugStringA(_buf); } while(0)
#define LOGE(fmt, ...) do { char _buf[512]; snprintf(_buf, sizeof(_buf), "[FSR3-SDK ERROR] " fmt "\n", ##__VA_ARGS__); OutputDebugStringA(_buf); } while(0)
#else
#define LOGI(fmt, ...) FSR_LOG_INFO("[FSR3-SDK] " fmt "", ##__VA_ARGS__)
#define LOGW(fmt, ...) FSR_LOG_INFO("[FSR3-SDK WARN] " fmt "", ##__VA_ARGS__)
#define LOGE(fmt, ...) FSR_LOG_INFO("[FSR3-SDK ERROR] " fmt "", ##__VA_ARGS__)
#endif

namespace {

struct FSR3SDKContext {
    ffxContext context;
    FfxInterface backendInterface;
    void* scratchBuffer;
    size_t scratchBufferSize;
    bool initialized;
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    float sharpness;
    uint64_t frameIndex;

    FSR3SDKContext() : scratchBuffer(nullptr), scratchBufferSize(0), initialized(false),
                       renderWidth(0), renderHeight(0), displayWidth(0), displayHeight(0),
                       sharpness(0.5f), frameIndex(0) {
        context = nullptr;
        memset(&backendInterface, 0, sizeof(backendInterface));
    }
};

FSR3SDKContext g_fsr3SDKContext;
std::mutex g_fsr3Mutex;

FfxApiSurfaceFormat vkFormatToFfx(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM: return FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_SRGB: return FFX_API_SURFACE_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return FFX_API_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_R32_SFLOAT: return FFX_API_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_R16G16_SFLOAT: return FFX_API_SURFACE_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R8_UNORM: return FFX_API_SURFACE_FORMAT_R8_UNORM;
        case VK_FORMAT_R16_SFLOAT: return FFX_API_SURFACE_FORMAT_R16_FLOAT;
        default: return FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
    }
}

FfxApiResource createFfxApiResource(VkImage image, VkFormat format, uint32_t width, uint32_t height,
                                      FfxApiResourceState state) {
    FfxApiResource resource = {};
    resource.resource = reinterpret_cast<void*>(image);
    resource.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
    resource.description.format = static_cast<uint32_t>(vkFormatToFfx(format));
    resource.description.width = width;
    resource.description.height = height;
    resource.description.depth = 1;
    resource.description.mipCount = 1;
    resource.description.flags = FFX_API_RESOURCE_FLAGS_NONE;
    resource.description.usage = (state == FFX_API_RESOURCE_STATE_UNORDERED_ACCESS) ? FFX_API_RESOURCE_USAGE_UAV : FFX_API_RESOURCE_USAGE_READ_ONLY;
    resource.state = state;
    return resource;
}

} // anonymous namespace

extern "C" {

// FSR3Native.createFSR3Context(long vkInstance, long physicalDevice, long device,
//                              int renderWidth, int renderHeight,
//                              int displayWidth, int displayHeight,
//                              boolean frameGenEnabled)
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createFSR3Context(
    JNIEnv* env, jclass clazz,
    jlong vkInstance, jlong physicalDevice, jlong device,
    jint renderWidth, jint renderHeight,
    jint displayWidth, jint displayHeight,
    jboolean frameGenEnabled)
{
    std::lock_guard<std::mutex> lock(g_fsr3Mutex);

    LOGI("[createFSR3Context] render=%dx%d display=%dx%d frameGen=%d",
         renderWidth, renderHeight, displayWidth, displayHeight, frameGenEnabled);

    if (g_fsr3SDKContext.initialized) {
        LOGW("[createFSR3Context] Already initialized, cleaning up first");
        if (g_fsr3SDKContext.context != nullptr) {
            ffxDestroyContext(g_fsr3SDKContext.context, nullptr);
            g_fsr3SDKContext.context = nullptr;
        }
        if (g_fsr3SDKContext.scratchBuffer) {
            free(g_fsr3SDKContext.scratchBuffer);
            g_fsr3SDKContext.scratchBuffer = nullptr;
        }
        g_fsr3SDKContext.initialized = false;
    }

    VkDevice vkDevice = reinterpret_cast<VkDevice>(device);
    VkPhysicalDevice vkPhysDevice = reinterpret_cast<VkPhysicalDevice>(physicalDevice);

    if (vkDevice == VK_NULL_HANDLE || vkPhysDevice == VK_NULL_HANDLE) {
        LOGE("[createFSR3Context] Invalid Vulkan device handles");
        return 0;
    }

    // Note: SDK 2.2.0 does not provide frame generation in this distribution.
    // Only upscale context is created. FrameGen parameter is ignored.
    (void)frameGenEnabled;

    size_t scratchSize = fsr3::vk::calculateScratchBufferSize(vkPhysDevice, FFX_SDK_DEFAULT_CONTEXT_COUNT);
    g_fsr3SDKContext.scratchBuffer = malloc(scratchSize);
    if (!g_fsr3SDKContext.scratchBuffer) {
        LOGE("[createFSR3Context] Failed to allocate scratch buffer");
        return 0;
    }
    memset(g_fsr3SDKContext.scratchBuffer, 0, scratchSize);

    FfxErrorCode result = fsr3::vk::initInterface(
        &g_fsr3SDKContext.backendInterface,
        vkDevice,
        vkPhysDevice,
        g_fsr3SDKContext.scratchBuffer,
        scratchSize,
        FFX_SDK_DEFAULT_CONTEXT_COUNT);

    if (result != FFX_OK) {
        LOGE("[createFSR3Context] initInterface failed: %d", result);
        free(g_fsr3SDKContext.scratchBuffer);
        g_fsr3SDKContext.scratchBuffer = nullptr;
        return 0;
    }

    // Create FSR upscale context using SDK 2.2.0
    ffxCreateContextDescUpscale desc = {};
    desc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    desc.header.pNext = reinterpret_cast<ffxApiHeader*>(&g_fsr3SDKContext.backendInterface);
    desc.flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE |
                 FFX_UPSCALE_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION |
                 FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;

    desc.maxRenderSize.width = static_cast<uint32_t>(renderWidth);
    desc.maxRenderSize.height = static_cast<uint32_t>(renderHeight);
    desc.maxUpscaleSize.width = static_cast<uint32_t>(displayWidth);
    desc.maxUpscaleSize.height = static_cast<uint32_t>(displayHeight);

    desc.fpMessage = nullptr;

    ffxReturnCode_t rc = ffxCreateContext(
        &g_fsr3SDKContext.context,
        reinterpret_cast<ffxCreateContextDescHeader*>(&desc),
        nullptr);
    if (rc != FFX_API_RETURN_OK) {
        LOGE("[createFSR3Context] ffxCreateContext failed: %d", static_cast<int>(rc));
        free(g_fsr3SDKContext.scratchBuffer);
        g_fsr3SDKContext.scratchBuffer = nullptr;
        return 0;
    }

    g_fsr3SDKContext.renderWidth = static_cast<uint32_t>(renderWidth);
    g_fsr3SDKContext.renderHeight = static_cast<uint32_t>(renderHeight);
    g_fsr3SDKContext.displayWidth = static_cast<uint32_t>(displayWidth);
    g_fsr3SDKContext.displayHeight = static_cast<uint32_t>(displayHeight);
    g_fsr3SDKContext.frameIndex = 0;
    g_fsr3SDKContext.initialized = true;

    LOGI("[createFSR3Context] FSR 3.1 context created via FFX SDK 2.2.0");
    return reinterpret_cast<jlong>(&g_fsr3SDKContext);
}

// FSR3Native.destroyFSR3Context(long contextHandle)
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(
    JNIEnv* env, jclass clazz, jlong contextHandle)
{
    std::lock_guard<std::mutex> lock(g_fsr3Mutex);

    if (!g_fsr3SDKContext.initialized) return;

    if (g_fsr3SDKContext.context != nullptr) {
        ffxDestroyContext(g_fsr3SDKContext.context, nullptr);
        g_fsr3SDKContext.context = nullptr;
    }
    if (g_fsr3SDKContext.scratchBuffer) {
        free(g_fsr3SDKContext.scratchBuffer);
        g_fsr3SDKContext.scratchBuffer = nullptr;
    }
    g_fsr3SDKContext.initialized = false;
    g_fsr3SDKContext.frameIndex = 0;
    LOGI("[destroyFSR3Context] FSR 3.1 context destroyed");
}

// FSR3Native.dispatchFSR3(long contextHandle, long colorTexture, long depthTexture,
//                         long motionVectorTexture, long outputTexture)
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
    JNIEnv* env, jclass clazz,
    jlong contextHandle, jlong colorTexture, jlong depthTexture,
    jlong motionVectorTexture, jlong outputTexture)
{
    std::lock_guard<std::mutex> lock(g_fsr3Mutex);

    if (!g_fsr3SDKContext.initialized) {
        LOGE("[dispatchFSR3] Not initialized");
        return JNI_FALSE;
    }

    FfxApiResource colorResource = createFfxApiResource(
        reinterpret_cast<VkImage>(colorTexture), VK_FORMAT_R8G8B8A8_UNORM,
        g_fsr3SDKContext.renderWidth, g_fsr3SDKContext.renderHeight,
        FFX_API_RESOURCE_STATE_COMPUTE_READ);

    FfxApiResource depthResource = createFfxApiResource(
        reinterpret_cast<VkImage>(depthTexture), VK_FORMAT_R32_SFLOAT,
        g_fsr3SDKContext.renderWidth, g_fsr3SDKContext.renderHeight,
        FFX_API_RESOURCE_STATE_COMPUTE_READ);

    FfxApiResource motionResource = createFfxApiResource(
        reinterpret_cast<VkImage>(motionVectorTexture), VK_FORMAT_R16G16_SFLOAT,
        g_fsr3SDKContext.renderWidth, g_fsr3SDKContext.renderHeight,
        FFX_API_RESOURCE_STATE_COMPUTE_READ);

    FfxApiResource outputResource = createFfxApiResource(
        reinterpret_cast<VkImage>(outputTexture), VK_FORMAT_R8G8B8A8_UNORM,
        g_fsr3SDKContext.displayWidth, g_fsr3SDKContext.displayHeight,
        FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);

    ffxDispatchDescUpscale dispatchDesc = {};
    dispatchDesc.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    dispatchDesc.commandList = nullptr; // GPU work scheduled internally
    dispatchDesc.color = colorResource;
    dispatchDesc.depth = depthResource;
    dispatchDesc.motionVectors = motionResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.jitterOffset.x = 0.0f;
    dispatchDesc.jitterOffset.y = 0.0f;
    dispatchDesc.motionVectorScale.x = 1.0f;
    dispatchDesc.motionVectorScale.y = 1.0f;
    dispatchDesc.renderSize.width = g_fsr3SDKContext.renderWidth;
    dispatchDesc.renderSize.height = g_fsr3SDKContext.renderHeight;
    dispatchDesc.enableSharpening = false;
    dispatchDesc.sharpness = 0.0f;
    dispatchDesc.frameTimeDelta = 16.0f;  // ~60 FPS
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = false;
    dispatchDesc.cameraNear = 0.1f;
    dispatchDesc.cameraFar = 1000.0f;
    dispatchDesc.cameraFovAngleVertical = 70.0f * (3.14159265f / 180.0f);
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    ffxReturnCode_t rc = ffxDispatch(g_fsr3SDKContext.context, &dispatchDesc.header);
    if (rc != FFX_API_RETURN_OK) {
        LOGE("[dispatchFSR3] ffxDispatch failed: %d", static_cast<int>(rc));
        return JNI_FALSE;
    }

    g_fsr3SDKContext.frameIndex++;
    return JNI_TRUE;
}

// FSR3Native.cleanup()
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanup__(
    JNIEnv* env, jclass clazz)
{
    Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(env, clazz, 0);
}

// FSR3Native.cleanupFSR3Native()
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupFSR3Native__(
    JNIEnv* env, jclass clazz)
{
    Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(env, clazz, 0);
}

// FSR3Native.updateFSR3ContextDimensions(int renderWidth, int renderHeight, int displayWidth, int displayHeight)
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_updateFSR3ContextDimensions__IIII(
    JNIEnv* env, jclass clazz,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight)
{
    std::lock_guard<std::mutex> lock(g_fsr3Mutex);
    if (g_fsr3SDKContext.initialized) {
        g_fsr3SDKContext.renderWidth = static_cast<uint32_t>(renderWidth);
        g_fsr3SDKContext.renderHeight = static_cast<uint32_t>(renderHeight);
        g_fsr3SDKContext.displayWidth = static_cast<uint32_t>(displayWidth);
        g_fsr3SDKContext.displayHeight = static_cast<uint32_t>(displayHeight);
    }
}

} // extern "C"
