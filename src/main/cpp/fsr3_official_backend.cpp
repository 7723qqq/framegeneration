#ifndef NO_JNI
#include <jni.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <atomic>
#include <memory>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include <vulkan/vulkan.h>

#include "FidelityFX/ffx_api.h"
#include "FidelityFX/ffx_api_types.h"
#include "FidelityFX/ffx_upscale.h"
#include <ffx_interface.h>
#include "fsr3_vulkan_helpers_sdk22.h"
#include "fsr3_constants.h"

#define LOG_TAG "FSR3Official"
#include "fsr_logger.h"

namespace FSR3Official {

static std::atomic<bool> g_initialized{false};
static std::atomic<bool> g_contextCreated{false};
static std::mutex g_contextMutex;

static constexpr size_t MAX_EFFECT_CONTEXTS = 4;

struct FSR3Context {
    ffxContext upscaler;
    FfxInterface backendInterface;
    VkPhysicalDevice physicalDevice;
    VkDevice device;
    uint32_t width;
    uint32_t height;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float sharpness;
    float cameraNear;
    float cameraFar;
    float cameraFov;
    uint32_t flags;
    bool initialized;
    uint32_t effectContextId;
    std::vector<uint8_t> scratchBuffer;

    FSR3Context() : physicalDevice(VK_NULL_HANDLE), device(VK_NULL_HANDLE),
                    width(0), height(0), outputWidth(0), outputHeight(0),
                    sharpness(0.5f), cameraNear(0.1f), cameraFar(1000.0f),
                    cameraFov(1.047f), flags(0), initialized(false), effectContextId(0) {
        upscaler = nullptr;
        memset(&backendInterface, 0, sizeof(backendInterface));
    }
};

static std::unique_ptr<FSR3Context> g_context;

static const char* FfxErrorToString(ffxReturnCode_t error) {
    switch (error) {
        case FFX_API_RETURN_OK: return "FFX_API_RETURN_OK";
        case FFX_API_RETURN_ERROR: return "FFX_API_RETURN_ERROR";
        case FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE: return "FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE";
        case FFX_API_RETURN_ERROR_RUNTIME_ERROR: return "FFX_API_RETURN_ERROR_RUNTIME_ERROR";
        case FFX_API_RETURN_NO_PROVIDER: return "FFX_API_RETURN_NO_PROVIDER";
        case FFX_API_RETURN_ERROR_MEMORY: return "FFX_API_RETURN_ERROR_MEMORY";
        case FFX_API_RETURN_ERROR_PARAMETER: return "FFX_API_RETURN_ERROR_PARAMETER";
        default: return "UNKNOWN_ERROR";
    }
}

static FfxApiUpscaleQualityMode convertQualityMode(int qualityMode) {
    switch (qualityMode) {
        case 0: return FFX_UPSCALE_QUALITY_MODE_ULTRA_PERFORMANCE;
        case 1: return FFX_UPSCALE_QUALITY_MODE_PERFORMANCE;
        case 2: return FFX_UPSCALE_QUALITY_MODE_BALANCED;
        case 3: return FFX_UPSCALE_QUALITY_MODE_QUALITY;
        case 4: return FFX_UPSCALE_QUALITY_MODE_QUALITY;
        default: return FFX_UPSCALE_QUALITY_MODE_QUALITY;
    }
}

static FfxApiSurfaceFormat convertVkFormatToSurfaceFormat(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM: return FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_SRGB: return FFX_API_SURFACE_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_B8G8R8A8_UNORM: return FFX_API_SURFACE_FORMAT_B8G8R8A8_UNORM;
        case VK_FORMAT_B8G8R8A8_SRGB: return FFX_API_SURFACE_FORMAT_B8G8R8A8_SRGB;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return FFX_API_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_R32_SFLOAT: return FFX_API_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_R16_SFLOAT: return FFX_API_SURFACE_FORMAT_R16_FLOAT;
        case VK_FORMAT_R16G16_SFLOAT: return FFX_API_SURFACE_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R32G32_SFLOAT: return FFX_API_SURFACE_FORMAT_R32G32_FLOAT;
        case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return FFX_API_SURFACE_FORMAT_R11G11B10_FLOAT;
        case VK_FORMAT_R16_UINT: return FFX_API_SURFACE_FORMAT_R16_UINT;
        case VK_FORMAT_R32_UINT: return FFX_API_SURFACE_FORMAT_R32_UINT;
        case VK_FORMAT_R8_UNORM: return FFX_API_SURFACE_FORMAT_R8_UNORM;
        case VK_FORMAT_R8G8_UNORM: return FFX_API_SURFACE_FORMAT_R8G8_UNORM;
        case VK_FORMAT_R16_UNORM: return FFX_API_SURFACE_FORMAT_R16_UNORM;
        case VK_FORMAT_R8G8B8A8_SNORM: return FFX_API_SURFACE_FORMAT_R8G8B8A8_SNORM;
        case VK_FORMAT_R16_SNORM: return FFX_API_SURFACE_FORMAT_R16_SNORM;
        case VK_FORMAT_D32_SFLOAT: return FFX_API_SURFACE_FORMAT_R32_FLOAT;
        default: return FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
    }
}

