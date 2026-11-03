#include "fsr3_context.h"
#include "fsr3_error_handling.h"
#include "fsr3_vulkan_base.h"
#include "fsr3_constants.h"
#include "fsr3_math_utils.h"
#include "fsr3_vulkan_helpers_sdk22.h"
#include <cmath>

namespace fsr3 {

bool FSR3Context::initialize(const ContextConfig& config, VkDevice device,
                              VkPhysicalDevice physicalDevice, VkQueue queue) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_.load(std::memory_order_acquire)) {
        FSR_LOG_WARN("Context already initialized");
        return true;
    }

    config_ = config;
    device_ = device;
    physicalDevice_ = physicalDevice;
    queue_ = queue;

    if (!createUpscalerContext()) {
        FSR_LOG_ERROR("Failed to create upscaler context");
        return false;
    }

    initialized_.store(true, std::memory_order_release);
    frameId_ = 0;

    FSR_LOG_INFO("FSR3 context initialized (SDK 2.2.0): %dx%d -> %dx%d",
                 config.renderWidth, config.renderHeight,
                 config.displayWidth, config.displayHeight);

    return true;
}

void FSR3Context::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_.load(std::memory_order_acquire)) return;

    destroyUpscalerContext();

    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    queue_ = VK_NULL_HANDLE;
    initialized_.store(false, std::memory_order_release);

    FSR_LOG_INFO("FSR3 context shutdown");
}

bool FSR3Context::createUpscalerContext() {
    // Initialize the Vulkan backend interface (SDK 2.2.0)
    if (device_ == VK_NULL_HANDLE || physicalDevice_ == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("Cannot create upscaler context: Vulkan device not set");
        return false;
    }

    // Allocate scratch buffer for the backend
    size_t scratchSize = fsr3::vk::calculateScratchBufferSize(physicalDevice_, 1);
    scratchBuffer_.resize(scratchSize, 0);

    // Initialize FfxInterface using SDK 2.2.0 helper
    FfxErrorCode ifaceResult = fsr3::vk::initInterface(
        &backendInterface_, device_, physicalDevice_,
        scratchBuffer_.data(), scratchSize, 1);
    if (ifaceResult != FFX_OK) {
        FSR_LOG_ERROR("initInterface failed: %d", static_cast<int>(ifaceResult));
        return false;
    }

    // Build context creation descriptor (SDK 2.2.0)
    ffxCreateContextDescUpscale desc = {};
    desc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    desc.header.pNext = reinterpret_cast<ffxApiHeader*>(&backendInterface_);

    if (config_.enableDepthInverted) {
        desc.flags |= FFX_UPSCALE_ENABLE_DEPTH_INVERTED;
    }
    if (config_.enableDepthInfinite) {
        desc.flags |= FFX_UPSCALE_ENABLE_DEPTH_INFINITE;
    }
    if (config_.enableAutoExposure) {
        desc.flags |= FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
    }
    if (config_.enableHDR) {
        desc.flags |= FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE;
    }

    desc.maxRenderSize.width = config_.renderWidth;
    desc.maxRenderSize.height = config_.renderHeight;
    desc.maxUpscaleSize.width = config_.displayWidth;
    desc.maxUpscaleSize.height = config_.displayHeight;

    ffxReturnCode_t result = ffxCreateContext(
        &upscalerContext_,
        reinterpret_cast<ffxCreateContextDescHeader*>(&desc),
        nullptr);
    if (result != FFX_API_RETURN_OK) {
        FSR_LOG_ERROR("ffxCreateContext (upscale) failed: %d", static_cast<int>(result));
        return false;
    }

    upscalerCreated_ = true;
    return true;
}

void FSR3Context::destroyUpscalerContext() {
    if (upscalerCreated_ && upscalerContext_ != nullptr) {
        ffxDestroyContext(upscalerContext_, nullptr);
        upscalerContext_ = nullptr;
        upscalerCreated_ = false;
    }
    scratchBuffer_.clear();
    scratchBuffer_.shrink_to_fit();
}

