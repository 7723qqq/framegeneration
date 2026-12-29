#include "fsr4_dispatch.h"
#include "fsr4_vulkan_backend.h"
#include "fsr4_shader_compiler.h"
#include "fsr4_inference_profiler.h"
#include "fsr4_log.h"
#include "fsr4_ray_denoiser.h"
#include "fsr4_neural_radiance_cache.h"
#include "fsr4_onnx_inference.h"

#include <cstring>
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace fsr4 {
namespace vulkan {

// ============================================================================
// Helper Functions
// ============================================================================

bool transitionImageLayout(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout,
                          VkImageLayout newLayout, VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                          VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    if (cmd == VK_NULL_HANDLE || image == VK_NULL_HANDLE) {
        return false;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;

    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    return true;
}

void copyImage(VkCommandBuffer cmd, VkImage src, VkImage dst,
               uint32_t width, uint32_t height,
               VkImageLayout srcLayout, VkImageLayout dstLayout) {
    if (cmd == VK_NULL_HANDLE || src == VK_NULL_HANDLE || dst == VK_NULL_HANDLE) {
        return;
    }

    VkImageCopy region = {};
    region.srcOffset = {0, 0, 0};
    region.dstOffset = {0, 0, 0};
    region.extent = {width, height, 1};
    region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.mipLevel = 0;
    region.srcSubresource.baseArrayLayer = 0;
    region.srcSubresource.layerCount = 1;
    region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.dstSubresource.mipLevel = 0;
    region.dstSubresource.baseArrayLayer = 0;
    region.dstSubresource.layerCount = 1;

    vkCmdCopyImage(cmd, src, srcLayout, dst, dstLayout, 1, &region);
}

// ============================================================================
// Utility Function
// ============================================================================

static uint32_t findMemoryType(VkPhysicalDevice physicalDevice,
                               uint32_t typeFilter,
                               VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    return UINT32_MAX;
}

// ============================================================================
// Dispatcher Implementation
// ============================================================================

Dispatcher::Dispatcher()
    : backend_(nullptr)
    , initialized_(false)
    , pipelinesCreated_(false)
    , spdDescriptorSet_(VK_NULL_HANDLE)
    , rcasDescriptorSet_(VK_NULL_HANDLE)
    , constantsBuffer_(VK_NULL_HANDLE)
    , constantsMemory_(VK_NULL_HANDLE)
{
}

Dispatcher::~Dispatcher() {
    shutdown();
}

bool Dispatcher::initialize(VulkanBackendImpl* backend) {
    if (initialized_) {
        FSR4_LOG_WARN("[FSR4 Dispatch] Already initialized");
        return true;
    }

    if (backend == nullptr) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Invalid backend");
        return false;
    }

    backend_ = backend;

    // Create constants buffer
    if (!createConstantsBuffer()) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to create constants buffer");
        return false;
    }

    // Allocate descriptor set for MLSR
    if (!backend_->allocateDescriptorSets(descriptorSet_)) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to allocate descriptor set");
        return false;
    }

    // Allocate descriptor set for SPD
    if (!backend_->allocateDescriptorSets(spdDescriptorSet_)) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to allocate SPD descriptor set");
        return false;
    }

    // Allocate descriptor set for RCAS
    if (!backend_->allocateDescriptorSets(rcasDescriptorSet_)) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to allocate RCAS descriptor set");
        return false;
    }

    // Initialize ray denoiser (lazy - will initialize on first use if needed)
    rayDenoiserInitialized_ = false;

    // Initialize radiance cache (lazy - will initialize on first use if needed)
    radianceCacheInitialized_ = false;

    // Initialize strapdown inertial navigation system for MVTSC (FSR4-02)
    StrapdownInertialSystem::Config insConfig = {};
    insConfig.deltaTimeScaleMin = 0.5f;
    insConfig.deltaTimeScaleMax = 2.0f;
    insConfig.velocityDamping = 0.98f;
    insConfig.orientationSmoothing = 0.95f;
    insConfig.enableTimeScaleCorrection = true;
    strapdownINS_.initialize(insConfig);
    strapdownINSInitialized_ = true;
    FSR4_LOG_INFO("[FSR4 Dispatch] Strapdown INS initialized for MVTSC");

    initialized_ = true;
    FSR4_LOG_INFO("[FSR4 Dispatch] Dispatcher initialized");
    return true;
}

void Dispatcher::shutdown() {
    if (!initialized_) return;

    destroyConstantsBuffer();

    if (descriptorSet_ != VK_NULL_HANDLE) {
        // Descriptor set is freed when descriptor pool is destroyed
        descriptorSet_ = VK_NULL_HANDLE;
    }

    spdDescriptorSet_ = VK_NULL_HANDLE;
    rcasDescriptorSet_ = VK_NULL_HANDLE;

    // Shutdown ray-tracing modules
    if (rayDenoiserInitialized_) {
        RayDenoiserShutdown();
        rayDenoiserInitialized_ = false;
    }

    if (radianceCacheInitialized_) {
        RadianceCacheShutdown();
        radianceCacheInitialized_ = false;
    }

    // Shutdown strapdown inertial navigation system
    if (strapdownINSInitialized_) {
        strapdownINS_.shutdown();
        strapdownINSInitialized_ = false;
    }

    initialized_ = false;
    historyValid_ = false;
    backend_ = nullptr;
}

bool Dispatcher::createConstantsBuffer() {
    if (backend_ == nullptr || backend_->device == VK_NULL_HANDLE) {
        return false;
    }

    VkDeviceSize bufferSize = sizeof(FSR4Constants);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = bufferSize;
    bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(backend_->device, &bufferInfo, nullptr, &constantsBuffer_);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to create constants buffer: %d", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(backend_->device, constantsBuffer_, &memRequirements);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(backend_->physicalDevice,
                                               memRequirements.memoryTypeBits,
                                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    result = vkAllocateMemory(backend_->device, &allocInfo, nullptr, &constantsMemory_);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to allocate constants memory: %d", result);
        vkDestroyBuffer(backend_->device, constantsBuffer_, nullptr);
        return false;
    }

    result = vkBindBufferMemory(backend_->device, constantsBuffer_, constantsMemory_, 0);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to bind constants memory: %d", result);
        vkFreeMemory(backend_->device, constantsMemory_, nullptr);
        vkDestroyBuffer(backend_->device, constantsBuffer_, nullptr);
        return false;
    }

    FSR4_LOG_INFO("[FSR4 Dispatch] Constants buffer created: %zu bytes", bufferSize);
    return true;
}