static FfxApiResourceDescription createResourceDescription(
    VkImage image,
    VkFormat format,
    uint32_t width,
    uint32_t height,
    uint32_t depth,
    uint32_t mipCount,
    FfxApiResourceUsage usage) {

    FfxApiResourceDescription desc = {};
    desc.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
    desc.format = static_cast<uint32_t>(convertVkFormatToSurfaceFormat(format));
    desc.width = width;
    desc.height = height;
    desc.depth = depth;
    desc.mipCount = mipCount;
    desc.flags = FFX_API_RESOURCE_FLAGS_NONE;
    desc.usage = usage;
    (void)image;
    return desc;
}

bool initializeFSR3Context(VkDevice device, VkPhysicalDevice physicalDevice,
                           uint32_t width, uint32_t height,
                           uint32_t outputWidth, uint32_t outputHeight,
                           int qualityMode, float sharpness, bool enableAutoExposure) {
    std::lock_guard<std::mutex> lock(g_contextMutex);

    if (g_context && g_context->initialized) {
        LOGW("FSR3 context already initialized");
        return true;
    }

    if (device == VK_NULL_HANDLE) {
        LOGE("Invalid Vulkan device");
        return false;
    }

    if (physicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("Invalid Vulkan physical device");
        return false;
    }

    g_context = std::make_unique<FSR3Context>();
    g_context->device = device;
    g_context->physicalDevice = physicalDevice;
    g_context->width = width;
    g_context->height = height;
    g_context->outputWidth = outputWidth;
    g_context->outputHeight = outputHeight;
    g_context->sharpness = sharpness;

    g_context->flags = 0;
    if (enableAutoExposure) {
        g_context->flags |= FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
    }

    size_t scratchBufferSize = fsr3::vk::calculateScratchBufferSize(physicalDevice, MAX_EFFECT_CONTEXTS);
    if (scratchBufferSize == 0) {
        LOG_ERROR("Failed to get FSR3 scratch buffer size");
        g_context.reset();
        return false;
    }

    g_context->scratchBuffer.resize(scratchBufferSize);
    memset(g_context->scratchBuffer.data(), 0, scratchBufferSize);

    FfxErrorCode error = fsr3::vk::initInterface(
        &g_context->backendInterface,
        device,
        physicalDevice,
        g_context->scratchBuffer.data(),
        scratchBufferSize,
        MAX_EFFECT_CONTEXTS
    );

    if (error != FFX_OK) {
        LOG_ERROR("Failed to initialize FfxInterface: %d", static_cast<int>(error));
        g_context.reset();
        return false;
    }

    LOGI("FfxInterface initialized, scratch buffer: %zu bytes", scratchBufferSize);

    ffxCreateContextDescUpscale desc = {};
    desc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    desc.header.pNext = reinterpret_cast<ffxApiHeader*>(&g_context->backendInterface);
    desc.flags = g_context->flags;
    desc.maxRenderSize.width = width;
    desc.maxRenderSize.height = height;
    desc.maxUpscaleSize.width = outputWidth;
    desc.maxUpscaleSize.height = outputHeight;

    LOG_INFO("Initializing FSR3 (SDK 2.2.0): %dx%d -> %dx%d", width, height, outputWidth, outputHeight);
    LOG_INFO("Quality: %d, Sharpness: %.2f, AutoExposure: %s",
             qualityMode, sharpness, enableAutoExposure ? "enabled" : "disabled");

    ffxReturnCode_t result = ffxCreateContext(
        &g_context->upscaler,
        reinterpret_cast<ffxCreateContextDescHeader*>(&desc),
        nullptr);
    if (result != FFX_API_RETURN_OK) {
        LOG_ERROR("FSR3 context create failed: %s", FfxErrorToString(result));
        g_context.reset();
        return false;
    }

    g_context->initialized = true;
    g_contextCreated = true;
    g_initialized = true;

    LOG_INFO("FSR3 initialized successfully (SDK 2.2.0)");
    return true;
}

