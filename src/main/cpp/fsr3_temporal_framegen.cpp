#include "fsr3_context.h"
#include "fsr3_error_handling.h"
#include "fsr3_resource_manager.h"
#include "fsr3_globals.h"
#include "fsr3_constants.h"
#include "fsr3_sdk_integration.h"
#include "fsr3_vulkan_raii.h"
#include "fsr3_vulkan_scratch_buffer.h"
#include <new>
#include <vulkan/vulkan.h>
#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_frameinterpolation.h>
#include <FidelityFX/host/ffx_opticalflow.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>
#include <cstring>
#include <mutex>
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include <chrono>
#include <cstdio>

namespace {

std::mutex g_frameGenMutex;

constexpr uint32_t MAX_HISTORY_FRAMES = 4;
constexpr float MOTION_VECTOR_THRESHOLD = 0.5f;
constexpr float GHOST_SUPPRESSION_STRENGTH = 0.85f;
constexpr float TEMPORAL_STABILITY_WEIGHT = 0.92f;
constexpr float DISOCCLUSION_THRESHOLD = 0.02f;

}

struct MotionVectorAnalysis {
    float avgMotionMagnitude = 0.0f;
    float maxMotionMagnitude = 0.0f;
    float motionVariance = 0.0f;
    bool hasSignificantMotion = false;
    bool sceneChangeDetected = false;
    float motionHistogram[16] = {};
};

struct TemporalStabilityData {
    std::array<VkImage, MAX_HISTORY_FRAMES> historyColorImages = {};
    std::array<VkImage, MAX_HISTORY_FRAMES> historyDepthImages = {};
    std::array<MotionVectorAnalysis, MAX_HISTORY_FRAMES> motionAnalysisHistory = {};
    uint32_t currentHistoryIndex = 0;
    uint32_t historyCount = 0;
    float temporalWeight = TEMPORAL_STABILITY_WEIGHT;
    bool initialized = false;
};

struct GhostSuppressionContext {
    float reactiveMaskStrength = GHOST_SUPPRESSION_STRENGTH;
    float disocclusionThreshold = DISOCCLUSION_THRESHOLD;
    float motionBlurReduction = 0.5f;
    uint32_t consecutiveHighMotionFrames = 0;
    bool adaptiveMode = true;
};

struct FrameInterpolationData {
    VkImage interpolatedFrames[2] = {};
    uint32_t numInterpolatedFrames = 1;
    float interpolationFactor = 0.5f;
    bool opticalFlowAvailable = false;
};

struct FSR3FrameGenContextInternal {
    FfxFsr3Context fsr3Context;
    FfxFrameInterpolationContext frameInterpolationContext;
    FfxOpticalflowContext opticalFlowContext;

    TemporalStabilityData temporalData;
    GhostSuppressionContext ghostSuppression;
    FrameInterpolationData interpolationData;
    MotionVectorAnalysis currentMotionAnalysis;

    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkInstance instance = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex = 0;

    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;

    FfxInterface backendInterface = {};
    FSR3Vulkan::ScratchBuffer scratchBuffer;

    bool fsr3ContextCreated = false;
    bool frameInterpolationCreated = false;
    bool opticalFlowCreated = false;
    bool initialized = false;
    bool frameGenerationEnabled = true;

    int64_t lastFrameTime = 0;
    uint64_t frameIndex = 0;
};

static FSR3FrameGenContextInternal* g_activeContext = nullptr;

static FfxErrorCode initializeBackendInterface(
    FSR3FrameGenContextInternal* ctx,
    VkDevice device,
    VkPhysicalDevice physicalDevice
) {
    VkDeviceContext vkDeviceContext = {};
    vkDeviceContext.vkDevice = device;
    vkDeviceContext.vkPhysicalDevice = physicalDevice;
    vkDeviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

    FfxDevice ffxDevice = ffxGetDeviceVK(&vkDeviceContext);
    if (ffxDevice == nullptr) {
        FSR3_LOG_ERROR("ffxGetDeviceVK returned null device");
        return FFX_ERROR_BACKEND_API_ERROR;
    }

    constexpr size_t MAX_CONTEXTS = 3;
    size_t scratchBufferSize = ffxGetScratchMemorySizeVK(physicalDevice, MAX_CONTEXTS);
    if (scratchBufferSize == 0) {
        FSR3_LOG_ERROR("ffxGetScratchMemorySizeVK returned 0 scratch buffer size");
        return FFX_ERROR_BACKEND_API_ERROR;
    }

    if (!ctx->scratchBuffer.allocate(scratchBufferSize)) {
        FSR3_LOG_ERROR("Failed to allocate FSR3 scratch buffer");
        return FFX_ERROR_OUT_OF_MEMORY;
    }

    FfxErrorCode result = ffxGetInterfaceVK(
        &ctx->backendInterface,
        ffxDevice,
        ctx->scratchBuffer.getData(),
        scratchBufferSize,
        MAX_CONTEXTS
    );

    if (result != FFX_OK) {
        FSR3_LOG_ERROR("ffxGetInterfaceVK : %d", result);
        ctx->scratchBuffer.reset();
        return result;
    }

    return FFX_OK;
}

