#include "fsr3_official_framegen.h"
#include "fsr_log.h"
#include "vulkan_errors.h"
#include "FidelityFX/host/backends/vk/ffx_vk.h"
#include <cstring>
#include <algorithm>

namespace fsr3 {

OfficialFrameGenerationManager::OfficialFrameGenerationManager() {}

OfficialFrameGenerationManager::~OfficialFrameGenerationManager() {
    if (!cleanup()) {
        FSR_LOG_ERROR("OfficialFrameGenerationManager destructor could not destroy all contexts");
    }
}

bool OfficialFrameGenerationManager::initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                                                 VkQueue queue, uint32_t queueFamilyIndex,
                                                 const FrameGenConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        FSR_LOG_WARN("OfficialFrameGenerationManager already initialized");
        return true;
    }

    // Reject null handles before any FFX backend call: the Vulkan backend
    // dereferences device/physicalDevice unconditionally (previously crashed
    // the process with a loader validation failure).
    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("OfficialFrameGenerationManager::initialize called with null Vulkan handles");
        return false;
    }

    device_ = device;
    physicalDevice_ = physicalDevice;
    queue_ = queue;
    queueFamilyIndex_ = queueFamilyIndex;
    config_ = config;

    if (!createBackendInterface()) {
        FSR_LOG_ERROR("Failed to create backend interface");
        return false;
    }

    if (!createOpticalFlowContext()) {
        FSR_LOG_ERROR("Failed to create optical flow context");
        cleanupInternal();
        return false;
    }

    if (!createFrameInterpolationContext()) {
        FSR_LOG_ERROR("Failed to create frame interpolation context");
        cleanupInternal();
        return false;
    }

    if (!createInternalResources()) {
        FSR_LOG_ERROR("Failed to create internal resources");
        cleanupInternal();
        return false;
    }

    initialized_ = true;
    FSR_LOG_INFO("OfficialFrameGenerationManager initialized (%ux%u -> %ux%u)",
                 config.renderWidth, config.renderHeight, config.displayWidth, config.displayHeight);
    return true;
}

bool OfficialFrameGenerationManager::cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);
    return cleanupInternal();
}

bool OfficialFrameGenerationManager::cleanupInternal() {
    bool success = true;
    if (frameInterpolationContextCreated_) {
        const FfxErrorCode result = ffxFrameInterpolationContextDestroy(&frameInterpolationContext_);
        if (result != FFX_OK) {
            FSR_LOG_ERROR("ffxFrameInterpolationContextDestroy failed: %d", result);
            success = false;
        } else {
            frameInterpolationContextCreated_ = false;
        }
    }

    if (opticalFlowContextCreated_) {
        const FfxErrorCode result = ffxOpticalflowContextDestroy(&opticalFlowContext_);
        if (result != FFX_OK) {
            FSR_LOG_ERROR("ffxOpticalflowContextDestroy failed: %d", result);
            success = false;
        } else {
            opticalFlowContextCreated_ = false;
        }
    }

    if (!success) {
        return false;
    }

    // Context teardown releases backend-created views over the external images.
    destroyInternalResources();

    if (scratchBuffer_) {
        free(scratchBuffer_);
        scratchBuffer_ = nullptr;
        scratchBufferSize_ = 0;
    }

    initialized_ = false;
    sharedResourcesTransitioned_ = false;
    interpolationOutputTransitioned_ = false;
    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    queue_ = VK_NULL_HANDLE;
    return true;
}