void Dispatcher::destroyConstantsBuffer() {
    if (backend_ == nullptr || backend_->device == VK_NULL_HANDLE) {
        return;
    }

    if (constantsBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(backend_->device, constantsBuffer_, nullptr);
        constantsBuffer_ = VK_NULL_HANDLE;
    }

    if (constantsMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(backend_->device, constantsMemory_, nullptr);
        constantsMemory_ = VK_NULL_HANDLE;
    }
}

bool Dispatcher::updateConstants(const DispatchParams& params) {
    if (constantsBuffer_ == VK_NULL_HANDLE || constantsMemory_ == VK_NULL_HANDLE) {
        return false;
    }

    FSR4Constants constants = {};
    constants.renderWidth = params.renderWidth;
    constants.renderHeight = params.renderHeight;
    constants.displayWidth = params.displayWidth;
    constants.displayHeight = params.displayHeight;
    constants.jitterX = params.jitterX;
    constants.jitterY = params.jitterY;
    constants.motionVectorScaleX = params.motionVectorScaleX;
    constants.motionVectorScaleY = params.motionVectorScaleY;
    constants.sharpness = params.sharpness;
    constants.cameraNear = params.cameraNear;
    constants.cameraFar = params.cameraFar;
    constants.cameraFovVertical = params.cameraFovVertical;
    constants.frameTimeDelta = params.frameTimeDelta;
    constants.enableSharpening = params.enableSharpening ? 1 : 0;
    constants.flags = static_cast<uint32_t>(params.flags);

    // Motion Vector Time Scale Correction (FSR4-02)
    // Clamp deltaTimeScale to [0.5, 2.0] for safety
    constants.deltaTimeScale = std::clamp(params.deltaTimeScale, 0.5f, 2.0f);
    constants.targetFrameTimeMs = params.targetFrameTimeMs;
    constants.actualFrameTimeMs = params.actualFrameTimeMs;
    constants.viewSpaceToMetersFactor = params.viewSpaceToMetersFactor;
    constants.preExposure = params.preExposure;
    constants.hasExposureTexture = params.exposureView != VK_NULL_HANDLE ? 1u : 0u;
    constants.reset = params.reset ? 1u : 0u;
    constants.frameIndex = params.frameIndex;

    void* data = nullptr;
    VkResult result = vkMapMemory(backend_->device, constantsMemory_, 0, sizeof(constants), 0, &data);
    if (result != VK_SUCCESS || data == nullptr) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to map constants buffer: %d", result);
        return false;
    }
    memcpy(data, &constants, sizeof(constants));
    vkUnmapMemory(backend_->device, constantsMemory_);
    return true;
}