bool processFSR3Frame(VkCommandBuffer cmdBuffer,
                      VkImage inputTexture, VkImage outputTexture,
                      VkImageView inputView, VkImageView outputView,
                      uint32_t frameIndex, float jitterX, float jitterY,
                      bool depthInverted, bool depthInfinite,
                      VkFormat inputFormat, VkFormat outputFormat) {
    if (!g_context || !g_context->initialized) {
        LOG_WARN("FSR3 context not initialized");
        return false;
    }

    std::lock_guard<std::mutex> lock(g_contextMutex);

    void* commandList = reinterpret_cast<void*>(cmdBuffer);

    FfxApiResourceDescription colorDesc = createResourceDescription(
        inputTexture, inputFormat, g_context->width, g_context->height, 1, 1, FFX_API_RESOURCE_USAGE_UAV);

    FfxApiResourceDescription outputDesc = createResourceDescription(
        outputTexture, outputFormat, g_context->outputWidth, g_context->outputHeight, 1, 1, FFX_API_RESOURCE_USAGE_UAV);

    FfxApiResource colorResource = {};
    colorResource.resource = reinterpret_cast<void*>(inputTexture);
    colorResource.description = colorDesc;
    colorResource.state = FFX_API_RESOURCE_STATE_COMPUTE_READ;

    FfxApiResource outputResource = {};
    outputResource.resource = reinterpret_cast<void*>(outputTexture);
    outputResource.description = outputDesc;
    outputResource.state = FFX_API_RESOURCE_STATE_UNORDERED_ACCESS;

    ffxDispatchDescUpscale dispatchDesc = {};
    dispatchDesc.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    dispatchDesc.commandList = commandList;
    dispatchDesc.color = colorResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(g_context->width);
    dispatchDesc.motionVectorScale.y = static_cast<float>(g_context->height);
    dispatchDesc.renderSize.width = g_context->width;
    dispatchDesc.renderSize.height = g_context->height;
    dispatchDesc.enableSharpening = (g_context->sharpness > 0.0f);
    dispatchDesc.sharpness = g_context->sharpness;
    dispatchDesc.frameTimeDelta = fsr3::constants::DEFAULT_DELTA_TIME;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = false;
    dispatchDesc.cameraNear = g_context->cameraNear;
    dispatchDesc.cameraFar = g_context->cameraFar;
    dispatchDesc.cameraFovAngleVertical = g_context->cameraFov;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    ffxReturnCode_t error = ffxDispatch(g_context->upscaler, &dispatchDesc.header);
    if (error != FFX_API_RETURN_OK) {
        LOG_ERROR("FSR3 dispatch failed: %s", FfxErrorToString(error));
        return false;
    }

    LOGD("FSR3 dispatch: frame=%d, jitter=(%.3f, %.3f)",
              frameIndex, jitterX, jitterY);
    return true;
}