bool FSR3Context::dispatch(const FrameData& frameData, VkCommandBuffer cmd) {
    if (!initialized_.load(std::memory_order_acquire)) {
        FSR_LOG_ERROR("Context not initialized");
        return false;
    }

    if (cmd == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("Invalid command buffer");
        return false;
    }

    if (frameData.colorImage == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("Invalid color image");
        return false;
    }

    if (frameData.depthImage == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("Invalid depth image");
        return false;
    }

    if (frameData.motionVectorImage == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("Invalid motion vector image");
        return false;
    }

    if (frameData.outputImage == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("Invalid output image");
        return false;
    }

    ContextConfig configSnapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (config_.renderWidth == 0 || config_.renderHeight == 0 ||
            config_.displayWidth == 0 || config_.displayHeight == 0) {
            FSR_LOG_ERROR("Invalid resolution configuration");
            return false;
        }
        configSnapshot = config_;
    }

    // Build dispatch descriptor (SDK 2.2.0)
    ffxDispatchDescUpscale dispatchDesc = {};
    dispatchDesc.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    dispatchDesc.header.pNext = nullptr;
    dispatchDesc.commandList = reinterpret_cast<void*>(cmd);

    dispatchDesc.color = createFfxApiResource(frameData.colorImage, VK_FORMAT_R8G8B8A8_UNORM,
                                              configSnapshot.renderWidth, configSnapshot.renderHeight,
                                              FFX_API_RESOURCE_STATE_COMPUTE_READ);

    dispatchDesc.depth = createFfxApiResource(frameData.depthImage, frameData.depthFormat,
                                              configSnapshot.renderWidth, configSnapshot.renderHeight,
                                              FFX_API_RESOURCE_STATE_COMPUTE_READ);

    dispatchDesc.motionVectors = createFfxApiResource(frameData.motionVectorImage, VK_FORMAT_R16G16_SFLOAT,
                                                      configSnapshot.renderWidth, configSnapshot.renderHeight,
                                                      FFX_API_RESOURCE_STATE_COMPUTE_READ);

    dispatchDesc.reactive = createFfxApiResource(frameData.reactiveMaskImage, VK_FORMAT_R8_UNORM,
                                                  configSnapshot.renderWidth, configSnapshot.renderHeight,
                                                  FFX_API_RESOURCE_STATE_COMPUTE_READ);

    dispatchDesc.output = createFfxApiResource(frameData.outputImage, VK_FORMAT_R8G8B8A8_UNORM,
                                               configSnapshot.displayWidth, configSnapshot.displayHeight,
                                               FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);

    dispatchDesc.jitterOffset.x = frameData.jitterX;
    dispatchDesc.jitterOffset.y = frameData.jitterY;
    dispatchDesc.renderSize.width = configSnapshot.renderWidth;
    dispatchDesc.renderSize.height = configSnapshot.renderHeight;
    dispatchDesc.reset = frameData.resetHistory;
    if (frameData.deltaTime <= 0.0f) {
        dispatchDesc.frameTimeDelta = (1000.0f / 60.0f);
    } else {
        dispatchDesc.frameTimeDelta = frameData.deltaTime * 1000.0f;
    }
    dispatchDesc.enableSharpening = configSnapshot.sharpness > 0.0f;
    dispatchDesc.sharpness = configSnapshot.sharpness;
    dispatchDesc.cameraNear = frameData.nearPlane;
    dispatchDesc.cameraFar = frameData.farPlane;
    dispatchDesc.cameraFovAngleVertical = constants::DEFAULT_FOV_RAD;
    dispatchDesc.viewSpaceToMetersFactor = constants::DEFAULT_VIEW_SPACE_TO_METERS;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.motionVectorScale.x = 1.0f / static_cast<float>(configSnapshot.renderWidth);
    dispatchDesc.motionVectorScale.y = 1.0f / static_cast<float>(configSnapshot.renderHeight);

    if (frameData.forceResetHistory) {
        dispatchDesc.reset = true;
    }

    ffxReturnCode_t result = ffxDispatch(
        upscalerContext_,
        reinterpret_cast<const ffxDispatchDescHeader*>(&dispatchDesc));
    if (result != FFX_API_RETURN_OK) {
        FSR_LOG_ERROR("ffxDispatch (upscale) failed: %d", static_cast<int>(result));
        return false;
    }

    VkImageMemoryBarrier postDispatchBarrier = {};
    postDispatchBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    postDispatchBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    postDispatchBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
    postDispatchBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    postDispatchBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    postDispatchBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    postDispatchBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    postDispatchBarrier.image = frameData.outputImage;
    postDispatchBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    postDispatchBarrier.subresourceRange.baseMipLevel = 0;
    postDispatchBarrier.subresourceRange.levelCount = 1;
    postDispatchBarrier.subresourceRange.layerCount = 1;

    vkCmdPipelineBarrier(cmd,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                        0,
                        0, nullptr,
                        0, nullptr,
                        1, &postDispatchBarrier);

    frameId_++;
    return true;
}

static FfxApiSurfaceFormat VulkanFormatToFFX(VkFormat format) {
    if (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_B8G8R8A8_UNORM) {
        return FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
    } else if (format == VK_FORMAT_R8G8B8A8_SRGB || format == VK_FORMAT_B8G8R8A8_SRGB) {
        return FFX_API_SURFACE_FORMAT_R8G8B8A8_SRGB;
    } else if (format == VK_FORMAT_R16G16_SFLOAT) {
        return FFX_API_SURFACE_FORMAT_R16G16_FLOAT;
    } else if (format == VK_FORMAT_R16G16B16A16_SFLOAT) {
        return FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT;
    } else if (format == VK_FORMAT_R32G32_SFLOAT) {
        return FFX_API_SURFACE_FORMAT_R32G32_FLOAT;
    } else if (format == VK_FORMAT_R32G32B32A32_SFLOAT) {
        return FFX_API_SURFACE_FORMAT_R32G32B32A32_FLOAT;
    } else if (format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_R32_SFLOAT) {
        return FFX_API_SURFACE_FORMAT_R32_FLOAT;
    } else if (format == VK_FORMAT_D24_UNORM_S8_UINT || format == VK_FORMAT_D16_UNORM) {
        return FFX_API_SURFACE_FORMAT_R16_UNORM;
    } else if (format == VK_FORMAT_R8_UNORM) {
        return FFX_API_SURFACE_FORMAT_R8_UNORM;
    } else if (format == VK_FORMAT_R16_UNORM) {
        return FFX_API_SURFACE_FORMAT_R16_UNORM;
    } else if (format == VK_FORMAT_R16_SFLOAT) {
        return FFX_API_SURFACE_FORMAT_R16_FLOAT;
    } else {
        return FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
    }
}