static FfxSurfaceFormat vkFormatToFfxSurfaceFormat(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32G32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32G32_FLOAT;
        case VK_FORMAT_R32_UINT:
            return FFX_SURFACE_FORMAT_R32_UINT;
        case VK_FORMAT_R8G8B8A8_UNORM:
            return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_SRGB:
            return FFX_SURFACE_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
            return FFX_SURFACE_FORMAT_R11G11B10_FLOAT;
        case VK_FORMAT_R16G16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R16G16_UINT:
            return FFX_SURFACE_FORMAT_R16G16_UINT;
        case VK_FORMAT_R16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16_FLOAT;
        case VK_FORMAT_R16_UINT:
            return FFX_SURFACE_FORMAT_R16_UINT;
        case VK_FORMAT_R16_UNORM:
            return FFX_SURFACE_FORMAT_R16_UNORM;
        case VK_FORMAT_R8_UNORM:
            return FFX_SURFACE_FORMAT_R8_UNORM;
        case VK_FORMAT_R8_UINT:
            return FFX_SURFACE_FORMAT_R8_UINT;
        case VK_FORMAT_R32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_D32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32_FLOAT;
        default:
            return FFX_SURFACE_FORMAT_UNKNOWN;
    }
}

static FfxResource createFfxResourceFromVkImage(
    VkImage image,
    VkFormat format,
    uint32_t width,
    uint32_t height,
    FfxResourceStates state
) {
    FfxResource resource = {};

    if (image == VK_NULL_HANDLE) {
        return resource;
    }

    FfxResourceDescription desc = {};
    desc.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    desc.width = width;
    desc.height = height;
    desc.depth = 1;
    desc.mipCount = 1;
    desc.format = vkFormatToFfxSurfaceFormat(format);
    desc.flags = FFX_RESOURCE_FLAGS_NONE;

    resource.resource = reinterpret_cast<void*>(image);
    resource.description = desc;
    resource.state = state;

    return resource;
}

static MotionVectorAnalysis analyzeMotionVectors(
    const float* motionData,
    uint32_t width,
    uint32_t height
) {
    MotionVectorAnalysis analysis;

    if (motionData == nullptr || width == 0 || height == 0) {
        return analysis;
    }

    const uint32_t pixelCount = width * height;
    float sumMagnitude = 0.0f;
    float maxMagnitude = 0.0f;
    float sumSquaredMagnitude = 0.0f;

    std::fill(analysis.motionHistogram, analysis.motionHistogram + 16, 0.0f);

    for (uint32_t i = 0; i < pixelCount; ++i) {
        float mx = motionData[i * 2];
        float my = motionData[i * 2 + 1];
        float magnitude = std::sqrt(mx * mx + my * my);

        sumMagnitude += magnitude;
        maxMagnitude = std::max(maxMagnitude, magnitude);
        sumSquaredMagnitude += magnitude * magnitude;

        uint32_t binIndex = std::min(static_cast<uint32_t>(magnitude * 16.0f), 15u);
        analysis.motionHistogram[binIndex] += 1.0f;
    }

    analysis.avgMotionMagnitude = sumMagnitude / pixelCount;
    analysis.maxMotionMagnitude = maxMagnitude;

    float avgSquared = sumSquaredMagnitude / pixelCount;
    analysis.motionVariance = avgSquared - (analysis.avgMotionMagnitude * analysis.avgMotionMagnitude);

    for (uint32_t i = 0; i < 16; ++i) {
        analysis.motionHistogram[i] /= pixelCount;
    }

    analysis.hasSignificantMotion = (analysis.avgMotionMagnitude > MOTION_VECTOR_THRESHOLD);

    float histogramEntropy = 0.0f;
    for (uint32_t i = 0; i < 16; ++i) {
        if (analysis.motionHistogram[i] > 0.0f) {
            histogramEntropy -= analysis.motionHistogram[i] * std::log2(analysis.motionHistogram[i]);
        }
    }
    analysis.sceneChangeDetected = (histogramEntropy < 1.0f && analysis.avgMotionMagnitude > 2.0f);

    return analysis;
}