bool processFSR3FrameFull(VkCommandBuffer cmdBuffer,
                          VkImage colorTexture, VkImage depthTexture,
                          VkImage motionVectorTexture, VkImage outputTexture,
                          VkFormat colorFormat, VkFormat depthFormat,
                          VkFormat motionFormat, VkFormat outputFormat,
                          uint32_t frameIndex, float jitterX, float jitterY,
                          float deltaTime, float nearPlane, float farPlane,
                          float fov, bool depthInverted, bool reset) {
    if (!g_context || !g_context->initialized) {
        LOG_WARN("FSR3 not initialized");
        return false;
    }

    std::lock_guard<std::mutex> lock(g_contextMutex);

    void* commandList = reinterpret_cast<void*>(cmdBuffer);

    FfxApiResourceDescription colorDesc = createResourceDescription(
        colorTexture, colorFormat, g_context->width, g_context->height, 1, 1, FFX_API_RESOURCE_USAGE_READ_ONLY);

    FfxApiResourceDescription depthDesc = createResourceDescription(
        depthTexture, depthFormat, g_context->width, g_context->height, 1, 1, FFX_API_RESOURCE_USAGE_DEPTHTARGET);

    FfxApiResourceDescription motionDesc = createResourceDescription(
        motionVectorTexture, motionFormat, g_context->width, g_context->height, 1, 1, FFX_API_RESOURCE_USAGE_READ_ONLY);

    FfxApiResourceDescription outputDesc = createResourceDescription(
        outputTexture, outputFormat, g_context->outputWidth, g_context->outputHeight, 1, 1, FFX_API_RESOURCE_USAGE_UAV);

    FfxApiResource colorResource = {};
    colorResource.resource = reinterpret_cast<void*>(colorTexture);
    colorResource.description = colorDesc;
    colorResource.state = FFX_API_RESOURCE_STATE_COMPUTE_READ;

    FfxApiResource depthResource = {};
    depthResource.resource = reinterpret_cast<void*>(depthTexture);
    depthResource.description = depthDesc;
    depthResource.state = FFX_API_RESOURCE_STATE_COMPUTE_READ;

    FfxApiResource motionResource = {};
    motionResource.resource = reinterpret_cast<void*>(motionVectorTexture);
    motionResource.description = motionDesc;
    motionResource.state = FFX_API_RESOURCE_STATE_COMPUTE_READ;

    FfxApiResource outputResource = {};
    outputResource.resource = reinterpret_cast<void*>(outputTexture);
    outputResource.description = outputDesc;
    outputResource.state = FFX_API_RESOURCE_STATE_UNORDERED_ACCESS;

    ffxDispatchDescUpscale dispatchDesc = {};
    dispatchDesc.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    dispatchDesc.commandList = commandList;
    dispatchDesc.color = colorResource;
    dispatchDesc.depth = depthResource;
    dispatchDesc.motionVectors = motionResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(g_context->width);
    dispatchDesc.motionVectorScale.y = static_cast<float>(g_context->height);
    dispatchDesc.renderSize.width = g_context->width;
    dispatchDesc.renderSize.height = g_context->height;
    dispatchDesc.enableSharpening = (g_context->sharpness > 0.0f);
    dispatchDesc.sharpness = g_context->sharpness;
    dispatchDesc.frameTimeDelta = deltaTime;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = reset;
    dispatchDesc.cameraNear = nearPlane;
    dispatchDesc.cameraFar = farPlane;
    dispatchDesc.cameraFovAngleVertical = fov;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    ffxReturnCode_t error = ffxDispatch(g_context->upscaler, &dispatchDesc.header);
    if (error != FFX_API_RETURN_OK) {
        LOG_ERROR("FSR3 dispatch failed: %s", FfxErrorToString(error));
        return false;
    }

    LOG_DEBUG("FSR3 dispatch: frame=%d", frameIndex);
    return true;
}

