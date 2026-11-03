#include "fsr3_core_manager.h"

#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <mutex>

namespace framegen {
namespace fsr3 {

FSR3CoreManager* FSR3CoreManager::s_instance = nullptr;

FSR3CoreManager& FSR3CoreManager::GetInstance() {
    static std::mutex initMutex;
    if (!s_instance) {
        std::lock_guard<std::mutex> lock(initMutex);
        if (!s_instance) {
            s_instance = new FSR3CoreManager();
        }
    }
    return *s_instance;
}

FSR3CoreManager::~FSR3CoreManager() {
    Cleanup();
}

bool FSR3CoreManager::Initialize(VkInstance instance, VkPhysicalDevice physicalDevice,
                                  VkDevice device, VkQueue graphicsQueue, VkCommandPool commandPool,
                                  const FSR3Config& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        FSR3_LOG_WARN_FMT("FSR3 already initialized, skipping duplicate initialization");
        return true;
    }

    FSR3_LOG_INFO_FMT("Initializing FSR3 core manager...");
    FSR3_LOG_INFO_FMT("  Render resolution: %ux%u", config.renderWidth, config.renderHeight);
    FSR3_LOG_INFO_FMT("  Display resolution: %ux%u", config.displayWidth, config.displayHeight);
    FSR3_LOG_INFO_FMT("  Frame generation: %s", config.enableFrameGeneration ? "enabled" : "disabled");
    FSR3_LOG_INFO_FMT("  HDR: %s", config.enableHDR ? "enabled" : "disabled");

    if (instance == VK_NULL_HANDLE) {
        SetError("Vulkan instance is invalid");
        return false;
    }

    if (physicalDevice == VK_NULL_HANDLE) {
        SetError("Vulkan physical device is invalid");
        return false;
    }

    if (device == VK_NULL_HANDLE) {
        SetError("Vulkan device is invalid");
        return false;
    }

    if (graphicsQueue == VK_NULL_HANDLE) {
        SetError("Vulkan graphics queue is invalid");
        return false;
    }

    if (commandPool == VK_NULL_HANDLE) {
        SetError("Vulkan command pool is invalid");
        return false;
    }

    vkInstance_ = instance;
    vkPhysicalDevice_ = physicalDevice;
    vkDevice_ = device;
    vkQueue_ = graphicsQueue;
    vkCommandPool_ = commandPool;
    config_ = config;

    VkPhysicalDeviceProperties deviceProps;
    vkGetPhysicalDeviceProperties(vkPhysicalDevice_, &deviceProps);
    FSR3_LOG_INFO_FMT("  GPU: %s", deviceProps.deviceName);

    if (deviceProps.apiVersion < VK_API_VERSION_1_2) {
        SetError("Vulkan API version is too low, requires at least 1.2");
        return false;
    }

    if (!CreateBackendInterface()) {
        SetError("Failed to create backend interface");
        return false;
    }

    if (!CreateScratchBuffer()) {
        SetError("Failed to create scratch buffer");
        DestroyBackendInterface();
        return false;
    }

    if (!CreateFSR3Context()) {
        SetError("Failed to create FSR3 context");
        DestroyScratchBuffer();
        DestroyBackendInterface();
        return false;
    }

    frameId_ = 0;
    stats_ = {};

    GetJitterOffset(jitterX_, jitterY_);

    initialized_ = true;
    FSR3_LOG_INFO_FMT("FSR3 initialization completed successfully");
    