static void updateTemporalStability(
    TemporalStabilityData& temporalData,
    const MotionVectorAnalysis& currentMotion,
    VkImage colorImage,
    VkImage depthImage
) {
    temporalData.historyColorImages[temporalData.currentHistoryIndex] = colorImage;
    temporalData.historyDepthImages[temporalData.currentHistoryIndex] = depthImage;
    temporalData.motionAnalysisHistory[temporalData.currentHistoryIndex] = currentMotion;

    temporalData.currentHistoryIndex = (temporalData.currentHistoryIndex + 1) % MAX_HISTORY_FRAMES;
    temporalData.historyCount = std::min(temporalData.historyCount + 1, MAX_HISTORY_FRAMES);

    if (currentMotion.sceneChangeDetected) {
        temporalData.temporalWeight = 0.5f;
    } else if (currentMotion.hasSignificantMotion) {
        temporalData.temporalWeight = std::max(temporalData.temporalWeight - 0.05f, 0.7f);
    } else {
        temporalData.temporalWeight = std::min(temporalData.temporalWeight + 0.02f, TEMPORAL_STABILITY_WEIGHT);
    }

    temporalData.initialized = true;
}

static float calculateGhostSuppressionFactor(
    GhostSuppressionContext& ghostCtx,
    const MotionVectorAnalysis& motionAnalysis
) {
    float baseFactor = ghostCtx.reactiveMaskStrength;

    if (motionAnalysis.hasSignificantMotion) {
        ghostCtx.consecutiveHighMotionFrames++;
    } else {
        ghostCtx.consecutiveHighMotionFrames = 0;
    }

    if (ghostCtx.adaptiveMode) {
        float motionFactor = std::min(1.0f, motionAnalysis.avgMotionMagnitude / 5.0f);
        float varianceFactor = std::min(1.0f, std::sqrt(motionAnalysis.motionVariance) / 2.0f);

        baseFactor *= (1.0f - motionFactor * 0.3f);
        baseFactor *= (1.0f - varianceFactor * 0.2f);

        if (ghostCtx.consecutiveHighMotionFrames > 5) {
            baseFactor *= 0.9f;
        }
    }

    return std::max(0.5f, std::min(1.0f, baseFactor));
}

static FfxErrorCode createFSR3ContextInternal(
    FSR3FrameGenContextInternal* ctx,
    uint32_t renderWidth,
    uint32_t renderHeight,
    uint32_t displayWidth,
    uint32_t displayHeight,
    bool frameGenerationEnabled
) {
    FfxFsr3ContextDescription contextDesc = {};

    contextDesc.flags = FFX_FSR3_ENABLE_DEPTH_INVERTED | FFX_FSR3_ENABLE_DEPTH_INFINITE;

    if (!frameGenerationEnabled) {
        contextDesc.flags |= FFX_FSR3_ENABLE_UPSCALING_ONLY;
    }

    contextDesc.maxRenderSize.width = renderWidth;
    contextDesc.maxRenderSize.height = renderHeight;
    contextDesc.maxUpscaleSize.width = displayWidth;
    contextDesc.maxUpscaleSize.height = displayHeight;
    contextDesc.displaySize.width = displayWidth;
    contextDesc.displaySize.height = displayHeight;

    contextDesc.backendInterfaceSharedResources = ctx->backendInterface;
    contextDesc.backendInterfaceUpscaling = ctx->backendInterface;
    contextDesc.backendInterfaceFrameInterpolation = ctx->backendInterface;

    contextDesc.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;

    FfxErrorCode result = ffxFsr3ContextCreate(&ctx->fsr3Context, &contextDesc);

    if (result != FFX_OK) {
        FSR3_LOG_ERROR("ffxFsr3ContextCreate : %d", result);
        return result;
    }

    ctx->fsr3ContextCreated = true;
    ctx->renderWidth = renderWidth;
    ctx->renderHeight = renderHeight;
    ctx->displayWidth = displayWidth;
    ctx->displayHeight = displayHeight;
    ctx->frameGenerationEnabled = frameGenerationEnabled;

    FSR3_LOG_INFO("FSR3 : %ux%u -> %ux%u", renderWidth, renderHeight, displayWidth, displayHeight);

    return FFX_OK;
}

static FfxErrorCode createFrameInterpolationContextInternal(
    FSR3FrameGenContextInternal* ctx
) {
    if (!ctx->frameGenerationEnabled) {
        return FFX_OK;
    }

    FfxFrameInterpolationContextDescription fiDesc = {};
    fiDesc.backendInterface = ctx->backendInterface;
    fiDesc.flags = FFX_FRAMEINTERPOLATION_ENABLE_DEPTH_INVERTED | FFX_FRAMEINTERPOLATION_ENABLE_DEPTH_INFINITE;
    fiDesc.maxRenderSize.width = ctx->renderWidth;
    fiDesc.maxRenderSize.height = ctx->renderHeight;
    fiDesc.displaySize.width = ctx->displayWidth;
    fiDesc.displaySize.height = ctx->displayHeight;
    fiDesc.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;

    FfxErrorCode result = ffxFrameInterpolationContextCreate(&ctx->frameInterpolationContext, &fiDesc);

    if (result != FFX_OK) {
        FSR3_LOG_ERROR("ffxFrameInterpolationContextCreate : %d", result);
        return result;
    }

    ctx->frameInterpolationCreated = true;

    FSR3_LOG_INFO("Frame interpolation context created successfully");

    return FFX_OK;
}