void cleanupFSR3Context() {
    std::lock_guard<std::mutex> lock(g_contextMutex);

    if (g_context && g_context->initialized) {
        if (g_context->upscaler != nullptr) {
            ffxReturnCode_t error = ffxDestroyContext(g_context->upscaler, nullptr);
            if (error != FFX_API_RETURN_OK) {
                LOG_ERROR("FSR3 destroy failed: %s", FfxErrorToString(error));
            }
            g_context->upscaler = nullptr;
        }
        LOG_INFO("FSR3 destroyed");
    }

    g_context.reset();
    g_contextCreated = false;
    g_initialized = false;
}

bool isInitialized() {
    return g_initialized.load();
}

bool isContextCreated() {
    return g_contextCreated.load();
}

uint32_t getRenderWidth() {
    return g_context ? g_context->width : 0;
}

uint32_t getRenderHeight() {
    return g_context ? g_context->height : 0;
}

uint32_t getOutputWidth() {
    return g_context ? g_context->outputWidth : 0;
}

uint32_t getOutputHeight() {
    return g_context ? g_context->outputHeight : 0;
}

}

#ifndef NO_JNI

extern "C" {

JNIEXPORT jlong JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeInitialize(
    JNIEnv* env, jobject obj,
    jlong devicePtr, jlong physicalDevicePtr,
    jint width, jint height,
    jint outputWidth, jint outputHeight,
    jint qualityMode, jfloat sharpness, jboolean enableAutoExposure
) {
    VkDevice device = reinterpret_cast<VkDevice>(devicePtr);
    VkPhysicalDevice physicalDevice = reinterpret_cast<VkPhysicalDevice>(physicalDevicePtr);

    if (device == VK_NULL_HANDLE) {
        LOG_ERROR("Vulkan device is null");
        return 0;
    }

    if (physicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("Vulkan physical device is null");
        return 0;
    }

    bool success = FSR3Official::initializeFSR3Context(
        device, physicalDevice,
        static_cast<uint32_t>(width),
        static_cast<uint32_t>(height),
        static_cast<uint32_t>(outputWidth),
        static_cast<uint32_t>(outputHeight),
        qualityMode,
        sharpness,
        enableAutoExposure == JNI_TRUE
    );

    if (!success) {
        LOG_ERROR("FSR3 context creation failed");
        return 0;
    }

    return reinterpret_cast<jlong>(FSR3Official::g_context.get());
}

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeProcess(
    JNIEnv* env, jobject obj,
    jlong contextPtr, jlong cmdBuffer,
    jlong inputTexture, jlong outputTexture,
    jlong inputView, jlong outputView,
    jint frameIndex, jfloat jitterX, jfloat jitterY,
    jboolean depthInverted, jboolean depthInfinite,
    jint inputFormatInt, jint outputFormatInt
) {
    if (!FSR3Official::isInitialized()) {
        LOG_WARN("FSR3 not initialized");
        return;
    }

    VkCommandBuffer cmd = reinterpret_cast<VkCommandBuffer>(cmdBuffer);
    VkImage inputTex = reinterpret_cast<VkImage>(inputTexture);
    VkImage outputTex = reinterpret_cast<VkImage>(outputTexture);
    VkImageView inputView_ = reinterpret_cast<VkImageView>(inputView);
    VkImageView outputView_ = reinterpret_cast<VkImageView>(outputView);

    VkFormat inputFmt = static_cast<VkFormat>(inputFormatInt);
    VkFormat outputFmt = static_cast<VkFormat>(outputFormatInt);

    if (inputFmt == VK_FORMAT_UNDEFINED) inputFmt = VK_FORMAT_R8G8B8A8_UNORM;
    if (outputFmt == VK_FORMAT_UNDEFINED) outputFmt = VK_FORMAT_R8G8B8A8_UNORM;

    bool success = FSR3Official::processFSR3Frame(
        cmd,
        inputTex, outputTex,
        inputView_, outputView_,
        static_cast<uint32_t>(frameIndex),
        jitterX, jitterY,
        depthInverted == JNI_TRUE,
        depthInfinite == JNI_TRUE,
        inputFmt,
        outputFmt
    );

    if (!success) {
        LOG_ERROR("FSR3 upscale dispatch failed");
    }
}

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeProcessFull(
    JNIEnv* env, jobject obj,
    jlong contextPtr, jlong cmdBuffer,
    jlong colorTexture, jlong depthTexture,
    jlong motionVectorTexture, jlong outputTexture,
    jint colorFormat, jint depthFormat,
    jint motionFormat, jint outputFormat,
    jint frameIndex, jfloat jitterX, jfloat jitterY,
    jfloat deltaTime, jfloat nearPlane, jfloat farPlane,
    jfloat fov, jboolean depthInverted, jboolean reset
) {
    if (!FSR3Official::isInitialized()) {
        LOG_WARN("FSR3 not initialized");
        return;
    }

    VkCommandBuffer cmd = reinterpret_cast<VkCommandBuffer>(cmdBuffer);
    VkImage colorTex = reinterpret_cast<VkImage>(colorTexture);
    VkImage depthTex = reinterpret_cast<VkImage>(depthTexture);
    VkImage motionTex = reinterpret_cast<VkImage>(motionVectorTexture);
    VkImage outputTex = reinterpret_cast<VkImage>(outputTexture);

    bool success = FSR3Official::processFSR3FrameFull(
        cmd,
        colorTex, depthTex, motionTex, outputTex,
        static_cast<VkFormat>(colorFormat),
        static_cast<VkFormat>(depthFormat),
        static_cast<VkFormat>(motionFormat),
        static_cast<VkFormat>(outputFormat),
        static_cast<uint32_t>(frameIndex),
        jitterX, jitterY,
        deltaTime, nearPlane, farPlane, fov,
        depthInverted == JNI_TRUE,
        reset == JNI_TRUE
    );

    if (!success) {
        LOG_ERROR("FSR3 frame interpolation dispatch failed");
    }
}

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeCleanup(
    JNIEnv* env, jobject obj,
    jlong contextPtr
) {
    FSR3Official::cleanupFSR3Context();
}

JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeIsInitialized(
    JNIEnv* env, jobject obj
) {
    return FSR3Official::isInitialized() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeGetSDKVersion(
    JNIEnv* env, jobject obj
) {
    char versionBuf[32];
    snprintf(versionBuf, sizeof(versionBuf), "%d.%d.%d",
             FFX_SDK_VERSION_MAJOR, FFX_SDK_VERSION_MINOR, FFX_SDK_VERSION_PATCH);
    jstring result = env->NewStringUTF(versionBuf);
    if (!result) {
        LOGE("nativeGetSDKVersion: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeGetRenderWidth(
    JNIEnv* env, jobject obj
) {
    return static_cast<jint>(FSR3Official::getRenderWidth());
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeGetRenderHeight(
    JNIEnv* env, jobject obj
) {
    return static_cast<jint>(FSR3Official::getRenderHeight());
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeGetOutputWidth(
    JNIEnv* env, jobject obj
) {
    return static_cast<jint>(FSR3Official::getOutputWidth());
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr3_FSR3OfficialBackend_nativeGetOutputHeight(
    JNIEnv* env, jobject obj
) {
    return static_cast<jint>(FSR3Official::getOutputHeight());
}

}

#endif // NO_JNI