    return true;
}

void FSR3CoreManager::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        return;
    }

    FSR3_LOG_INFO_FMT("Cleaning up FSR3 resources...");

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    VkResult result = vkCreateFence(vkDevice_, &fenceInfo, nullptr, &fence);
    if (result == VK_SUCCESS) {
        vkQueueSubmit(vkQueue_, 0, nullptr, fence);
        vkWaitForFences(vkDevice_, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(vkDevice_, fence, nullptr);
    } else {
        FSR3_LOG_ERROR_FMT("vkCreateFence failed: %d", result);
    }

    DestroyFSR3Context();
    DestroyScratchBuffer();
    DestroyBackendInterface();

    vkInstance_ = VK_NULL_HANDLE;
    vkPhysicalDevice_ = VK_NULL_HANDLE;
    vkDevice_ = VK_NULL_HANDLE;
    vkQueue_ = VK_NULL_HANDLE;
    vkCommandPool_ = VK_NULL_HANDLE;

    initialized_ = false;
    frameGenSupported_ = false;

    FSR3_LOG_INFO_FMT("FSR3 cleanup completed");
}

bool FSR3CoreManager::CreateBackendInterface() {
    FSR3_LOG_DEBUG_FMT("Creating FidelityFX backend interface...");

    size_t backendSize = ffxGetScratchMemorySizeVK(vkPhysicalDevice_, FFX_FSR3_CONTEXT_COUNT);
    if (backendSize == 0) {
        SetError("ffxGetScratchMemorySizeVK returned zero scratch memory size");
        return false;
    }

    FSR3_LOG_DEBUG_FMT("  Backend scratch memory: %zu bytes", backendSize);

    void* backendMemory = malloc(backendSize);
    if (!backendMemory) {
        SetError("Failed to allocate backend scratch memory");
        return false;
    }

    memset(backendMemory, 0, backendSize);

    VkDeviceContext deviceContext = {};
    deviceContext.vkDevice = vkDevice_;
    deviceContext.vkPhysicalDevice = vkPhysicalDevice_;
    deviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

    FfxDevice ffxDevice = ffxGetDeviceVK(&deviceContext);
    if (ffxDevice == nullptr) {
        SetError("ffxGetDeviceVK returned null device");
        free(backendMemory);
        return false;
    }

    FfxErrorCode result = ffxGetInterfaceVK(
        &backendInterface_,
        ffxDevice,
        backendMemory,
        backendSize,
        FFX_FSR3_CONTEXT_COUNT
    );

    if (result != FFX_OK) {
        SetError("ffxGetInterfaceVK failed with error: " + std::to_string(result));
        free(backendMemory);
        return false;
    }

    backendCreated_ = true;
    ownsBackendScratchBuffer_ = true;
    FSR3_LOG_DEBUG_FMT("Backend interface created successfully");
    return true;
}

void FSR3CoreManager::DestroyBackendInterface() {
    if (backendCreated_ && ownsBackendScratchBuffer_ && backendInterface_.scratchBuffer) {
        void* scratchBuffer = backendInterface_.scratchBuffer;
        memset(&backendInterface_, 0, sizeof(backendInterface_));
        free(scratchBuffer);
        ownsBackendScratchBuffer_ = false;
    }
    backendCreated_ = false;
}

bool FSR3CoreManager::CreateScratchBuffer() {
    FSR3_LOG_DEBUG_FMT("Creating FSR3 scratch buffer...");

    if (scratchBuffer_ && ownsScratchBuffer_) {
        free(scratchBuffer_);
        scratchBuffer_ = nullptr;
        ownsScratchBuffer_ = false;
    }

    scratchBufferSize_ = FFX_FSR3_CONTEXT_SIZE * sizeof(uint32_t);
    scratchBuffer_ = malloc(scratchBufferSize_);

    if (!scratchBuffer_) {
        SetError("Failed to allocate FSR3 scratch buffer");
        return false;
    }

    memset(scratchBuffer_, 0, scratchBufferSize_);
    ownsScratchBuffer_ = true;
    FSR3_LOG_DEBUG_FMT("  Scratch buffer size: %zu bytes", scratchBufferSize_);

    return true;
}

void FSR3CoreManager::DestroyScratchBuffer() {
    if (scratchBuffer_ && ownsScratchBuffer_) {
        free(scratchBuffer_);
        scratchBuffer_ = nullptr;
        ownsScratchBuffer_ = false;
    }
    scratchBufferSize_ = 0;
}