static FfxErrorCode createOpticalFlowContextInternal(
    FSR3FrameGenContextInternal* ctx
) {
    if (!ctx->frameGenerationEnabled) {
        return FFX_OK;
    }

    FfxOpticalflowContextDescription ofDesc = {};
    ofDesc.backendInterface = ctx->backendInterface;
    ofDesc.flags = 0;
    ofDesc.resolution.width = ctx->displayWidth;
    ofDesc.resolution.height = ctx->displayHeight;

    FfxErrorCode result = ffxOpticalflowContextCreate(&ctx->opticalFlowContext, &ofDesc);

    if (result != FFX_OK) {
        FSR3_LOG_WARN("ffxOpticalflowContextCreate failed: %d", result);
        ctx->interpolationData.opticalFlowAvailable = false;
        return result;
    }

    ctx->opticalFlowCreated = true;
    ctx->interpolationData.opticalFlowAvailable = true;

    FSR3_LOG_INFO("Optical flow context created");

    return FFX_OK;
}

static void destroyContexts(FSR3FrameGenContextInternal* ctx) {
    if (ctx->opticalFlowCreated) {
        ffxOpticalflowContextDestroy(&ctx->opticalFlowContext);
        ctx->opticalFlowCreated = false;
    }

    if (ctx->frameInterpolationCreated) {
        ffxFrameInterpolationContextDestroy(&ctx->frameInterpolationContext);
        ctx->frameInterpolationCreated = false;
    }

    if (ctx->fsr3ContextCreated) {
        ffxFsr3ContextDestroy(&ctx->fsr3Context);
        ctx->fsr3ContextCreated = false;
    }

    ctx->scratchBuffer.reset();
}

struct FSR3FrameGenContext {
    FSR3FrameGenContextInternal* internal;
    bool initialized;

    FSR3FrameGenContext() : internal(nullptr), initialized(false) {}
};

FSR3FrameGenContext* createFSR3FrameGenContext(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkQueue graphicsQueue,
    uint32_t queueFamilyIndex,
    uint32_t renderWidth,
    uint32_t renderHeight,
    uint32_t displayWidth,
    uint32_t displayHeight
) {
    std::lock_guard<std::mutex> lock(g_frameGenMutex);

    FSR3_LOG_INFO("Creating FSR3 frame generation context");

    FSR3FrameGenContext* ctx = new (std::nothrow) FSR3FrameGenContext();
    if (ctx == nullptr) {
        FSR3_LOG_ERROR("Failed to allocate FSR3FrameGenContext");
        return nullptr;
    }

    ctx->internal = new (std::nothrow) FSR3FrameGenContextInternal();
    if (ctx->internal == nullptr) {
        FSR3_LOG_ERROR("Failed to allocate FSR3FrameGenContextInternal");
        delete ctx;
        return nullptr;
    }

    // NOTE: Do NOT memset after new -- FSR3FrameGenContextInternal contains
    // std::array, std::mutex, FSR3Vulkan::ScratchBuffer and other non-trivial
    // types that would be corrupted by memset. Default constructor handles init.

    ctx->internal->device = device;
    ctx->internal->physicalDevice = physicalDevice;
    ctx->internal->graphicsQueue = graphicsQueue;
    ctx->internal->queueFamilyIndex = queueFamilyIndex;

    FfxErrorCode result = initializeBackendInterface(ctx->internal, device, physicalDevice);
    if (result != FFX_OK) {
        FSR3_LOG_ERROR("initializeBackendInterface failed: %d", result);
        delete ctx->internal;
        delete ctx;
        return nullptr;
    }

    result = createFSR3ContextInternal(
        ctx->internal,
        renderWidth, renderHeight,
        displayWidth, displayHeight,
        true
    );
    if (result != FFX_OK) {
        FSR3_LOG_ERROR("createFSR3ContextInternal failed: %d", result);
        destroyContexts(ctx->internal);
        delete ctx->internal;
        delete ctx;
        return nullptr;
    }

    result = createFrameInterpolationContextInternal(ctx->internal);
    if (result != FFX_OK) {
        FSR3_LOG_WARN("Frame interpolation context creation failed");
        ctx->internal->frameGenerationEnabled = false;
    }

    result = createOpticalFlowContextInternal(ctx->internal);
    if (result != FFX_OK) {
        FSR3_LOG_WARN("Optical flow context creation failed");
    }

    ctx->internal->initialized = true;
    ctx->initialized = true;

    g_activeContext = ctx->internal;

    FSR3_LOG_INFO("FSR3 Frame Gen Context created");
    FSR3_LOG_INFO("  Render: %ux%u", renderWidth, renderHeight);
    FSR3_LOG_INFO("  Display: %ux%u", displayWidth, displayHeight);
    FSR3_LOG_INFO("  Frame Generation: %s", ctx->internal->frameGenerationEnabled ? "enabled" : "disabled");

    return ctx;
}