bool OfficialFrameGenerationManager::prepareFrame(
    VkCommandBuffer commandBuffer, VkImage depthBuffer, VkImage motionVectors,
    float jitterX, float jitterY, float frameTimeDelta,
    float cameraNear, float cameraFar, float cameraFovVertical,
    const FrameGenCameraPose& cameraPose, uint64_t frameId) {
    if (!initialized_) {
        FSR_LOG_ERROR("prepareFrame: not initialized");
        return false;
    }
    if (commandBuffer == VK_NULL_HANDLE || depthBuffer == VK_NULL_HANDLE || motionVectors == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("prepareFrame: null command buffer, depth, or motion vectors");
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    const VkImageLayout sharedOldLayout = sharedResourcesTransitioned_
        ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    const VkPipelineStageFlags sharedOldStage = sharedResourcesTransitioned_
        ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    const VkAccessFlags sharedOldAccess = sharedResourcesTransitioned_ ? VK_ACCESS_SHADER_READ_BIT : 0;
    transitionImageLayout(commandBuffer, resources_.opticalFlowVector,
                          sharedOldLayout, VK_IMAGE_LAYOUT_GENERAL,
                          sharedOldAccess, VK_ACCESS_SHADER_WRITE_BIT,
                          sharedOldStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    transitionImageLayout(commandBuffer, resources_.opticalFlowSCD,
                          sharedOldLayout, VK_IMAGE_LAYOUT_GENERAL,
                          sharedOldAccess, VK_ACCESS_SHADER_WRITE_BIT,
                          sharedOldStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    transitionImageLayout(commandBuffer, resources_.dilatedDepth,
                          sharedOldLayout, VK_IMAGE_LAYOUT_GENERAL,
                          sharedOldAccess, VK_ACCESS_SHADER_WRITE_BIT,
                          sharedOldStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    transitionImageLayout(commandBuffer, resources_.dilatedMotionVectors,
                          sharedOldLayout, VK_IMAGE_LAYOUT_GENERAL,
                          sharedOldAccess, VK_ACCESS_SHADER_WRITE_BIT,
                          sharedOldStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    transitionImageLayout(commandBuffer, resources_.reconstructedPrevDepth,
                          sharedOldLayout, VK_IMAGE_LAYOUT_GENERAL,
                          sharedOldAccess, VK_ACCESS_SHADER_WRITE_BIT,
                          sharedOldStage, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    if (!sharedResourcesTransitioned_) {
        transitionImageLayout(commandBuffer, resources_.disocclusionMask,
                              VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                              0, VK_ACCESS_SHADER_WRITE_BIT,
                              VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }

    FfxResource depthResource = createFfxResourceFromVkImage(
        depthBuffer, VK_NULL_HANDLE, VK_FORMAT_D32_SFLOAT,
        config_.renderWidth, config_.renderHeight, FFX_RESOURCE_STATE_COMPUTE_READ);
    FfxResource motionResource = createFfxResourceFromVkImage(
        motionVectors, VK_NULL_HANDLE, VK_FORMAT_R16G16_SFLOAT,
        config_.renderWidth, config_.renderHeight, FFX_RESOURCE_STATE_COMPUTE_READ);
    FfxResource dilatedDepthResource = createFfxResourceFromVkImage(
        resources_.dilatedDepth, resources_.dilatedDepthView, VK_FORMAT_R32_SFLOAT,
        config_.renderWidth, config_.renderHeight, FFX_RESOURCE_STATE_UNORDERED_ACCESS);
    FfxResource dilatedMotionResource = createFfxResourceFromVkImage(
        resources_.dilatedMotionVectors, resources_.dilatedMotionVectorsView, VK_FORMAT_R16G16_SFLOAT,
        config_.renderWidth, config_.renderHeight, FFX_RESOURCE_STATE_UNORDERED_ACCESS);
    FfxResource reconstructedDepthResource = createFfxResourceFromVkImage(
        resources_.reconstructedPrevDepth, resources_.reconstructedPrevDepthView, VK_FORMAT_R32_UINT,
        config_.renderWidth, config_.renderHeight, FFX_RESOURCE_STATE_UNORDERED_ACCESS);

    FfxFrameInterpolationPrepareDescription prepareDesc{};
    prepareDesc.commandList = reinterpret_cast<FfxCommandList>(commandBuffer);
    prepareDesc.renderSize.width = config_.renderWidth;
    prepareDesc.renderSize.height = config_.renderHeight;
    prepareDesc.jitterOffset = {jitterX, jitterY};
    prepareDesc.motionVectorScale = {
        static_cast<float>(config_.renderWidth), static_cast<float>(config_.renderHeight)};
    prepareDesc.frameTimeDelta = frameTimeDelta;
    prepareDesc.cameraNear = cameraNear;
    prepareDesc.cameraFar = cameraFar;
    prepareDesc.viewSpaceToMetersFactor = 1.0f;
    prepareDesc.cameraFovAngleVertical = cameraFovVertical;
    prepareDesc.depth = depthResource;
    prepareDesc.motionVectors = motionResource;
    prepareDesc.frameID = frameId;
    prepareDesc.dilatedDepth = dilatedDepthResource;
    prepareDesc.dilatedMotionVectors = dilatedMotionResource;
    prepareDesc.reconstructedPrevDepth = reconstructedDepthResource;
    std::copy_n(cameraPose.position, 3, prepareDesc.cameraPosition);
    std::copy_n(cameraPose.up, 3, prepareDesc.cameraUp);
    std::copy_n(cameraPose.right, 3, prepareDesc.cameraRight);
    std::copy_n(cameraPose.forward, 3, prepareDesc.cameraForward);

    const FfxErrorCode result = ffxFrameInterpolationPrepare(&frameInterpolationContext_, &prepareDesc);
    if (result != FFX_OK) {
        FSR_LOG_ERROR("ffxFrameInterpolationPrepare failed: %d", result);
        return false;
    }

    sharedResourcesTransitioned_ = true;
    return true;
}

bool OfficialFrameGenerationManager::computeOpticalFlow(
    VkCommandBuffer commandBuffer, VkImageView currentColor, bool reset) {
    if (!initialized_) {
        FSR_LOG_ERROR("computeOpticalFlow: not initialized");
        return false;
    }
    if (!opticalFlowContextCreated_) {
        FSR_LOG_ERROR("computeOpticalFlow: optical flow context not created");
        return false;
    }
    if (commandBuffer == VK_NULL_HANDLE || currentColor == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("computeOpticalFlow: null command buffer or color view");
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (currentColor != resources_.outputFrameView) {
        FSR_LOG_ERROR("computeOpticalFlow: color view does not match the fed current frame");
        return false;
    }

    // Per FFX SDK documentation (ffx_opticalflow.h):
    // - color: The input color resource (current frame)
    //   * Must be the actual current rendered frame, not a reused resource
    //   * The FFX SDK reads this to compute optical flow between frames
    // - opticalFlowVector: Output vectors (R16G16_SINT, ceil(display/8))
    // - opticalFlowSCD: Output scene change detection (3x1 R32_UINT)
    // - reset: Whether to reset temporal accumulation
    // - backbufferTransferFunction: SRGB for standard displays

    // The caller passes currentColor as a VkImageView.
    // We need to get the underlying VkImage for FFX resource creation.
    // The FFX SDK's ffxGetResourceVK() takes the VkImage handle.

    // For optical flow, the color input must be the current frame.
    // We use the outputFrame which contains the rendered frame after FSR processing.
    // The caller must ensure the rendered frame is copied to outputFrame before calling.

    FfxResource colorResource = createFfxResourceFromVkImage(
        resources_.outputFrame,
        resources_.outputFrameView,
        VK_FORMAT_R8G8B8A8_UNORM,
        config_.displayWidth, config_.displayHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ);

    FfxResource ofVectorResource = createFfxResourceFromVkImage(
        resources_.opticalFlowVector,
        resources_.opticalFlowVectorView,
        VK_FORMAT_R16G16_SINT,
        (config_.displayWidth + 7) / 8, (config_.displayHeight + 7) / 8,
        FFX_RESOURCE_STATE_UNORDERED_ACCESS);

    FfxResource scdResource = createFfxResourceFromVkImage(
        resources_.opticalFlowSCD,
        resources_.opticalFlowSCDView,
        VK_FORMAT_R32_UINT,
        3, 1,
        FFX_RESOURCE_STATE_UNORDERED_ACCESS);

    FfxOpticalflowDispatchDescription dispatchDesc{};
    dispatchDesc.commandList = reinterpret_cast<FfxCommandList>(commandBuffer);
    dispatchDesc.color = colorResource;
    dispatchDesc.opticalFlowVector = ofVectorResource;
    dispatchDesc.opticalFlowSCD = scdResource;
    dispatchDesc.reset = reset;
    dispatchDesc.backbufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    dispatchDesc.minMaxLuminance = {0.0f, 1.0f};

    FfxErrorCode result = ffxOpticalflowContextDispatch(&opticalFlowContext_, &dispatchDesc);
    if (result != FFX_OK) {
        FSR_LOG_ERROR("ffxOpticalflowContextDispatch failed: %d", result);
        return false;
    }

    return true;
}

bool OfficialFrameGenerationManager::dispatchFrameInterpolation(
    VkCommandBuffer commandBuffer, VkImageView currentBackBuffer, VkImageView hudlessColor,
    VkImageView outputImage, float frameTimeDelta, uint64_t frameId, bool reset,
    float cameraNear, float cameraFar, float cameraFovVertical) {
    if (!initialized_) {
        FSR_LOG_ERROR("dispatchFrameInterpolation: not initialized");
        return false;
    }
    if (!frameInterpolationContextCreated_) {
        FSR_LOG_ERROR("dispatchFrameInterpolation: frame interpolation context not created");
        return false;
    }
    if (commandBuffer == VK_NULL_HANDLE || currentBackBuffer == VK_NULL_HANDLE || outputImage == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("dispatchFrameInterpolation: null command buffer or color view");
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (currentBackBuffer != resources_.outputFrameView
            || outputImage != resources_.interpolatedFrameView || hudlessColor != VK_NULL_HANDLE) {
        FSR_LOG_ERROR("dispatchFrameInterpolation: views must identify the fed frame and distinct interpolation output");
        return false;
    }

    // Per FFX SDK documentation (ffx_frameinterpolation.h):
    // - currentBackBuffer: The current rendered frame
    // - currentBackBuffer_HUDLess: The current frame without HUD (for clean interpolation)
    // - output: Where the interpolated frame is written
    // - dilatedDepth: Dilated depth buffer from motion estimation
    // - dilatedMotionVectors: Dilated motion vectors from motion estimation
    // - reconstructPrevNearDepth: Reconstructed previous depth for reprojection
    // - opticalFlowVector: Optical flow vectors from computeOpticalFlow()
    // - opticalFlowSceneChangeDetection: SCD from computeOpticalFlow()

    if (!interpolationOutputTransitioned_) {
        transitionImageLayout(commandBuffer, resources_.interpolatedFrame,
                              VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                              0, VK_ACCESS_SHADER_WRITE_BIT,
                              VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }

    // Per FFX SDK documentation (ffx_frameinterpolation.h):
    // Input resources should be in COMPUTE_READ state
    // Output resource should be in UNORDERED_ACCESS state

    // Current back buffer (rendered frame) - INPUT
    FfxResource backBufferResource = createFfxResourceFromVkImage(
        resources_.outputFrame,
        resources_.outputFrameView,
        VK_FORMAT_R8G8B8A8_UNORM,
        config_.displayWidth, config_.displayHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ);

    // No separate HUD-less texture is supplied. FFX uses currentBackBuffer as
    // the interpolation source and owns its previous-source history internally.
    FfxResource hudlessResource{};

    // Interpolation output is distinct from the current back buffer; aliasing
    // them would bind one VkImage as both SRV and UAV in the same dispatch.
    FfxResource outputResource = createFfxResourceFromVkImage(
        resources_.interpolatedFrame,
        resources_.interpolatedFrameView,
        VK_FORMAT_R8G8B8A8_UNORM,
        config_.displayWidth, config_.displayHeight,
        FFX_RESOURCE_STATE_UNORDERED_ACCESS);

    // Dilated depth - INPUT
    FfxResource dilatedDepthResource = createFfxResourceFromVkImage(
        resources_.dilatedDepth,
        resources_.dilatedDepthView,
        VK_FORMAT_R32_SFLOAT,
        config_.renderWidth, config_.renderHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ);

    // Dilated motion vectors - INPUT
    FfxResource dilatedMVResource = createFfxResourceFromVkImage(
        resources_.dilatedMotionVectors,
        resources_.dilatedMotionVectorsView,
        VK_FORMAT_R16G16_SFLOAT,
        config_.renderWidth, config_.renderHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ);

    // Reconstructed previous depth - INPUT
    FfxResource reconstructedDepthResource = createFfxResourceFromVkImage(
        resources_.reconstructedPrevDepth,
        resources_.reconstructedPrevDepthView,
        VK_FORMAT_R32_UINT,
        config_.renderWidth, config_.renderHeight,
        FFX_RESOURCE_STATE_COMPUTE_READ);

    // Optical flow vectors (from computeOpticalFlow) - INPUT
    FfxResource ofVectorResource = createFfxResourceFromVkImage(
        resources_.opticalFlowVector,
        resources_.opticalFlowVectorView,
        VK_FORMAT_R16G16_SINT,
        (config_.displayWidth + 7) / 8, (config_.displayHeight + 7) / 8,
        FFX_RESOURCE_STATE_COMPUTE_READ);

    // Scene change detection (from computeOpticalFlow) - INPUT
    FfxResource scdResource = createFfxResourceFromVkImage(
        resources_.opticalFlowSCD,
        resources_.opticalFlowSCDView,
        VK_FORMAT_R32_UINT,
        3, 1,
        FFX_RESOURCE_STATE_COMPUTE_READ);

    FfxFrameInterpolationDispatchDescription dispatchDesc{};
    dispatchDesc.flags = 0;
    dispatchDesc.commandList = reinterpret_cast<FfxCommandList>(commandBuffer);
    dispatchDesc.displaySize.width = config_.displayWidth;
    dispatchDesc.displaySize.height = config_.displayHeight;
    dispatchDesc.renderSize.width = config_.renderWidth;
    dispatchDesc.renderSize.height = config_.renderHeight;
    dispatchDesc.currentBackBuffer = backBufferResource;
    dispatchDesc.currentBackBuffer_HUDLess = hudlessResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.dilatedDepth = dilatedDepthResource;
    dispatchDesc.dilatedMotionVectors = dilatedMVResource;
    dispatchDesc.reconstructedPrevDepth = reconstructedDepthResource;
    dispatchDesc.interpolationRect = {0, 0, static_cast<int32_t>(config_.displayWidth), static_cast<int32_t>(config_.displayHeight)};
    dispatchDesc.opticalFlowVector = ofVectorResource;
    dispatchDesc.opticalFlowSceneChangeDetection = scdResource;
    dispatchDesc.opticalFlowBufferSize.width = (config_.displayWidth + 7) / 8;
    dispatchDesc.opticalFlowBufferSize.height = (config_.displayHeight + 7) / 8;
    dispatchDesc.opticalFlowScale = {
        1.0f / static_cast<float>(config_.displayWidth),
        1.0f / static_cast<float>(config_.displayHeight)};
    dispatchDesc.opticalFlowBlockSize = 8;
    dispatchDesc.cameraNear = cameraNear;
    dispatchDesc.cameraFar = cameraFar;
    dispatchDesc.cameraFovAngleVertical = cameraFovVertical;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;
    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.reset = reset;
    dispatchDesc.frameID = frameId;
    dispatchDesc.backBufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    dispatchDesc.minMaxLuminance[0] = 0.0f;
    dispatchDesc.minMaxLuminance[1] = 1.0f;

    FfxErrorCode result = ffxFrameInterpolationDispatch(&frameInterpolationContext_, &dispatchDesc);
    if (result != FFX_OK) {
        FSR_LOG_ERROR("ffxFrameInterpolationDispatch failed: %d", result);
        return false;
    }

    interpolationOutputTransitioned_ = true;
    return true;
}

bool OfficialFrameGenerationManager::createBackendInterface() {
    vkDeviceContext_.vkDevice = device_;
    vkDeviceContext_.vkPhysicalDevice = physicalDevice_;
    vkDeviceContext_.vkDeviceProcAddr = vkGetDeviceProcAddr;

    size_t scratchSize = ffxGetScratchMemorySizeVK(physicalDevice_, MAX_EFFECT_CONTEXTS);
    scratchBuffer_ = malloc(scratchSize);
    if (!scratchBuffer_) {
        FSR_LOG_ERROR("Failed to allocate scratch buffer (%zu bytes)", scratchSize);
        return false;
    }
    scratchBufferSize_ = scratchSize;

    FfxErrorCode result = ffxGetInterfaceVK(
        &backendInterface_, ffxGetDeviceVK(&vkDeviceContext_),
        scratchBuffer_, scratchSize, MAX_EFFECT_CONTEXTS);

    if (result != FFX_OK) {
        FSR_LOG_ERROR("ffxInitializeInterfaceVK failed: %d", result);
        free(scratchBuffer_);
        scratchBuffer_ = nullptr;
        return false;
    }
    return true;
}

bool OfficialFrameGenerationManager::createOpticalFlowContext() {
    FfxOpticalflowContextDescription desc{};
    desc.backendInterface = backendInterface_;
    desc.resolution.width = config_.displayWidth;
    desc.resolution.height = config_.displayHeight;

    FfxErrorCode result = ffxOpticalflowContextCreate(&opticalFlowContext_, &desc);
    if (result != FFX_OK) {
        FSR_LOG_ERROR("ffxOpticalflowContextCreate failed: %d", result);
        return false;
    }
    opticalFlowContextCreated_ = true;
    return true;
}

bool OfficialFrameGenerationManager::createFrameInterpolationContext() {
    FfxFrameInterpolationContextDescription desc{};
    desc.backendInterface = backendInterface_;
    desc.maxRenderSize.width = config_.renderWidth;
    desc.maxRenderSize.height = config_.renderHeight;
    desc.displaySize.width = config_.displayWidth;
    desc.displaySize.height = config_.displayHeight;
    desc.backBufferFormat = config_.backBufferFormat;
    desc.previousInterpolationSourceFormat = config_.backBufferFormat;
    if (config_.depthInverted) desc.flags |= FFX_FRAMEINTERPOLATION_ENABLE_DEPTH_INVERTED;
    if (config_.depthInfinite) desc.flags |= FFX_FRAMEINTERPOLATION_ENABLE_DEPTH_INFINITE;
    if (config_.hdrEnabled) desc.flags |= FFX_FRAMEINTERPOLATION_ENABLE_HDR_COLOR_INPUT;
    if (config_.debugEnabled) desc.flags |= FFX_FRAMEINTERPOLATION_ENABLE_DEBUG_CHECKING;

    FfxErrorCode result = ffxFrameInterpolationContextCreate(&frameInterpolationContext_, &desc);
    if (result != FFX_OK) {
        FSR_LOG_ERROR("ffxFrameInterpolationContextCreate failed: %d", result);
        return false;
    }
    frameInterpolationContextCreated_ = true;
    return true;
}

bool OfficialFrameGenerationManager::createInternalResources() {
    uint32_t w = config_.renderWidth;
    uint32_t h = config_.renderHeight;

    const uint32_t displayW = config_.displayWidth;
    const uint32_t displayH = config_.displayHeight;
    if (!createVkImage((displayW + 7) / 8, (displayH + 7) / 8, VK_FORMAT_R16G16_SINT,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                       &resources_.opticalFlowVector, &resources_.opticalFlowVectorView,
                       &resources_.opticalFlowVectorMemory)) return false;

    if (!createVkImage(3, 1, VK_FORMAT_R32_UINT,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                       &resources_.opticalFlowSCD, &resources_.opticalFlowSCDView,
                       &resources_.opticalFlowSCDMemory)) return false;

    if (!createVkImage(w, h, VK_FORMAT_R32_SFLOAT,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                       &resources_.dilatedDepth, &resources_.dilatedDepthView,
                       &resources_.dilatedDepthMemory)) return false;

    if (!createVkImage(w, h, VK_FORMAT_R16G16_SFLOAT,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                       &resources_.dilatedMotionVectors, &resources_.dilatedMotionVectorsView,
                       &resources_.dilatedMotionVectorsMemory)) return false;

    if (!createVkImage(w, h, VK_FORMAT_R32_UINT,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                       &resources_.reconstructedPrevDepth, &resources_.reconstructedPrevDepthView,
                       &resources_.reconstructedPrevDepthMemory)) return false;

    if (!createVkImage(w, h, VK_FORMAT_R8_UNORM,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                       &resources_.disocclusionMask, &resources_.disocclusionMaskView,
                       &resources_.disocclusionMaskMemory)) return false;

    const VkImageUsageFlags colorUsage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT
        | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!createVkImage(displayW, displayH, VK_FORMAT_R8G8B8A8_UNORM, colorUsage,
                       &resources_.outputFrame, &resources_.outputFrameView,
                       &resources_.outputFrameMemory)) return false;

    if (!createVkImage(displayW, displayH, VK_FORMAT_R8G8B8A8_UNORM, colorUsage,
                       &resources_.interpolatedFrame, &resources_.interpolatedFrameView,
                       &resources_.interpolatedFrameMemory)) return false;

    return true;
}

void OfficialFrameGenerationManager::destroyInternalResources() {
    auto destroyImage = [this](VkImage& img, VkImageView& view, VkDeviceMemory& mem) {
        if (view != VK_NULL_HANDLE) vkDestroyImageView(device_, view, nullptr);
        if (img != VK_NULL_HANDLE) vkDestroyImage(device_, img, nullptr);
        if (mem != VK_NULL_HANDLE) vkFreeMemory(device_, mem, nullptr);
        img = VK_NULL_HANDLE; view = VK_NULL_HANDLE; mem = VK_NULL_HANDLE;
    };

    destroyImage(resources_.opticalFlowVector, resources_.opticalFlowVectorView, resources_.opticalFlowVectorMemory);
    destroyImage(resources_.opticalFlowSCD, resources_.opticalFlowSCDView, resources_.opticalFlowSCDMemory);
    destroyImage(resources_.dilatedDepth, resources_.dilatedDepthView, resources_.dilatedDepthMemory);
    destroyImage(resources_.dilatedMotionVectors, resources_.dilatedMotionVectorsView, resources_.dilatedMotionVectorsMemory);
    destroyImage(resources_.reconstructedPrevDepth, resources_.reconstructedPrevDepthView, resources_.reconstructedPrevDepthMemory);
    destroyImage(resources_.disocclusionMask, resources_.disocclusionMaskView, resources_.disocclusionMaskMemory);
    destroyImage(resources_.outputFrame, resources_.outputFrameView, resources_.outputFrameMemory);
    destroyImage(resources_.interpolatedFrame, resources_.interpolatedFrameView, resources_.interpolatedFrameMemory);
}

FfxResource OfficialFrameGenerationManager::createFfxResourceFromVkImage(
    VkImage image, VkImageView imageView, VkFormat format,
    uint32_t width, uint32_t height, FfxResourceStates state) {
    return ffxCreateResourceFromVkImage(image, imageView, format, width, height, state);
}

bool OfficialFrameGenerationManager::createVkImage(
    uint32_t width, uint32_t height, VkFormat format,
    VkImageUsageFlags usage, VkImage* image, VkImageView* imageView, VkDeviceMemory* memory) {
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = format;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = usage;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(device_, &imageInfo, nullptr, image) != VK_SUCCESS) {
        FSR_LOG_ERROR("createVkImage: vkCreateImage failed");
        return false;
    }

    VkMemoryRequirements memReq;
    vkGetImageMemoryRequirements(device_, *image, &memReq);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

    uint32_t memTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReq.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            memTypeIndex = i;
            break;
        }
    }
    if (memTypeIndex == UINT32_MAX) {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if (memReq.memoryTypeBits & (1 << i)) {
                memTypeIndex = i;
                break;
            }
        }
    }

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = memTypeIndex;

    if (vkAllocateMemory(device_, &allocInfo, nullptr, memory) != VK_SUCCESS) {
        FSR_LOG_ERROR("createVkImage: vkAllocateMemory failed");
        vkDestroyImage(device_, *image, nullptr);
        *image = VK_NULL_HANDLE;
        return false;
    }

    if (vkBindImageMemory(device_, *image, *memory, 0) != VK_SUCCESS) {
        FSR_LOG_ERROR("createVkImage: vkBindImageMemory failed");
        vkFreeMemory(device_, *memory, nullptr);
        vkDestroyImage(device_, *image, nullptr);
        *memory = VK_NULL_HANDLE;
        *image = VK_NULL_HANDLE;
        return false;
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = *image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = (format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_D16_UNORM)
        ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;

    if (vkCreateImageView(device_, &viewInfo, nullptr, imageView) != VK_SUCCESS) {
        FSR_LOG_ERROR("createVkImage: vkCreateImageView failed");
        vkFreeMemory(device_, *memory, nullptr);
        vkDestroyImage(device_, *image, nullptr);
        *memory = VK_NULL_HANDLE;
        *image = VK_NULL_HANDLE;
        return false;
    }

    return true;
}

void OfficialFrameGenerationManager::transitionImageLayout(
    VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
    VkAccessFlags srcAccess, VkAccessFlags dstAccess,
    VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage, uint32_t mipLevels) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.image = image;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.levelCount = mipLevels;
    barrier.subresourceRange.layerCount = 1;

    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void OfficialFrameGenerationManager::transitionImageLayoutDepth(
    VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
    VkAccessFlags srcAccess, VkAccessFlags dstAccess,
    VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage, uint32_t mipLevels) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.image = image;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    barrier.subresourceRange.levelCount = mipLevels;
    barrier.subresourceRange.layerCount = 1;

    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

// Free functions

FfxResource ffxCreateResourceFromVkImage(VkImage image, VkImageView /*imageView*/,
                                            VkFormat format, uint32_t width, uint32_t height,
                                            FfxResourceStates state) {
    // Per FFX SDK documentation (ffx_vk.h):
    // Use ffxGetResourceVK() to properly create an FfxResource from a Vulkan image.
    // This ensures the resource is properly described for the FFX backend.

    FfxResourceDescription desc{};
    desc.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    desc.format = vkFormatToFfxSurfaceFormat(format);
    desc.width = width;
    desc.height = height;
    desc.depth = 1;
    desc.mipCount = 1;
    desc.flags = FFX_RESOURCE_FLAGS_NONE;
    desc.usage = (state == FFX_RESOURCE_STATE_UNORDERED_ACCESS)
        ? FFX_RESOURCE_USAGE_UAV : FFX_RESOURCE_USAGE_READ_ONLY;
    if (format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_D16_UNORM) {
        desc.usage = static_cast<FfxResourceUsage>(desc.usage | FFX_RESOURCE_USAGE_DEPTHTARGET);
    }

    // Use the proper FFX SDK function to create the resource
    // The name parameter is used for debugging
    wchar_t name[FFX_RESOURCE_NAME_SIZE] = L"VkImage";
    return ffxGetResourceVK(reinterpret_cast<void*>(image), desc, name, state);
}

VkFormat ffxSurfaceFormatToVkFormat(FfxSurfaceFormat format) {
    switch (format) {
        case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
        case FFX_SURFACE_FORMAT_R8G8B8A8_SRGB: return VK_FORMAT_R8G8B8A8_SRGB;
        case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
        case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT: return VK_FORMAT_R32G32B32A32_SFLOAT;
        case FFX_SURFACE_FORMAT_R16_FLOAT: return VK_FORMAT_R16_SFLOAT;
        case FFX_SURFACE_FORMAT_R32_FLOAT: return VK_FORMAT_R32_SFLOAT;
        case FFX_SURFACE_FORMAT_R8_UNORM: return VK_FORMAT_R8_UNORM;
        case FFX_SURFACE_FORMAT_R8G8_UNORM: return VK_FORMAT_R8G8_UNORM;
        case FFX_SURFACE_FORMAT_R16G16_FLOAT: return VK_FORMAT_R16G16_SFLOAT;
        case FFX_SURFACE_FORMAT_R16G16_SINT: return VK_FORMAT_R16G16_SINT;
        case FFX_SURFACE_FORMAT_R32_UINT: return VK_FORMAT_R32_UINT;
        default: return VK_FORMAT_UNDEFINED;
    }
}

FfxSurfaceFormat vkFormatToFfxSurfaceFormat(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM: return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_SRGB: return FFX_SURFACE_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_R16_SFLOAT: return FFX_SURFACE_FORMAT_R16_FLOAT;
        case VK_FORMAT_R32_SFLOAT: return FFX_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_R8_UNORM: return FFX_SURFACE_FORMAT_R8_UNORM;
        case VK_FORMAT_R8G8_UNORM: return FFX_SURFACE_FORMAT_R8G8_UNORM;
        case VK_FORMAT_R16G16_SFLOAT: return FFX_SURFACE_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R16G16_SINT: return FFX_SURFACE_FORMAT_R16G16_SINT;
        case VK_FORMAT_R32_UINT: return FFX_SURFACE_FORMAT_R32_UINT;
        default: return FFX_SURFACE_FORMAT_UNKNOWN;
    }
}

} // namespace fsr3