bool FSR3CoreManager::CreateFSR3Context() {
    FSR3_LOG_DEBUG_FMT("Creating FSR3 context...");

    memset(&fsr3Desc_, 0, sizeof(fsr3Desc_));

    fsr3Desc_.flags = 0;

    if (config_.enableHDR) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_HIGH_DYNAMIC_RANGE;
    }
    if (config_.displayResolutionMotionVectors) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS;
    }
    if (config_.motionVectorsJitterCancellation) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION;
    }
    if (config_.depthInverted) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_DEPTH_INVERTED;
    }
    if (config_.depthInfinite) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_DEPTH_INFINITE;
    }
    if (config_.enableAutoExposure) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_AUTO_EXPOSURE;
    }
    if (config_.enableDebugChecking) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_DEBUG_CHECKING;
    }
    if (!config_.enableFrameGeneration) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_UPSCALING_ONLY;
    }

    fsr3Desc_.maxRenderSize.width = config_.renderWidth;
    fsr3Desc_.maxRenderSize.height = config_.renderHeight;
    fsr3Desc_.maxUpscaleSize.width = config_.displayWidth;
    fsr3Desc_.maxUpscaleSize.height = config_.displayHeight;
    fsr3Desc_.displaySize.width = config_.displayWidth;
    fsr3Desc_.displaySize.height = config_.displayHeight;

    fsr3Desc_.backendInterfaceUpscaling = backendInterface_;
    fsr3Desc_.backendInterfaceSharedResources = backendInterface_;
    fsr3Desc_.backendInterfaceFrameInterpolation = backendInterface_;

    fsr3Desc_.fpMessage = MessageCallbackFunc;
    fsr3Desc_.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;

    FfxErrorCode result = ffxFsr3ContextCreate(&fsr3Context_, &fsr3Desc_);

    if (result != FFX_OK) {
        SetError("ffxFsr3ContextCreate failed with error: " + std::to_string(result));
        return false;
    }

    contextCreated_ = true;
    frameGenSupported_ = config_.enableFrameGeneration;

    FSR3_LOG_DEBUG_FMT("FSR3 context created successfully");
    return true;
}

void FSR3CoreManager::DestroyFSR3Context() {
    if (contextCreated_) {
        FfxErrorCode result = ffxFsr3ContextDestroy(&fsr3Context_);
        if (result != FFX_OK) {
            FSR3_LOG_WARN_FMT("ffxFsr3ContextDestroy failed with error: %d", result);
        }
        contextCreated_ = false;
        frameGenSupported_ = false;
    }
}

bool FSR3CoreManager::UpdateResolution(uint32_t renderWidth, uint32_t renderHeight,
                                        uint32_t displayWidth, uint32_t displayHeight) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        SetError("FSR3 not initialized, cannot update resolution");
        return false;
    }

    if (config_.renderWidth == renderWidth && config_.renderHeight == renderHeight &&
        config_.displayWidth == displayWidth && config_.displayHeight == displayHeight) {
        return true;
    }

    FSR3_LOG_INFO_FMT("Updating resolution: render %ux%u -> display %ux%u", renderWidth, renderHeight, displayWidth, displayHeight);

    config_.renderWidth = renderWidth;
    config_.renderHeight = renderHeight;
    config_.displayWidth = displayWidth;
    config_.displayHeight = displayHeight;

    DestroyFSR3Context();

    fsr3Desc_.maxRenderSize.width = renderWidth;
    fsr3Desc_.maxRenderSize.height = renderHeight;
    fsr3Desc_.maxUpscaleSize.width = displayWidth;
    fsr3Desc_.maxUpscaleSize.height = displayHeight;
    fsr3Desc_.displaySize.width = displayWidth;
    fsr3Desc_.displaySize.height = displayHeight;

    if (!CreateFSR3Context()) {
        SetError("Failed to recreate FSR3 context after resolution change");
        return false;
    }

    ResetHistory();
    return true;
}