bool Dispatcher::dispatch(const DispatchParams& params) {
    if (!isReady()) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Dispatcher not ready");
        return false;
    }

    // Helper to create views if missing
    VkImageView colorView = params.colorView;
    VkImageView depthView = params.depthView;
    VkImageView mvView = params.motionVectorView;
    VkImageView exposureView = params.exposureView;
    VkImageView reactiveView = params.reactiveMaskView;
    VkImageView transparencyView = params.transparencyMaskView;
    VkImageView outputView = params.outputView;

    // Temporary views to be destroyed at the end of this function
    std::vector<VkImageView> tempViews;
    auto destroyTempViews = [&]() {
        for (VkImageView view : tempViews) {
            vkDestroyImageView(backend_->device, view, nullptr);
        }
    };

    if (params.colorImage == VK_NULL_HANDLE || params.depthImage == VK_NULL_HANDLE
            || params.motionVectorImage == VK_NULL_HANDLE || params.reactiveMaskImage == VK_NULL_HANDLE
            || params.transparencyMaskImage == VK_NULL_HANDLE || params.outputImage == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Incomplete temporal image inputs");
        return false;
    }

    if (colorView == VK_NULL_HANDLE) {
        if (!createImageView(backend_->device, params.colorImage, params.colorFormat, VK_IMAGE_ASPECT_COLOR_BIT, colorView)) {
            return false;
        }
        tempViews.push_back(colorView);
    }
    if (depthView == VK_NULL_HANDLE) {
        if (!createImageView(backend_->device, params.depthImage, params.depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT, depthView)) {
            destroyTempViews();
            return false;
        }
        tempViews.push_back(depthView);
    }
    if (mvView == VK_NULL_HANDLE) {
        if (!createImageView(backend_->device, params.motionVectorImage, params.motionVectorFormat, VK_IMAGE_ASPECT_COLOR_BIT, mvView)) {
            destroyTempViews();
            return false;
        }
        tempViews.push_back(mvView);
    }
    if (exposureView == VK_NULL_HANDLE && params.exposureImage != VK_NULL_HANDLE) {
        if (!createImageView(backend_->device, params.exposureImage, params.exposureFormat, VK_IMAGE_ASPECT_COLOR_BIT, exposureView)) {
            destroyTempViews();
            return false;
        }
        tempViews.push_back(exposureView);
    }
    if (reactiveView == VK_NULL_HANDLE) {
        if (!createImageView(backend_->device, params.reactiveMaskImage, params.reactiveMaskFormat, VK_IMAGE_ASPECT_COLOR_BIT, reactiveView)) {
            destroyTempViews();
            return false;
        }
        tempViews.push_back(reactiveView);
    }
    if (transparencyView == VK_NULL_HANDLE) {
        if (!createImageView(backend_->device, params.transparencyMaskImage, params.transparencyMaskFormat, VK_IMAGE_ASPECT_COLOR_BIT, transparencyView)) {
            destroyTempViews();
            return false;
        }
        tempViews.push_back(transparencyView);
    }
    if (outputView == VK_NULL_HANDLE) {
        if (!createImageView(backend_->device, params.outputImage, params.outputFormat, VK_IMAGE_ASPECT_COLOR_BIT, outputView)) {
            destroyTempViews();
            return false;
        }
        tempViews.push_back(outputView);
    }

    // Update params with views
    DispatchParams updatedParams = params;
    updatedParams.colorView = colorView;
    updatedParams.depthView = depthView;
    updatedParams.motionVectorView = mvView;
    updatedParams.exposureView = exposureView;
    updatedParams.reactiveMaskView = reactiveView;
    updatedParams.transparencyMaskView = transparencyView;
    updatedParams.outputView = outputView;

    FSR4_LOG_DEBUG("[FSR4 Dispatch] Dispatching FSR4 upscaling: %ux%u -> %ux%u",
                   updatedParams.renderWidth, updatedParams.renderHeight,
                   updatedParams.displayWidth, updatedParams.displayHeight);

    // Update Strapdown INS for Motion Vector Time Scale Correction (FSR4-02)
    if (strapdownINSInitialized_) {
        StrapdownInertialSystem::CameraParameters camParams = {};
        camParams.cameraNear = params.cameraNear;
        camParams.cameraFar = params.cameraFar;
        camParams.fovVertical = params.cameraFovVertical;
        strapdownINS_.setCameraParameters(camParams);
        strapdownINS_.setViewSpaceToMetersFactor(params.viewSpaceToMetersFactor);

        glm::vec3 cameraRight(params.cameraRight[0], params.cameraRight[1], params.cameraRight[2]);
        glm::vec3 cameraUp(params.cameraUp[0], params.cameraUp[1], params.cameraUp[2]);
        glm::vec3 cameraForward(params.cameraForward[0], params.cameraForward[1], params.cameraForward[2]);
        glm::vec3 cameraPosition(params.cameraPosition[0], params.cameraPosition[1], params.cameraPosition[2]);
        glm::mat3 cameraBasis(cameraRight, cameraUp, -cameraForward);
        strapdownINS_.update(
            params.frameIndex,
            params.frameTimeDelta,
            glm::quat_cast(cameraBasis),
            cameraPosition,
            glm::vec3(0.0f)
        );

        if (params.motionVectorImage != VK_NULL_HANDLE) {
            float timeScale = strapdownINS_.getTimeScaleCorrectionFactor();
            float viewSpaceToMeters = strapdownINS_.computeViewSpaceToMetersFactor(
                params.cameraNear, params.cameraFovVertical);
            float correctionFactor = timeScale * viewSpaceToMeters;

            updatedParams.motionVectorScaleX *= correctionFactor;
            updatedParams.motionVectorScaleY *= correctionFactor;

            FSR4_LOG_DEBUG("[FSR4 Dispatch] MVTSC: scale=(%.3f, %.3f), timeScale=%.3f",
                           updatedParams.motionVectorScaleX, updatedParams.motionVectorScaleY,
                           timeScale);
        }
    }

    // Dispatch Ray Denoiser if enabled (for ray-traced input cleanup)
    if (updatedParams.enableRayDenoiser && updatedParams.rayHitImage != VK_NULL_HANDLE) {
        if (!dispatchRayDenoiser(updatedParams)) {
            FSR4_LOG_WARN("[FSR4 Dispatch] Ray denoiser failed, continuing without it");
        }
    }

    // Dispatch Neural Radiance Cache if enabled (for ray-traced reflections)
    if (updatedParams.enableRadianceCache && updatedParams.rayHitImage != VK_NULL_HANDLE) {
        if (!dispatchRadianceCache(updatedParams)) {
            FSR4_LOG_WARN("[FSR4 Dispatch] Radiance cache failed, continuing without it");
        }
    }

    // Dispatch MLSR inference
    bool result = dispatchMLSR(updatedParams);

    // Sharpening is consumed by fsr4_ai_upscale.comp through constants.

    // Cleanup temporary views
    for (auto view : tempViews) {
        vkDestroyImageView(backend_->device, view, nullptr);
    }

    return result;
}