void destroyFSR3FrameGenContext(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr) return;

    std::lock_guard<std::mutex> lock(g_frameGenMutex);

    FSR3_LOG_INFO("Destroying FSR3 frame generation context");

    if (ctx->internal != nullptr) {
        FSR3FrameGenContextInternal* oldInternal = ctx->internal;
        destroyContexts(oldInternal);
        delete oldInternal;
        if (g_activeContext == oldInternal) {
            g_activeContext = nullptr;
        }
        ctx->internal = nullptr;
    }

    delete ctx;

    FSR3_LOG_INFO("FSR3 frame generation context destroyed");
}

bool dispatchFSR3FrameGen(
    FSR3FrameGenContext* ctx,
    VkImage colorImage,
    VkImage depthImage,
    VkImage motionVectorImage,
    VkImage outputImage,
    float jitterX,
    float jitterY,
    float deltaTime,
    bool reset
) {
    if (ctx == nullptr || !ctx->initialized || ctx->internal == nullptr) {
        FSR3_LOG_ERROR("dispatchFSR3FrameGen: null or uninitialized context");
        return false;
    }

    std::lock_guard<std::mutex> lock(g_frameGenMutex);

    FSR3FrameGenContextInternal* internal = ctx->internal;

    if (!internal->fsr3ContextCreated) {
        FSR3_LOG_ERROR("FSR3 context not created");
        return false;
    }

    if (colorImage == VK_NULL_HANDLE || depthImage == VK_NULL_HANDLE || 
        motionVectorImage == VK_NULL_HANDLE || outputImage == VK_NULL_HANDLE) {
        FSR3_LOG_ERROR("dispatchFSR3FrameGen: null image handle");
        return false;
    }

    auto currentTime = std::chrono::high_resolution_clock::now();
    int64_t currentTimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        currentTime.time_since_epoch()
    ).count();

    if (internal->lastFrameTime > 0 && deltaTime <= 0.0f) {
        deltaTime = static_cast<float>(currentTimeNs - internal->lastFrameTime) / 1000000.0f;
    }
    internal->lastFrameTime = currentTimeNs;

    if (deltaTime <= 0.0f || deltaTime > 100.0f) {
        deltaTime = fsr3::constants::DEFAULT_DELTA_TIME;
    }

    FfxFsr3DispatchUpscaleDescription dispatchDesc = {};

    dispatchDesc.color = createFfxResourceFromVkImage(
        colorImage, VK_FORMAT_R16G16B16A16_SFLOAT,
        internal->renderWidth, internal->renderHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ
    );

    dispatchDesc.depth = createFfxResourceFromVkImage(
        depthImage, VK_FORMAT_D32_SFLOAT,
        internal->renderWidth, internal->renderHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ
    );

    dispatchDesc.motionVectors = createFfxResourceFromVkImage(
        motionVectorImage, VK_FORMAT_R16G16_SFLOAT,
        internal->renderWidth, internal->renderHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ
    );

    dispatchDesc.upscaleOutput = createFfxResourceFromVkImage(
        outputImage, VK_FORMAT_R8G8B8A8_UNORM,
        internal->displayWidth, internal->displayHeight,
        FFX_RESOURCE_STATE_UNORDERED_ACCESS
    );

    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(internal->renderWidth);
    dispatchDesc.motionVectorScale.y = static_cast<float>(internal->renderHeight);

    dispatchDesc.renderSize.width = internal->renderWidth;
    dispatchDesc.renderSize.height = internal->renderHeight;

    dispatchDesc.enableSharpening = true;
    dispatchDesc.sharpness = fsr3::constants::DEFAULT_SHARPNESS;
    dispatchDesc.frameTimeDelta = deltaTime;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = reset;

    dispatchDesc.cameraNear = fsr3::constants::DEFAULT_NEAR_PLANE;
    dispatchDesc.cameraFar = fsr3::constants::DEFAULT_FAR_PLANE;
    dispatchDesc.cameraFovAngleVertical = fsr3::constants::DEFAULT_FOV * 3.14159f / 180.0f;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    FfxErrorCode result = ffxFsr3ContextDispatchUpscale(&internal->fsr3Context, &dispatchDesc);

    if (result != FFX_OK) {
        FSR3_LOG_ERROR("ffxFsr3ContextDispatchUpscale : %d", result);
        return false;
    }

    // Note: GPU-side motion vectors are not accessible on CPU for analysis.
    // The motion analysis is maintained via temporal stability tracking instead.
    // analyzeMotionVectors is only meaningful when CPU-side data is available.

    updateTemporalStability(
        internal->temporalData,
        internal->currentMotionAnalysis,
        colorImage,
        depthImage
    );

    float ghostFactor = calculateGhostSuppressionFactor(
        internal->ghostSuppression,
        internal->currentMotionAnalysis
    );

    // Apply ghost suppression factor to temporal weight
    // Lower ghostFactor = more ghost suppression = lower temporal weight
    internal->temporalData.temporalWeight *= ghostFactor;

    internal->frameIndex++;

    return true;
}