FfxResource FSR3CoreManager::CreateFfxResource(VkImage image, VkImageView view,
                                                VkFormat format, uint32_t width, uint32_t height,
                                                const char* name, FfxResourceUsage usage) {
    (void)view; (void)name; (void)usage;  // reserved for future use
    FfxResource resource{};
    memset(&resource, 0, sizeof(resource));

    if (image == VK_NULL_HANDLE) {
        return resource;
    }

    resource.resource = reinterpret_cast<void*>(image);
    resource.description.flags = FFX_RESOURCE_FLAGS_NONE;
    resource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    resource.description.width = width;
    resource.description.height = height;
    resource.description.depth = 1;
    resource.description.mipCount = 1;
    resource.description.alignment = 0;

    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_UNORM:
            resource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
            break;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            resource.description.format = FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
            break;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            resource.description.format = FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
            break;
        case VK_FORMAT_R16G16_SFLOAT:
            resource.description.format = FFX_SURFACE_FORMAT_R16G16_FLOAT;
            break;
        case VK_FORMAT_R32_SFLOAT:
            resource.description.format = FFX_SURFACE_FORMAT_R32_FLOAT;
            break;
        case VK_FORMAT_D32_SFLOAT:
            resource.description.format = FFX_SURFACE_FORMAT_R32_FLOAT;
            break;
        case VK_FORMAT_D24_UNORM_S8_UINT:
            resource.description.format = FFX_SURFACE_FORMAT_R32_UINT;
            break;
        case VK_FORMAT_R8_UNORM:
            resource.description.format = FFX_SURFACE_FORMAT_R8_UNORM;
            break;
        default:
            resource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
            break;
    }

    resource.description.usage = usage;
    resource.description.mipCount = 1;
    resource.state = FFX_RESOURCE_STATE_COMPUTE_READ;

    if (name) {
        size_t len = strlen(name);
        for (size_t i = 0; i < len && i < FFX_RESOURCE_NAME_SIZE - 1; i++) {
            resource.name[i] = (wchar_t)name[i];
        }
        resource.name[len < FFX_RESOURCE_NAME_SIZE ? len : FFX_RESOURCE_NAME_SIZE - 1] = L'\0';
    }

    return resource;
}

