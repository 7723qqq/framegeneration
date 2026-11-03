#include "fsr3_vulkan_upscaler.h"
#include "fsr3_error_handling.h"
#include "fsr3_context.h"
#include "fsr3_camera_jitter.h"
#include <vulkan/vulkan.h>

namespace fsr3 {

// Out-of-line definitions for UpscalerContext's special members, needed so
// that std::unique_ptr<FSR3Context>'s destructor is only instantiated in
// this translation unit (which has the full FSR3Context type).
UpscalerContext::UpscalerContext() = default;
UpscalerContext::~UpscalerContext() = default;
UpscalerContext::UpscalerContext(UpscalerContext&&) noexcept = default;
UpscalerContext& UpscalerContext::operator=(UpscalerContext&&) noexcept = default;

VulkanUpscaler& VulkanUpscaler::getInstance() {
    static VulkanUpscaler instance;
    return instance;
}

bool VulkanUpscaler::initialize(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue queue) {
    if (initialized_) return true;

    device_ = device;
    physicalDevice_ = physicalDevice;
    queue_ = queue;

    initialized_ = true;
    FSR3_LOG_INFO_FMT("Vulkan upscaler initialized");
    return true;
}

void VulkanUpscaler::shutdown() {
    if (!initialized_) return;

    for (auto& ctx : contexts_) {
        if (ctx && ctx->fsr3Context) {
            ctx->fsr3Context.reset();
        }
        ctx->initialized = false;
    }
    contexts_.clear();

    initialized_ = false;
    FSR3_LOG_INFO_FMT("Vulkan upscaler shutdown");
}

UpscalerContext* VulkanUpscaler::createContext(const UpscalerConfig& config) {
    auto ctx = std::make_unique<UpscalerContext>();

    ctx->renderWidth = config.renderWidth;
    ctx->renderHeight = config.renderHeight;
    ctx->displayWidth = config.displayWidth;
    ctx->displayHeight = config.displayHeight;
    ctx->sharpness = config.sharpness;
    ctx->enableFrameGeneration = config.enableFrameGeneration;
    ctx->frameId = 0;

    ctx->fsr3Context = std::make_unique<FSR3Context>();

    ContextConfig fsr3Config;
    fsr3Config.renderWidth = config.renderWidth;
    fsr3Config.renderHeight = config.renderHeight;
    fsr3Config.displayWidth = config.displayWidth;
    fsr3Config.displayHeight = config.displayHeight;
    fsr3Config.sharpness = config.sharpness;
    fsr3Config.enableFrameGeneration = config.enableFrameGeneration;
    fsr3Config.enableDepthInverted = config.enableDepthInverted;

    if (!ctx->fsr3Context->initialize(fsr3Config, device_, physicalDevice_, queue_)) {
        FSR3_LOG_ERROR_FMT("Failed to initialize FSR3 context");
        return nullptr;
    }

    ctx->initialized = true;

    UpscalerContext* ptr = ctx.get();
    contexts_.push_back(std::move(ctx));

    FSR3_LOG_INFO("Created upscaler context: %ux%u -> %ux%u", config.renderWidth, config.renderHeight, config.displayWidth, config.displayHeight);
    return ptr;
}

void VulkanUpscaler::destroyContext(UpscalerContext* context) {
    if (!context) return;

    for (auto it = contexts_.begin(); it != contexts_.end(); ++it) {
        if (it->get() == context) {
            if ((*it)->fsr3Context) {
                (*it)->fsr3Context.reset();
            }
            (*it)->initialized = false;
            contexts_.erase(it);
            FSR3_LOG_INFO_FMT("Destroyed upscaler context");
            return;
        }
    }
}

bool VulkanUpscaler::dispatch(UpscalerContext* context, const UpscalerDispatchParams& params) {
    if (!context || !context->initialized || !context->fsr3Context) {
        FSR3_LOG_ERROR_FMT("Invalid upscaler context");
        return false;
    }

    FrameData frameData;
    frameData.colorImage = params.colorImage;
    frameData.depthImage = params.depthImage;
    frameData.motionVectorImage = params.motionVectorImage;
    frameData.reactiveMaskImage = params.reactiveMaskImage;
    frameData.outputImage = params.outputImage;
    frameData.resetHistory = params.resetHistory;
    frameData.frameId = context->frameId;

    getJitterOffset(context, frameData.jitterX, frameData.jitterY);

    if (!context->fsr3Context->dispatch(frameData, params.commandBuffer)) {
        FSR3_LOG_ERROR_FMT("FSR3 dispatch failed");
        return false;
    }

    context->frameId++;
    return true;
}

void VulkanUpscaler::getJitterOffset(UpscalerContext* context, float& jitterX, float& jitterY) {
    if (!context) {
        jitterX = 0.0f;
        jitterY = 0.0f;
        return;
    }

    context->fsr3Context->getJitterOffset(context->frameId, jitterX, jitterY);
}

void VulkanUpscaler::setSharpness(UpscalerContext* context, float sharpness) {
    if (!context || !context->fsr3Context) return;

    context->sharpness = sharpness;
    context->fsr3Context->setSharpness(sharpness);
}

void VulkanUpscaler::resetHistory(UpscalerContext* context) {
    if (!context || !context->fsr3Context) return;

    context->fsr3Context->resetHistory();
}

}