bool dispatchFSR3FrameGeneration(
    FSR3FrameGenContext* ctx,
    VkImage presentColor,
    VkImage outputImage0,
    VkImage outputImage1,
    float deltaTime,
    bool reset
) {
    if (ctx == nullptr || !ctx->initialized || ctx->internal == nullptr) {
        FSR3_LOG_ERROR("dispatchFSR3FrameGeneration: null or uninitialized context");
        return false;
    }

    FSR3FrameGenContextInternal* internal = ctx->internal;

    if (!internal->frameGenerationEnabled || !internal->frameInterpolationCreated) {
        return true;
    }

    if (presentColor == VK_NULL_HANDLE) {
        FSR3_LOG_ERROR("dispatchFSR3FrameGeneration: null presentColor handle");
        return false;
    }

    FfxFrameGenerationDispatchDescription fgDesc = {};

    // Allocate and record a command buffer for frame generation dispatch
    VkCommandBufferAllocateInfo cmdAllocInfo = {};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = internal->commandPool;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer fgCmdBuf = VK_NULL_HANDLE;
    VkResult vkRes = vkAllocateCommandBuffers(internal->device, &cmdAllocInfo, &fgCmdBuf);
    if (vkRes != VK_SUCCESS || fgCmdBuf == VK_NULL_HANDLE) {
        FSR3_LOG_ERROR("Failed to allocate command buffer for frame generation: %d", vkRes);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkRes = vkBeginCommandBuffer(fgCmdBuf, &beginInfo);
    if (vkRes != VK_SUCCESS) {
        FSR3_LOG_ERROR("vkBeginCommandBuffer failed for frame generation: %d", vkRes);
        vkFreeCommandBuffers(internal->device, internal->commandPool, 1, &fgCmdBuf);
        return false;
    }

    fgDesc.commandList = ffxGetCommandListVK(fgCmdBuf);
    fgDesc.presentColor = createFfxResourceFromVkImage(
        presentColor, VK_FORMAT_R8G8B8A8_UNORM,
        internal->displayWidth, internal->displayHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ
    );

    if (outputImage0 != VK_NULL_HANDLE) {
        fgDesc.outputs[0] = createFfxResourceFromVkImage(
            outputImage0, VK_FORMAT_R8G8B8A8_UNORM,
            internal->displayWidth, internal->displayHeight,
            FFX_RESOURCE_STATE_UNORDERED_ACCESS
        );
    }

    if (outputImage1 != VK_NULL_HANDLE) {
        fgDesc.outputs[1] = createFfxResourceFromVkImage(
            outputImage1, VK_FORMAT_R8G8B8A8_UNORM,
            internal->displayWidth, internal->displayHeight,
            FFX_RESOURCE_STATE_UNORDERED_ACCESS
        );
    }

    fgDesc.numInterpolatedFrames = 1;
    fgDesc.reset = reset;
    fgDesc.backBufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    fgDesc.minMaxLuminance[0] = 0.0f;
    fgDesc.minMaxLuminance[1] = 1.0f;

    FfxErrorCode result = ffxFsr3DispatchFrameGeneration(&fgDesc);

    vkEndCommandBuffer(fgCmdBuf);

    if (result == FFX_OK) {
        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &fgCmdBuf;

        VkFence fence;
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkResult fenceRes = vkCreateFence(internal->device, &fenceInfo, nullptr, &fence);
        if (fenceRes != VK_SUCCESS) {
            FSR3_LOG_ERROR("vkCreateFence failed for optical flow: %d", fenceRes);
        } else {
            fenceRes = vkQueueSubmit(internal->graphicsQueue, 1, &submitInfo, fence);
            if (fenceRes != VK_SUCCESS) {
                FSR3_LOG_ERROR("vkQueueSubmit failed for optical flow: %d", fenceRes);
            } else {
                vkWaitForFences(internal->device, 1, &fence, VK_TRUE, UINT64_MAX);
            }
            vkDestroyFence(internal->device, fence, nullptr);
        }
    }

    vkFreeCommandBuffers(internal->device, internal->commandPool, 1, &fgCmdBuf);

    if (result != FFX_OK) {
        FSR3_LOG_ERROR("ffxFsr3DispatchFrameGeneration : %d", result);
        return false;
    }

    return true;
}

bool dispatchOpticalFlow(
    FSR3FrameGenContext* ctx,
    VkImage colorImage,
    VkImage opticalFlowOutput,
    VkImage sceneChangeOutput,
    bool reset
) {
    if (ctx == nullptr || !ctx->initialized || ctx->internal == nullptr) {
        return false;
    }

    FSR3FrameGenContextInternal* internal = ctx->internal;

    if (!internal->opticalFlowCreated) {
        return false;
    }

    FfxOpticalflowDispatchDescription ofDesc = {};

    // Allocate and record a command buffer for optical flow dispatch
    VkCommandBufferAllocateInfo cmdAllocInfo = {};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = internal->commandPool;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer ofCmdBuf = VK_NULL_HANDLE;
    VkResult vkRes = vkAllocateCommandBuffers(internal->device, &cmdAllocInfo, &ofCmdBuf);
    if (vkRes != VK_SUCCESS || ofCmdBuf == VK_NULL_HANDLE) {
        FSR3_LOG_ERROR("Failed to allocate command buffer for optical flow: %d", vkRes);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkResult ofBeginRes = vkBeginCommandBuffer(ofCmdBuf, &beginInfo);
    if (ofBeginRes != VK_SUCCESS) {
        FSR3_LOG_ERROR("vkBeginCommandBuffer failed for optical flow: %d", ofBeginRes);
        vkFreeCommandBuffers(internal->device, internal->commandPool, 1, &ofCmdBuf);
        return false;
    }

    ofDesc.commandList = ffxGetCommandListVK(ofCmdBuf);
    ofDesc.color = createFfxResourceFromVkImage(
        colorImage, VK_FORMAT_R8G8B8A8_UNORM,
        internal->displayWidth, internal->displayHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ
    );

    ofDesc.opticalFlowVector = createFfxResourceFromVkImage(
        opticalFlowOutput, VK_FORMAT_R16G16_SFLOAT,
        internal->displayWidth / 4, internal->displayHeight / 4,
        FFX_RESOURCE_STATE_UNORDERED_ACCESS
    );

    ofDesc.opticalFlowSCD = createFfxResourceFromVkImage(
        sceneChangeOutput, VK_FORMAT_R8_UNORM,
        1, 1,
        FFX_RESOURCE_STATE_UNORDERED_ACCESS
    );

    ofDesc.reset = reset;
    ofDesc.backbufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    ofDesc.minMaxLuminance.x = 0.0f;
    ofDesc.minMaxLuminance.y = 1.0f;

    FfxErrorCode result = ffxOpticalflowContextDispatch(&internal->opticalFlowContext, &ofDesc);

    vkEndCommandBuffer(ofCmdBuf);

    if (result == FFX_OK) {
        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &ofCmdBuf;

        VkFence fence;
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkResult fenceRes = vkCreateFence(internal->device, &fenceInfo, nullptr, &fence);
        if (fenceRes != VK_SUCCESS) {
            FSR3_LOG_ERROR("vkCreateFence failed for optical flow: %d", fenceRes);
        } else {
            fenceRes = vkQueueSubmit(internal->graphicsQueue, 1, &submitInfo, fence);
            if (fenceRes != VK_SUCCESS) {
                FSR3_LOG_ERROR("vkQueueSubmit failed for optical flow: %d", fenceRes);
            } else {
                vkWaitForFences(internal->device, 1, &fence, VK_TRUE, UINT64_MAX);
            }
            vkDestroyFence(internal->device, fence, nullptr);
        }
    }

    vkFreeCommandBuffers(internal->device, internal->commandPool, 1, &ofCmdBuf);

    return (result == FFX_OK);
}

float getTemporalStabilityWeight(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return TEMPORAL_STABILITY_WEIGHT;
    }
    return ctx->internal->temporalData.temporalWeight;
}

float getGhostSuppressionFactor(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return GHOST_SUPPRESSION_STRENGTH;
    }
    return calculateGhostSuppressionFactor(
        ctx->internal->ghostSuppression,
        ctx->internal->currentMotionAnalysis
    );
}