bool Dispatcher::dispatchMLSR(const DispatchParams& params) {
    if (params.commandBuffer == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Invalid command buffer");
        return false;
    }

    if (backend_ == nullptr || backend_->device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Backend not initialized");
        return false;
    }

    // Get MLSR shader
    ShaderModule* mlsrShader = nullptr;
    if (backend_->shaderManager != nullptr) {
        mlsrShader = backend_->shaderManager->getMLSRShader();
    }

    if (mlsrShader == nullptr || mlsrShader->module == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] MLSR shader not loaded");
        return false;
    }

    if (backend_->m_mlSrPipeline == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] MLSR pipeline not created");
        return false;
    }

    VkCommandBuffer cmd = params.commandBuffer;

    // Begin profiling if available
    if (profiler_ != nullptr) {
        profiler_->beginInference(cmd, params.frameIndex);
    }

    // The zero-copy owner has already transitioned color/depth/motion/masks to
    // SHADER_READ_ONLY_OPTIMAL before this dispatch is recorded.

    if (params.exposureView == VK_NULL_HANDLE
            && !transitionImageLayout(cmd, backend_->internalResources.defaultExposureImage,
                                      VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                      0, VK_ACCESS_SHADER_READ_BIT,
                                      VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT)) {
        return false;
    }

    if (params.historyImage == VK_NULL_HANDLE || params.historyView == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] History image/view not initialized");
        return false;
    }

    DispatchParams historyParams = params;
    historyParams.reset = params.reset || !historyValid_;
    if (historyParams.reset) {
        if (!transitionImageLayout(cmd, params.historyImage, VK_IMAGE_LAYOUT_UNDEFINED,
                                   VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT)) {
            return false;
        }
        VkClearColorValue clearValue = {{0.0f, 0.0f, 0.0f, 1.0f}};
        VkImageSubresourceRange clearRange = {};
        clearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        clearRange.levelCount = 1;
        clearRange.layerCount = 1;
        vkCmdClearColorImage(cmd, params.historyImage, VK_IMAGE_LAYOUT_GENERAL, &clearValue, 1, &clearRange);
        historyValid_ = false;
    }

    // 2. Update constants buffer
    if (!updateConstants(historyParams)) {
        return false;
    }

    // 3. Update descriptor set with current resources
    FSR4InputResources inputRes = {};
    inputRes.colorImage = params.colorImage;
    inputRes.colorView = params.colorView;
    inputRes.depthImage = params.depthImage;
    inputRes.depthView = params.depthView;
    inputRes.motionVectorImage = params.motionVectorImage;
    inputRes.motionVectorView = params.motionVectorView;
    inputRes.exposureImage = params.exposureImage;
    inputRes.exposureView = params.exposureView;
    inputRes.reactiveMaskImage = params.reactiveMaskImage;
    inputRes.reactiveMaskView = params.reactiveMaskView;
    inputRes.transparencyMaskImage = params.transparencyMaskImage;
    inputRes.transparencyMaskView = params.transparencyMaskView;
    inputRes.outputImage = params.outputImage;
    inputRes.outputView = params.outputView;
    inputRes.colorImageOwned = false; // We don't own these images

    FSR4InternalResources internalRes = {};
    internalRes.historyView = params.historyView;
    internalRes.defaultExposureView = backend_->internalResources.defaultExposureView;
    internalRes.mlsrOutputView = params.mlsrOutputView;

    backend_->updateDescriptorSet(descriptorSet_, inputRes, internalRes, constantsBuffer_);

    // 4. Bind compute pipeline
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, backend_->m_mlSrPipeline);

    // 4. Bind descriptor set
    if (descriptorSet_ != VK_NULL_HANDLE) {
        vkCmdBindDescriptorSets(cmd,
                                VK_PIPELINE_BIND_POINT_COMPUTE,
                                backend_->pipelineLayout,
                                0, 1, &descriptorSet_,
                                0, nullptr);
    }

    // 5. Bind push constants (if needed for dynamic data not in UB)
    // Note: Full constants are in the UBO, but we could use push constants for frequently changing data

    // 6. Calculate work group sizes
    // FSR4 uses 16x16 tile size for MLSR
    uint32_t tileSizeX = 16;
    uint32_t tileSizeY = 16;

    // Dispatch over the render resolution (input to MLSR)
    uint32_t groupCountX = (params.displayWidth + tileSizeX - 1) / tileSizeX;
    uint32_t groupCountY = (params.displayHeight + tileSizeY - 1) / tileSizeY;

    // 7. Dispatch MLSR - either AI inference or shader-based upscaling
    // Skip ONNX inference if it has consistently failed
    bool skipOnnxInference = backend_->inferenceFailedOnce && 
                            backend_->inferenceFailureCount >= 3;
    
    if (!skipOnnxInference && 
        backend_->inferenceEnabled && 
        backend_->inferenceEngine && 
        backend_->inferenceEngine->isInferenceAvailable()) {
aiInferencePath:
        FSR4_LOG_DEBUG("[FSR4 Dispatch] AI Inference enabled, running ONNX upscaling");

        // Get input/output sizes for ONNX inference
        TensorShape inputShape = backend_->inferenceEngine->getInputShape();
        TensorShape outputShape = backend_->inferenceEngine->getOutputShape();

        // Check if we have valid shapes
        if (inputShape.elementCount == 0 || outputShape.elementCount == 0) {
            FSR4_LOG_WARN("[FSR4 Dispatch] Invalid ONNX tensor shapes, falling back to shader");
            goto shaderUpscale;
        }

        // Calculate pixel counts
        uint32_t inputPixels = params.renderWidth * params.renderHeight;
        uint32_t outputPixels = params.displayWidth * params.displayHeight;

        // Verify shapes match expected dimensions
        if (inputShape.elementCount != inputPixels * 4 || outputShape.elementCount != outputPixels * 4) {
            FSR4_LOG_WARN("[FSR4 Dispatch] ONNX tensor shape mismatch: input=%zu expected=%u, output=%zu expected=%u",
                         inputShape.elementCount, inputPixels * 4,
                         outputShape.elementCount, outputPixels * 4);
            // Continue anyway - model may have different expected layout
        }

        // Transition input image to transfer src optimal for reading
        transitionImageLayout(cmd, params.colorImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                              VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                              VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                              VK_PIPELINE_STAGE_TRANSFER_BIT);

        // Copy input image to staging buffer
        VkBufferImageCopy copyRegion = {};
        copyRegion.bufferOffset = 0;
        copyRegion.bufferRowLength = params.renderWidth;
        copyRegion.bufferImageHeight = params.renderHeight;
        copyRegion.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copyRegion.imageSubresource.mipLevel = 0;
        copyRegion.imageSubresource.baseArrayLayer = 0;
        copyRegion.imageSubresource.layerCount = 1;
        copyRegion.imageOffset = {0, 0, 0};
        copyRegion.imageExtent = {params.renderWidth, params.renderHeight, 1};

        vkCmdCopyImageToBuffer(cmd, params.colorImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              backend_->internalResources.mlsrBuffer->stagingBuffer, 1, &copyRegion);

        // Insert memory barrier to ensure copy completes before reading
        VkMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                            0, 1, &barrier, 0, nullptr, 0, nullptr);

        // Transition back to shader read optimal
        transitionImageLayout(cmd, params.colorImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT,
                              VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                              VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        // Map the staging buffer and run ONNX inference
        void* stagingPtr = nullptr;
        VkResult result = vkMapMemory(backend_->device, backend_->internalResources.mlsrBuffer->stagingMemory,
                                     0, VK_WHOLE_SIZE, 0, &stagingPtr);

        if (result == VK_SUCCESS && stagingPtr != nullptr) {
            // Allocate temporary buffers for inference
            std::vector<float> inputBuffer(inputShape.elementCount);
            std::vector<float> outputBuffer(outputShape.elementCount);

            // Convert RGBA to model input format (RGBA to RGBH or similar)
            // For now, copy RGBA directly - preprocessing is model-dependent
            const float* srcPixels = static_cast<const float*>(stagingPtr);
            for (size_t i = 0; i < inputPixels && i < inputShape.elementCount / 4; i++) {
                inputBuffer[i * 4 + 0] = srcPixels[i * 4 + 0];
                inputBuffer[i * 4 + 1] = srcPixels[i * 4 + 1];
                inputBuffer[i * 4 + 2] = srcPixels[i * 4 + 2];
                inputBuffer[i * 4 + 3] = srcPixels[i * 4 + 3]; // Alpha passthrough
            }

            // Run ONNX inference
            bool inferenceSuccess = backend_->inferenceEngine->runInference(
                inputBuffer.data(), inputBuffer.size(),
                outputBuffer.data(), outputBuffer.size());

            vkUnmapMemory(backend_->device, backend_->internalResources.mlsrBuffer->stagingMemory);

            if (inferenceSuccess) {
                FSR4_LOG_DEBUG("[FSR4 Dispatch] ONNX inference completed successfully");

                // Map output buffer and copy to MLSR output image
                VkResult mapResult = vkMapMemory(backend_->device,
                                                backend_->internalResources.mlsrBuffer->stagingMemory,
                                                0, VK_WHOLE_SIZE, 0, &stagingPtr);
                if (mapResult == VK_SUCCESS && stagingPtr != nullptr) {
                    // Copy inference output to staging buffer
                    memcpy(stagingPtr, outputBuffer.data(), outputBuffer.size() * sizeof(float));

                    // Insert barrier before GPU copy
                    VkMemoryBarrier outputBarrier = {};
                    outputBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
                    outputBarrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
                    outputBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                        0, 1, &outputBarrier, 0, nullptr, 0, nullptr);

                    // Transition MLSR output image to transfer dst optimal
                    VkImageMemoryBarrier imgBarrier = {};
                    imgBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                    imgBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                    imgBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                    imgBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    imgBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    imgBarrier.image = backend_->internalResources.mlsrOutputImage;
                    imgBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                    imgBarrier.subresourceRange.baseMipLevel = 0;
                    imgBarrier.subresourceRange.levelCount = 1;
                    imgBarrier.subresourceRange.baseArrayLayer = 0;
                    imgBarrier.subresourceRange.layerCount = 1;
                    imgBarrier.srcAccessMask = 0;
                    imgBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                        0, 0, nullptr, 0, nullptr, 1, &imgBarrier);

                    // Copy buffer to image
                    VkBufferImageCopy outputCopy = {};
                    outputCopy.bufferOffset = 0;
                    outputCopy.bufferRowLength = params.displayWidth;
                    outputCopy.bufferImageHeight = params.displayHeight;
                    outputCopy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                    outputCopy.imageSubresource.mipLevel = 0;
                    outputCopy.imageSubresource.baseArrayLayer = 0;
                    outputCopy.imageSubresource.layerCount = 1;
                    outputCopy.imageOffset = {0, 0, 0};
                    outputCopy.imageExtent = {params.displayWidth, params.displayHeight, 1};

                    vkCmdCopyBufferToImage(cmd, backend_->internalResources.mlsrBuffer->stagingBuffer,
                                         backend_->internalResources.mlsrOutputImage,
                                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &outputCopy);

                    // Transition back to shader read optimal
                    imgBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                    imgBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                    imgBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                    imgBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                        0, 0, nullptr, 0, nullptr, 1, &imgBarrier);

                    vkUnmapMemory(backend_->device, backend_->internalResources.mlsrBuffer->stagingMemory);
                }
            } else {
                FSR4_LOG_WARN("[FSR4 Dispatch] ONNX inference failed: %s",
                             backend_->inferenceEngine->getLastError().c_str());
                
                // Track inference failures
                backend_->inferenceFailureCount++;
                if (backend_->inferenceFailureCount >= 3) {
                    backend_->inferenceFailedOnce = true;
                    FSR4_LOG_WARN("[FSR4 Dispatch] Disabling ONNX inference after %d failures, using shader fallback",
                                  backend_->inferenceFailureCount);
                }
            }
        }

        FSR4_LOG_DEBUG("[FSR4 Dispatch] AI upscaling path complete");
    } else if (backend_->inferenceFailedOnce && backend_->inferenceFailureCount < 3) {
        // Try ONNX again if we've had some failures but not too many
        goto aiInferencePath;
    } else {
        // Shader-based upscaling fallback (FSR3-style EASU)
shaderUpscale:
        FSR4_LOG_DEBUG("[FSR4 Dispatch] Using shader-based upscaling");

        // Bind the MLSR pipeline (shader-based upscaling)
        VkPipeline pipelineToUse = backend_->m_mlSrPipeline != VK_NULL_HANDLE ?
                                  backend_->m_mlSrPipeline : backend_->pipeline;

        if (pipelineToUse == VK_NULL_HANDLE) {
            FSR4_LOG_ERROR("[FSR4 Dispatch] No MLSR pipeline available");
            return false;
        }

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineToUse);

        // Bind descriptor set
        if (descriptorSet_ != VK_NULL_HANDLE) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                    backend_->pipelineLayout,
                                    0, 1, &descriptorSet_,
                                    0, nullptr);
        }

        // Dispatch shader-based upscaling
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);

        FSR4_LOG_DEBUG("[FSR4 Dispatch] Shader upscaling dispatched: %ux%u groups", groupCountX, groupCountY);
    }

    if (!transitionImageLayout(cmd, params.outputImage, VK_IMAGE_LAYOUT_GENERAL,
                               VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT)
            || !transitionImageLayout(cmd, params.historyImage, VK_IMAGE_LAYOUT_GENERAL,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT)) {
        return false;
    }
    copyImage(cmd, params.outputImage, params.historyImage,
              params.displayWidth, params.displayHeight,
              VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    if (!transitionImageLayout(cmd, params.historyImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               VK_IMAGE_LAYOUT_GENERAL,
                               VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                               VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT)
            || !transitionImageLayout(cmd, params.outputImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               VK_IMAGE_LAYOUT_GENERAL,
                               VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
                               VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT)) {
        return false;
    }
    historyValid_ = true;

    // End profiling
    if (profiler_ != nullptr) {
        profiler_->endInference(cmd, params.frameIndex);
    }

    FSR4_LOG_DEBUG("[FSR4 Dispatch] MLSR dispatched: %ux%u -> %ux%u, groups: %ux%u",
                   params.renderWidth, params.renderHeight,
                   params.displayWidth, params.displayHeight,
                   groupCountX, groupCountY);

    return true;
}