bool FSR3CoreManager::DispatchUpscale(VkCommandBuffer commandBuffer, const FSR3DispatchParams& params) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        SetError("FSR3 not initialized, cannot dispatch upscale");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        SetError("Command buffer is null");
        return false;
    }

    if (params.colorImage == VK_NULL_HANDLE) {
        SetError("Color image is null");
        return false;
    }

    if (params.outputImage == VK_NULL_HANDLE) {
        SetError("Output image is null");
        return false;
    }

    FfxFsr3DispatchUpscaleDescription dispatchDesc{};
    memset(&dispatchDesc, 0, sizeof(dispatchDesc));

    dispatchDesc.commandList = reinterpret_cast<FfxCommandList>(commandBuffer);

    dispatchDesc.color = CreateFfxResource(
        params.colorImage, params.colorView,
        VK_FORMAT_R16G16B16A16_SFLOAT,
        params.renderWidth, params.renderHeight,
        "Color", FFX_RESOURCE_USAGE_READ_ONLY
    );

    if (params.depthImage != VK_NULL_HANDLE) {
        dispatchDesc.depth = CreateFfxResource(
            params.depthImage, params.depthView,
            VK_FORMAT_D32_SFLOAT,
            params.renderWidth, params.renderHeight,
            "Depth", FFX_RESOURCE_USAGE_READ_ONLY
        );
    }

    if (params.motionVectorImage != VK_NULL_HANDLE) {
        dispatchDesc.motionVectors = CreateFfxResource(
            params.motionVectorImage, params.motionVectorView,
            VK_FORMAT_R16G16_SFLOAT,
            params.renderWidth, params.renderHeight,
            "MotionVectors", FFX_RESOURCE_USAGE_READ_ONLY
        );
    }

    if (params.reactiveMaskImage != VK_NULL_HANDLE) {
        dispatchDesc.reactive = CreateFfxResource(
            params.reactiveMaskImage, params.reactiveMaskView,
            VK_FORMAT_R8_UNORM,
            params.renderWidth, params.renderHeight,
            "ReactiveMask", FFX_RESOURCE_USAGE_READ_ONLY
        );
    }

    if (params.transparencyImage != VK_NULL_HANDLE) {
        dispatchDesc.transparencyAndComposition = CreateFfxResource(
            params.transparencyImage, params.transparencyView,
            VK_FORMAT_R8_UNORM,
            params.renderWidth, params.renderHeight,
            "Transparency", FFX_RESOURCE_USAGE_READ_ONLY
        );
    }

    dispatchDesc.upscaleOutput = CreateFfxResource(
        params.outputImage, params.outputView,
        VK_FORMAT_R8G8B8A8_UNORM,
        config_.displayWidth, config_.displayHeight,
        "Output", FFX_RESOURCE_USAGE_UAV
    );

    dispatchDesc.jitterOffset.x = params.jitterX;
    dispatchDesc.jitterOffset.y = params.jitterY;

    dispatchDesc.motionVectorScale.x = params.motionVectorScaleX;
    dispatchDesc.motionVectorScale.y = params.motionVectorScaleY;

    dispatchDesc.renderSize.width = params.renderWidth;
    dispatchDesc.renderSize.height = params.renderHeight;

    dispatchDesc.enableSharpening = params.enableSharpening;
    dispatchDesc.sharpness = params.sharpness;

    dispatchDesc.frameTimeDelta = params.frameTimeDelta;
    dispatchDesc.preExposure = params.preExposure;
    dispatchDesc.reset = params.reset;

    dispatchDesc.cameraNear = params.cameraNear;
    dispatchDesc.cameraFar = params.cameraFar;
    dispatchDesc.cameraFovAngleVertical = params.cameraFovVertical;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    FfxErrorCode result = ffxFsr3ContextDispatchUpscale(&fsr3Context_, &dispatchDesc);

    if (result != FFX_OK) {
        SetError("ffxFsr3ContextDispatchUpscale failed with error: " + std::to_string(result));
        return false;
    }

    frameId_++;
    stats_.frameCount++;
    stats_.upscaleFrameCount++;

    jitterX_ = params.jitterX;
    jitterY_ = params.jitterY;

    if (params.reset) {
        stats_.resetCount++;
    }

    return true;
}

bool FSR3CoreManager::DispatchFrameGeneration(VkCommandBuffer commandBuffer, const FSR3FrameGenParams& params) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        SetError("FSR3 not initialized, cannot dispatch frame generation");
        return false;
    }

    if (!frameGenSupported_) {
        SetError("Frame generation is not supported");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        SetError("Command buffer is null");
        return false;
    }

    if (params.currentColorImage == VK_NULL_HANDLE) {
        SetError("Current color image is null");
        return false;
    }

    if (params.outputImage == VK_NULL_HANDLE) {
        SetError("Output image is null");
        return false;
    }

    FfxFrameGenerationDispatchDescription dispatchDesc{};
    memset(&dispatchDesc, 0, sizeof(dispatchDesc));

    dispatchDesc.commandList = reinterpret_cast<FfxCommandList>(commandBuffer);

    dispatchDesc.presentColor = CreateFfxResource(
        params.currentColorImage, VK_NULL_HANDLE,
        VK_FORMAT_R8G8B8A8_UNORM,
        params.displayWidth, params.displayHeight,
        "PresentColor", FFX_RESOURCE_USAGE_READ_ONLY
    );

    dispatchDesc.outputs[0] = CreateFfxResource(
        params.outputImage, VK_NULL_HANDLE,
        VK_FORMAT_R8G8B8A8_UNORM,
        params.displayWidth, params.displayHeight,
        "FrameGenOutput", FFX_RESOURCE_USAGE_UAV
    );

    dispatchDesc.numInterpolatedFrames = 1;
    dispatchDesc.reset = params.reset;
    dispatchDesc.backBufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    dispatchDesc.minMaxLuminance[0] = 0.0f;
    dispatchDesc.minMaxLuminance[1] = 1.0f;

    FfxErrorCode result = ffxFsr3DispatchFrameGeneration(&dispatchDesc);

    if (result != FFX_OK) {
        SetError("ffxFsr3DispatchFrameGeneration failed with error: " + std::to_string(result));
        return false;
    }

    stats_.frameGenFrameCount++;

    return true;
}