const MotionVectorAnalysis* getMotionAnalysis(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return nullptr;
    }
    return &ctx->internal->currentMotionAnalysis;
}

bool isFrameGenerationEnabled(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return false;
    }
    return ctx->internal->frameGenerationEnabled;
}

uint32_t getRenderWidth(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return 0;
    }
    return ctx->internal->renderWidth;
}

uint32_t getRenderHeight(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return 0;
    }
    return ctx->internal->renderHeight;
}

uint32_t getDisplayWidth(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return 0;
    }
    return ctx->internal->displayWidth;
}

uint32_t getDisplayHeight(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return 0;
    }
    return ctx->internal->displayHeight;
}

void resetTemporalHistory(FSR3FrameGenContext* ctx) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return;
    }

    std::lock_guard<std::mutex> lock(g_frameGenMutex);

    ctx->internal->temporalData.historyCount = 0;
    ctx->internal->temporalData.currentHistoryIndex = 0;
    ctx->internal->temporalData.temporalWeight = TEMPORAL_STABILITY_WEIGHT;
    ctx->internal->ghostSuppression.consecutiveHighMotionFrames = 0;

    FSR3_LOG_INFO("Temporal history reset successfully");
}

bool updateResolution(
    FSR3FrameGenContext* ctx,
    uint32_t renderWidth,
    uint32_t renderHeight,
    uint32_t displayWidth,
    uint32_t displayHeight
) {
    if (ctx == nullptr || ctx->internal == nullptr) {
        return false;
    }

    std::lock_guard<std::mutex> lock(g_frameGenMutex);

    FSR3FrameGenContextInternal* internal = ctx->internal;

    if (internal->renderWidth == renderWidth && internal->renderHeight == renderHeight &&
        internal->displayWidth == displayWidth && internal->displayHeight == displayHeight) {
        return true;
    }

    FSR3_LOG_INFO("Recreating FSR3 context: %ux%u -> %ux%u", renderWidth, renderHeight, displayWidth, displayHeight);

    destroyContexts(internal);

    internal->fsr3ContextCreated = false;
    internal->frameInterpolationCreated = false;
    internal->opticalFlowCreated = false;

    FfxErrorCode result = createFSR3ContextInternal(
        internal,
        renderWidth, renderHeight,
        displayWidth, displayHeight,
        internal->frameGenerationEnabled
    );

    if (result != FFX_OK) {
        FSR3_LOG_ERROR("Failed to recreate FSR3 context");
        return false;
    }

    if (internal->frameGenerationEnabled) {
        createFrameInterpolationContextInternal(internal);
        createOpticalFlowContextInternal(internal);
    }

    resetTemporalHistory(ctx);

    return true;
}