bool Dispatcher::dispatchRCAS(const DispatchParams& params) {
    if (backend_ == nullptr || backend_->device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Backend not initialized");
        return false;
    }

    if (params.sharpness <= 0.0f) {
        // No sharpening needed
        return true;
    }

    // Check if dedicated RCAS pipeline is available
    // (requires: pipeline + pipelineLayout + descriptorSet all valid)
    bool hasDedicatedRCAS = (backend_->m_rcasPipeline != VK_NULL_HANDLE &&
                              backend_->rcasPipelineLayout != VK_NULL_HANDLE &&
                              backend_->rcasDescriptorSet != VK_NULL_HANDLE);

    if (!hasDedicatedRCAS) {
        FSR4_LOG_WARN("[FSR4 Dispatch] RCAS pipeline not available, skipping sharpening");
        return true;  // Graceful degradation: skip sharpening, still deliver upscaled output
    }

    // Check if async compute is available - if so, use it for parallel execution
    bool useAsyncCompute = (backend_->asyncComputeQueue != VK_NULL_HANDLE);

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandPool cmdPoolToUse = VK_NULL_HANDLE;
    bool weAllocatedCmdBuffer = false;

    if (useAsyncCompute) {
        // Use async compute queue - allocate our own command buffer
        cmdPoolToUse = backend_->asyncComputeCommandPool;
        if (cmdPoolToUse == VK_NULL_HANDLE) {
            cmdPoolToUse = backend_->graphicsCommandPool;
            useAsyncCompute = false;
        }

        if (cmdPoolToUse != VK_NULL_HANDLE) {
            VkCommandBufferAllocateInfo allocInfo = {};
            allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocInfo.commandPool = cmdPoolToUse;
            allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocInfo.commandBufferCount = 1;

            VkResult result = vkAllocateCommandBuffers(backend_->device, &allocInfo, &cmd);
            if (result != VK_SUCCESS || cmd == VK_NULL_HANDLE) {
                FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to allocate async compute command buffer: %d", result);
                return false;
            }
            weAllocatedCmdBuffer = true;

            VkCommandBufferBeginInfo beginInfo = {};
            beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            VkResult beginResult = vkBeginCommandBuffer(cmd, &beginInfo);
            if (beginResult != VK_SUCCESS) {
                FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to begin RCAS command buffer: %d", beginResult);
                if (weAllocatedCmdBuffer) {
                    vkFreeCommandBuffers(backend_->device, backend_->graphicsCommandPool, 1, &cmd);
                }
                return false;
            }
        }
    } else {
        // Use provided command buffer
        if (params.commandBuffer == VK_NULL_HANDLE) {
            FSR4_LOG_ERROR("[FSR4 Dispatch] Invalid command buffer");
            return false;
        }
        cmd = params.commandBuffer;
    }

    // RCAS operates on the display resolution (output of MLSR)
    // It applies contrast-adaptive sharpening to enhance details

    // Transition MLSR output (RCAS input) to shader read optimal layout
    if (params.mlsrOutputImage != VK_NULL_HANDLE) {
        VkImageMemoryBarrier mlsrOutputBarrier = {};
        mlsrOutputBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        mlsrOutputBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        mlsrOutputBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        mlsrOutputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        mlsrOutputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        mlsrOutputBarrier.image = params.mlsrOutputImage;
        mlsrOutputBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        mlsrOutputBarrier.subresourceRange.baseMipLevel = 0;
        mlsrOutputBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        mlsrOutputBarrier.subresourceRange.baseArrayLayer = 0;
        mlsrOutputBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        mlsrOutputBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        mlsrOutputBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        vkCmdPipelineBarrier(cmd,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            0, 0, nullptr, 0, nullptr, 1, &mlsrOutputBarrier);
    }

    // Transition output image to general layout for RCAS writing
    if (params.outputImage != VK_NULL_HANDLE) {
        VkImageMemoryBarrier outputBarrier = {};
        outputBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        outputBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        outputBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        outputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        outputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        outputBarrier.image = params.outputImage;
        outputBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        outputBarrier.subresourceRange.baseMipLevel = 0;
        outputBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        outputBarrier.subresourceRange.baseArrayLayer = 0;
        outputBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        outputBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        outputBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

        vkCmdPipelineBarrier(cmd,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            0, 0, nullptr, 0, nullptr, 1, &outputBarrier);
    }

    // Update RCAS descriptors: bind MLSR output as input and output image as output
    backend_->updateRCASDescriptors(params.mlsrOutputView, params.outputView);

    // Update RCAS constants buffer (sharpness + resolution)
    if (backend_->rcasConstantsBuffer != VK_NULL_HANDLE) {
        struct {
            float sharpness;
            float inputWidth;
            float inputHeight;
            float outputWidth;
            float outputHeight;
        } rcasConst = {
            params.sharpness,
            static_cast<float>(params.displayWidth),
            static_cast<float>(params.displayHeight),
            static_cast<float>(params.displayWidth),
            static_cast<float>(params.displayHeight)
        };

        void* data = nullptr;
        VkResult result = vkMapMemory(backend_->device, backend_->rcasConstantsMemory, 0,
                                      sizeof(rcasConst), 0, &data);
        if (result == VK_SUCCESS && data != nullptr) {
            memcpy(data, &rcasConst, sizeof(rcasConst));
            vkUnmapMemory(backend_->device, backend_->rcasConstantsMemory);
        }
    }

    // Bind dedicated RCAS pipeline with its own layout
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, backend_->m_rcasPipeline);

    // Bind dedicated RCAS descriptor set (uses rcasDescriptorSetLayout)
    if (backend_->rcasDescriptorSet != VK_NULL_HANDLE) {
        vkCmdBindDescriptorSets(cmd,
                                VK_PIPELINE_BIND_POINT_COMPUTE,
                                backend_->rcasPipelineLayout,
                                0, 1, &backend_->rcasDescriptorSet,
                                0, nullptr);
    }

    // RCAS uses 8x8 workgroup size (matches GLSL shader)
    uint32_t tileSizeX = 8;
    uint32_t tileSizeY = 8;

    uint32_t groupCountX = (params.displayWidth + tileSizeX - 1) / tileSizeX;
    uint32_t groupCountY = (params.displayHeight + tileSizeY - 1) / tileSizeY;

    // Set RCAS push constants (sharpness, input/output resolution)
    struct {
        float sharpness;
        float inputWidth;
        float inputHeight;
        float outputWidth;
        float outputHeight;
    } rcasPush = {
        params.sharpness,
        static_cast<float>(params.displayWidth),
        static_cast<float>(params.displayHeight),
        static_cast<float>(params.displayWidth),
        static_cast<float>(params.displayHeight)
    };

    vkCmdPushConstants(cmd, backend_->rcasPipelineLayout,
                       VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof(rcasPush), &rcasPush);

    vkCmdDispatch(cmd, groupCountX, groupCountY, 1);

    FSR4_LOG_DEBUG("[FSR4 Dispatch] RCAS dispatch: %ux%u, groups: %ux%u, sharpness: %.2f, async=%d",
                   params.displayWidth, params.displayHeight,
                   groupCountX, groupCountY, params.sharpness, useAsyncCompute ? 1 : 0);

    // If we allocated our own command buffer, submit it to async compute queue
    if (weAllocatedCmdBuffer && cmd != VK_NULL_HANDLE) {
        backend_->submitComputeWork(cmd, true);

        // Free the command buffer
        vkFreeCommandBuffers(backend_->device, cmdPoolToUse, 1, &cmd);
    }

    return true;
}