FfxApiResource FSR3Context::createFfxApiResource(VkImage image, VkFormat format,
                                            uint32_t width, uint32_t height,
                                            FfxApiResourceState state) {
    FfxApiResource resource = {};
    resource.resource = reinterpret_cast<void*>(image);
    resource.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
    resource.description.format = static_cast<uint32_t>(VulkanFormatToFFX(format));
    resource.description.width = width;
    resource.description.height = height;
    resource.description.depth = 1;
    resource.description.mipCount = 1;
    resource.description.flags = FFX_API_RESOURCE_FLAGS_NONE;
    resource.state = state;
    return resource;
}

void FSR3Context::setSharpness(float sharpness) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.sharpness = std::max(0.0f, std::min(2.0f, sharpness));
}

void FSR3Context::setRenderScale(float scale) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (scale <= 0.0f) {
        FSR_LOG_WARN("Invalid render scale: %f, ignoring", scale);
        return;
    }
    config_.renderWidth = static_cast<uint32_t>(config_.displayWidth * scale);
    config_.renderHeight = static_cast<uint32_t>(config_.displayHeight * scale);
    FSR_LOG_INFO("Render scale updated: %.2f (%ux%u)", scale, config_.renderWidth, config_.renderHeight);
}

void FSR3Context::setQualityMode(QualityMode mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.qualityMode = mode;
}

void FSR3Context::resetHistory() {
    std::lock_guard<std::mutex> lock(mutex_);
    frameId_ = 0;
}

void FSR3Context::updateResolution(uint32_t renderWidth, uint32_t renderHeight,
                                    uint32_t displayWidth, uint32_t displayHeight) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (config_.renderWidth != renderWidth || config_.renderHeight != renderHeight ||
        config_.displayWidth != displayWidth || config_.displayHeight != displayHeight) {

        config_.renderWidth = renderWidth;
        config_.renderHeight = renderHeight;
        config_.displayWidth = displayWidth;
        config_.displayHeight = displayHeight;

        if (initialized_.load(std::memory_order_acquire)) {
            destroyUpscalerContext();
            if (!createUpscalerContext()) {
                FSR_LOG_ERROR("Failed to recreate upscaler context after resolution change (%ux%u -> %ux%u)",
                              config_.renderWidth, config_.renderHeight,
                              config_.displayWidth, config_.displayHeight);
                initialized_.store(false, std::memory_order_release);
            }
        }
    }
}

void FSR3Context::getJitterOffset(int frameId, float& jitterX, float& jitterY) {
    int index = frameId % constants::JITTER_SAMPLE_COUNT;
    fsr3::math::haltonJitter23(index + 1, jitterX, jitterY);
}

std::pair<uint32_t, uint32_t> getRenderResolutionForQuality(
    uint32_t displayWidth, uint32_t displayHeight, QualityMode mode) {

    if (displayWidth == 0 || displayHeight == 0) {
        FSR_LOG_ERROR("Invalid display dimensions: %dx%d", displayWidth, displayHeight);
        return {0, 0};
    }

    float scale = 1.0f;

    switch (mode) {
        case QualityMode::Native:
            scale = 1.0f;
            break;
        case QualityMode::Quality:
            scale = constants::SCALE_QUALITY;
            break;
        case QualityMode::Balanced:
            scale = constants::SCALE_BALANCED;
            break;
        case QualityMode::Performance:
            scale = constants::SCALE_PERFORMANCE;
            break;
        case QualityMode::UltraPerformance:
            scale = constants::SCALE_ULTRA_PERFORMANCE;
            break;
        default:
            FSR_LOG_WARN("Unknown quality mode %d, falling back to Native", static_cast<int>(mode));
            scale = 1.0f;
            break;
    }

    uint32_t renderWidth = static_cast<uint32_t>(displayWidth * scale);
    uint32_t renderHeight = static_cast<uint32_t>(displayHeight * scale);

    renderWidth = (renderWidth / constants::RESOLUTION_ALIGNMENT) * constants::RESOLUTION_ALIGNMENT;
    renderHeight = (renderHeight / constants::RESOLUTION_ALIGNMENT) * constants::RESOLUTION_ALIGNMENT;

    return {renderWidth, renderHeight};
}

}