void FSR3CoreManager::ResetHistory() {
    if (initialized_ && contextCreated_) {
        FSR3_LOG_INFO_FMT("Resetting FSR3 history");
        stats_.resetCount++;
    }
}

void FSR3CoreManager::GetJitterOffset(float& outX, float& outY) const {
    JitterGenerator::GetHaltonJitter(frameId_, outX, outY);
}

void FSR3CoreManager::ResetStats() {
    std::lock_guard<std::mutex> lock(mutex_);
    stats_ = {};
    FSR3_LOG_INFO_FMT("FSR3 stats reset");
}

void FSR3CoreManager::SetError(const std::string& error) {
    lastError_ = error;
    FSR3_LOG_ERROR_FMT("%s", error.c_str());
}

void FSR3CoreManager::SetMessageCallback(MessageCallback callback) {
    messageCallback_ = callback;
}

void FSR3CoreManager::MessageCallbackFunc(FfxMsgType type, const wchar_t* message) {
    char buffer[1024];
#ifdef _MSC_VER
    size_t converted = 0;
    wcstombs_s(&converted, buffer, sizeof(buffer), message, _TRUNCATE);
#else
    wcstombs(buffer, message, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';
#endif

    switch (type) {
        case FFX_MESSAGE_TYPE_ERROR:
            FSR3_LOG_ERROR_FMT("[FSR3 Error] %s", buffer);
            break;
        case FFX_MESSAGE_TYPE_WARNING:
            FSR3_LOG_WARN_FMT("[FSR3 Warning] %s", buffer);
            break;
        default:
            FSR3_LOG_INFO_FMT("[FSR3] %s", buffer);
            break;
    }
}

void FSR3CoreManager::GetRenderResolutionFromQuality(FfxFsr3QualityMode qualityMode,
                                                      uint32_t displayWidth, uint32_t displayHeight,
                                                      uint32_t& outRenderWidth, uint32_t& outRenderHeight) {
    float scaleFactor = 1.0f;

    switch (qualityMode) {
        case FFX_FSR3_QUALITY_MODE_QUALITY:
            scaleFactor = 1.0f / 1.5f;
            break;
        case FFX_FSR3_QUALITY_MODE_BALANCED:
            scaleFactor = 1.0f / 1.7f;
            break;
        case FFX_FSR3_QUALITY_MODE_PERFORMANCE:
            scaleFactor = 1.0f / 2.0f;
            break;
        case FFX_FSR3_QUALITY_MODE_ULTRA_PERFORMANCE:
            scaleFactor = 1.0f / 3.0f;
            break;
        default:
            scaleFactor = 1.0f / 1.5f;
            break;
    }

    outRenderWidth = static_cast<uint32_t>(displayWidth * scaleFactor);
    outRenderHeight = static_cast<uint32_t>(displayHeight * scaleFactor);

    outRenderWidth = std::max(outRenderWidth, 1u);
    outRenderHeight = std::max(outRenderHeight, 1u);
}

FSR3ContextGuard::FSR3ContextGuard(VkInstance instance, VkPhysicalDevice physicalDevice,
                                   VkDevice device, VkQueue queue, VkCommandPool pool,
                                   const FSR3Config& config) {
    valid_ = FSR3CoreManager::GetInstance().Initialize(
        instance, physicalDevice, device, queue, pool, config
    );
}

FSR3ContextGuard::~FSR3ContextGuard() {
    if (valid_) {
        FSR3CoreManager::GetInstance().Cleanup();
    }
}

}
}