bool Dispatcher::dispatchSPD(const DispatchParams& params) {
    if (backend_ == nullptr || backend_->device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Backend not initialized");
        return false;
    }

    if (backend_->m_spdPipeline == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] SPD pipeline not created");
        return false;
    }

    // Check if async compute is available - if so, use it for parallel execution
    bool useAsyncCompute = (backend_->asyncComputeQueue != VK_NULL_HANDLE);

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandPool cmdPoolToUse = VK_NULL_HANDLE;
    bool weAllocatedCmdBuffer = false;

    if (useAsyncCompute) {
        // Use async compute queue - allocate our own command buffer
        cmdPoolToUse = backend_->asyncComputeCommandPool;
        if (cmdPoolToUse == VK_NULL_HANDLE) {
            cmdPoolToUse = backend_->graphicsCommandPool;
            useAsyncCompute = false;
        }

        if (cmdPoolToUse != VK_NULL_HANDLE) {
            VkCommandBufferAllocateInfo allocInfo = {};
            allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocInfo.commandPool = cmdPoolToUse;
            allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocInfo.commandBufferCount = 1;

            VkResult result = vkAllocateCommandBuffers(backend_->device, &allocInfo, &cmd);
            if (result != VK_SUCCESS || cmd == VK_NULL_HANDLE) {
                FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to allocate async compute command buffer for SPD: %d", result);
                return false;
            }
            weAllocatedCmdBuffer = true;

            VkCommandBufferBeginInfo beginInfo = {};
            beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            VkResult beginResult = vkBeginCommandBuffer(cmd, &beginInfo);
            if (beginResult != VK_SUCCESS) {
                FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to begin SPD command buffer: %d", beginResult);
                if (weAllocatedCmdBuffer) {
                    vkFreeCommandBuffers(backend_->device, backend_->graphicsCommandPool, 1, &cmd);
                }
                return false;
            }
        }
    } else {
        // Use provided command buffer
        if (params.commandBuffer == VK_NULL_HANDLE) {
            FSR4_LOG_ERROR("[FSR4 Dispatch] Invalid command buffer");
            return false;
        }
        cmd = params.commandBuffer;
    }

    // SPD (Supersampled Pixel Density) creates a mip chain for auto-exposure
    // It reduces the input color texture through multiple mip levels
    // This is used to calculate average luminance for exposure

    // Transition input color to shader read optimal layout
    VkImageMemoryBarrier colorBarrier = {};
    colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    colorBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    colorBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    colorBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    colorBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    colorBarrier.image = params.colorImage;
    colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    colorBarrier.subresourceRange.baseMipLevel = 0;
    colorBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
    colorBarrier.subresourceRange.baseArrayLayer = 0;
    colorBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
    colorBarrier.srcAccessMask = VK_ACCESS_NONE_KHR;
    colorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(cmd,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &colorBarrier);

    // Transition luma pyramid image if present
    if (params.lumaPyramidImage != VK_NULL_HANDLE) {
        VkImageMemoryBarrier lumaBarrier = {};
        lumaBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        lumaBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        lumaBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        lumaBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        lumaBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        lumaBarrier.image = params.lumaPyramidImage;
        lumaBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        lumaBarrier.subresourceRange.baseMipLevel = 0;
        lumaBarrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
        lumaBarrier.subresourceRange.baseArrayLayer = 0;
        lumaBarrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
        lumaBarrier.srcAccessMask = VK_ACCESS_NONE_KHR;
        lumaBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        vkCmdPipelineBarrier(cmd,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            0, 0, nullptr, 0, nullptr, 1, &lumaBarrier);
    }

    // Bind SPD pipeline
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, backend_->m_spdPipeline);

    // Bind SPD descriptor set
    if (spdDescriptorSet_ != VK_NULL_HANDLE) {
        vkCmdBindDescriptorSets(cmd,
                                VK_PIPELINE_BIND_POINT_COMPUTE,
                                backend_->pipelineLayout,
                                0, 1, &spdDescriptorSet_,
                                0, nullptr);
    }

    // SPD uses a reduction pattern: each dispatch reduces the image by half
    // Start with the render resolution and reduce until 1x1
    uint32_t currentWidth = params.renderWidth;
    uint32_t currentHeight = params.renderHeight;
    uint32_t mipLevel = 0;

    while (currentWidth > 1 || currentHeight > 1) {
        currentWidth = std::max(currentWidth / 2, 1u);
        currentHeight = std::max(currentHeight / 2, 1u);
        mipLevel++;
    }

    // SPD dispatch over the smallest mip
    uint32_t groupCountX = (currentWidth + 15) / 16;
    uint32_t groupCountY = (currentHeight + 15) / 16;

    vkCmdDispatch(cmd, groupCountX, groupCountY, 1);

    FSR4_LOG_DEBUG("[FSR4 Dispatch] SPD dispatch: initial %ux%u, final %ux%u, groups: %ux%u, async=%d",
                   params.renderWidth, params.renderHeight,
                   currentWidth, currentHeight,
                   groupCountX, groupCountY, useAsyncCompute ? 1 : 0);

    // If we allocated our own command buffer, submit it to async compute queue
    if (weAllocatedCmdBuffer && cmd != VK_NULL_HANDLE) {
        backend_->submitComputeWork(cmd, true);

        // Free the command buffer
        vkFreeCommandBuffers(backend_->device, cmdPoolToUse, 1, &cmd);
    }

    return true;
}