extern "C" {

FSR3FrameGenContext* FSR3_CreateFrameGenContext(
    void* device,
    void* physicalDevice,
    void* graphicsQueue,
    uint32_t queueFamilyIndex,
    uint32_t renderWidth,
    uint32_t renderHeight,
    uint32_t displayWidth,
    uint32_t displayHeight
) {
    return createFSR3FrameGenContext(
        reinterpret_cast<VkDevice>(device),
        reinterpret_cast<VkPhysicalDevice>(physicalDevice),
        reinterpret_cast<VkQueue>(graphicsQueue),
        queueFamilyIndex,
        renderWidth, renderHeight,
        displayWidth, displayHeight
    );
}

void FSR3_DestroyFrameGenContext(FSR3FrameGenContext* ctx) {
    destroyFSR3FrameGenContext(ctx);
}

bool FSR3_DispatchFrameGen(
    FSR3FrameGenContext* ctx,
    void* colorImage,
    void* depthImage,
    void* motionVectorImage,
    void* outputImage,
    float jitterX,
    float jitterY,
    float deltaTime,
    bool reset
) {
    return dispatchFSR3FrameGen(
        ctx,
        reinterpret_cast<VkImage>(colorImage),
        reinterpret_cast<VkImage>(depthImage),
        reinterpret_cast<VkImage>(motionVectorImage),
        reinterpret_cast<VkImage>(outputImage),
        jitterX, jitterY, deltaTime, reset
    );
}

bool FSR3_DispatchFrameGeneration(
    FSR3FrameGenContext* ctx,
    void* presentColor,
    void* outputImage0,
    void* outputImage1,
    float deltaTime,
    bool reset
) {
    return dispatchFSR3FrameGeneration(
        ctx,
        reinterpret_cast<VkImage>(presentColor),
        reinterpret_cast<VkImage>(outputImage0),
        reinterpret_cast<VkImage>(outputImage1),
        deltaTime,
        reset
    );
}

float FSR3_GetTemporalStabilityWeight(FSR3FrameGenContext* ctx) {
    return getTemporalStabilityWeight(ctx);
}

float FSR3_GetGhostSuppressionFactor(FSR3FrameGenContext* ctx) {
    return getGhostSuppressionFactor(ctx);
}

void FSR3_ResetTemporalHistory(FSR3FrameGenContext* ctx) {
    resetTemporalHistory(ctx);
}

bool FSR3_UpdateResolution(
    FSR3FrameGenContext* ctx,
    uint32_t renderWidth,
    uint32_t renderHeight,
    uint32_t displayWidth,
    uint32_t displayHeight
) {
    return updateResolution(ctx, renderWidth, renderHeight, displayWidth, displayHeight);
}

uint32_t FSR3_GetRenderWidth(FSR3FrameGenContext* ctx) {
    return getRenderWidth(ctx);
}

uint32_t FSR3_GetRenderHeight(FSR3FrameGenContext* ctx) {
    return getRenderHeight(ctx);
}

uint32_t FSR3_GetDisplayWidth(FSR3FrameGenContext* ctx) {
    return getDisplayWidth(ctx);
}

uint32_t FSR3_GetDisplayHeight(FSR3FrameGenContext* ctx) {
    return getDisplayHeight(ctx);
}

bool FSR3_IsFrameGenerationEnabled(FSR3FrameGenContext* ctx) {
    return isFrameGenerationEnabled(ctx);
}

}