bool Dispatcher::dispatchRayDenoiser(const DispatchParams& params) {
    if (backend_ == nullptr || backend_->device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Backend not initialized for ray denoiser");
        return false;
    }

    if (params.rayHitImage == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Ray hit image is null");
        return false;
    }

    // Lazy initialization of ray denoiser
    if (!rayDenoiserInitialized_) {
        ShaderCompiler* shaderCompiler = nullptr;
        if (backend_->shaderManager != nullptr) {
            shaderCompiler = backend_->shaderManager->getShaderCompiler();
        }

        if (!RayDenoiserInitialize(backend_, shaderCompiler,
                                           params.renderWidth, params.renderHeight,
                                           backend_->graphicsQueue,
                                           backend_->graphicsCommandPool)) {
            FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to initialize ray denoiser");
            return false;
        }

        rayDenoiserInitialized_ = true;
        FSR4_LOG_INFO("[FSR4 Dispatch] Ray denoiser initialized");
    }

    // Prepare ray denoiser input
    RayDenoiserInput denoiserInput = {};
    denoiserInput.colorView = params.rayHitView != VK_NULL_HANDLE ? params.rayHitView :
        (params.colorView != VK_NULL_HANDLE ? params.colorView : VK_NULL_HANDLE);
    denoiserInput.normalView = params.depthView;  // Reuse depth as normal if no separate normal
    denoiserInput.depthView = params.depthView;
    denoiserInput.motionVectorView = params.motionVectorView;

    // Prepare ray denoiser output (writes to color image for further processing)
    RayDenoiserOutput denoiserOutput = {};
    denoiserOutput.denoisedView = params.colorView;  // Output to color for MLSR

    // Perform denoising
    if (!RayDenoiserDenoise(&denoiserInput, &denoiserOutput)) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Ray denoiser denoise failed");
        return false;
    }

    FSR4_LOG_DEBUG("[FSR4 Dispatch] Ray denoiser dispatch complete");
    return true;
}

bool Dispatcher::dispatchRadianceCache(const DispatchParams& params) {
    if (backend_ == nullptr || backend_->device == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Backend not initialized for radiance cache");
        return false;
    }

    if (params.rayHitImage == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Dispatch] Ray hit image is null for radiance cache");
        return false;
    }

    // Lazy initialization of radiance cache
    if (!radianceCacheInitialized_) {
        ShaderCompiler* shaderCompiler = nullptr;
        if (backend_->shaderManager != nullptr) {
            shaderCompiler = backend_->shaderManager->getShaderCompiler();
        }

        if (!RadianceCacheInitialize(backend_, shaderCompiler,
                                             params.renderWidth, params.renderHeight,
                                             backend_->graphicsQueue,
                                             backend_->graphicsCommandPool)) {
            FSR4_LOG_ERROR("[FSR4 Dispatch] Failed to initialize radiance cache");
            return false;
        }

        radianceCacheInitialized_ = true;
        FSR4_LOG_INFO("[FSR4 Dispatch] Radiance cache initialized");
    }

    // Prepare radiance cache input
    RadianceCacheInput cacheInput = {};
    cacheInput.width = params.renderWidth;
    cacheInput.height = params.renderHeight;
    cacheInput.rayHitView = params.rayHitView;
    cacheInput.sampleCountView = params.sampleCountView;
    cacheInput.worldPositionView = params.worldPositionView;
    cacheInput.normalView = params.depthView;  // Reuse depth as normal
    cacheInput.depthView = params.depthView;

    // Update radiance cache
    if (!RadianceCacheUpdate(&cacheInput)) {
        FSR4_LOG_WARN("[FSR4 Dispatch] Radiance cache update failed");
        // Don't return false - cache update failure is not fatal
    }

    // Sample radiance cache for output (blended with ray hit for reflections)
    RadianceCacheOutput cacheOutput = {};
    if (!RadianceCacheSample(&cacheInput, &cacheOutput)) {
        FSR4_LOG_WARN("[FSR4 Dispatch] Radiance cache sample failed");
        // Don't return false - cache sample failure is not fatal
    }

    FSR4_LOG_DEBUG("[FSR4 Dispatch] Radiance cache dispatch complete");
    return true;
}

bool Dispatcher::isReady() const {
    if (!initialized_ || backend_ == nullptr) {
        return false;
    }

    if (backend_->shaderManager == nullptr) {
        return false;
    }

    return backend_->shadersReady();
}

uint64_t Dispatcher::getAverageInferenceTime() const {
    if (profiler_ != nullptr) {
        return profiler_->getAverageInferenceTime();
    }
    return 0;
}

uint64_t Dispatcher::getP95InferenceTime() const {
    if (profiler_ != nullptr) {
        return profiler_->getP95InferenceTime();
    }
    return 0;
}

bool Dispatcher::shouldFallbackToFSR31() const {
    if (profiler_ != nullptr) {
        return ::fsr4::vulkan::shouldFallbackToFSR31(profiler_->getInferenceHistory());
    }
    return false;
}

} // namespace vulkan
} // namespace fsr4
