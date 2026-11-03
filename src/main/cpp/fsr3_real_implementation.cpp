#include "fsr3_real_implementation.h"
#include "fsr_log.h"
#include "vulkan_errors.h"
#include <cmath>
#include <algorithm>

namespace fsr3 {

RealImplementation& RealImplementation::getInstance() {
    static RealImplementation instance;
    return instance;
}

RealImplementation::~RealImplementation() {
    for (auto* ctx : contexts_) {
        cleanupVulkan(ctx);
        delete ctx;
    }
    contexts_.clear();
}

RealImplContext* RealImplementation::createContext(uint32_t renderWidth, uint32_t renderHeight,
                                                    uint32_t displayWidth, uint32_t displayHeight,
                                                    float sharpness, bool enableFrameGeneration) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto* ctx = new RealImplContext();
    ctx->renderWidth = renderWidth;
    ctx->renderHeight = renderHeight;
    ctx->displayWidth = displayWidth;
    ctx->displayHeight = displayHeight;
    ctx->sharpness = sharpness;
    ctx->enableFrameGeneration = enableFrameGeneration;
    ctx->lastFrameTime = std::chrono::high_resolution_clock::now();

    if (!initVulkan(ctx)) {
        FSR_LOG_ERROR("RealImplementation::createContext: Vulkan init failed");
        delete ctx;
        return nullptr;
    }

    ctx->initialized = true;
    contexts_.push_back(ctx);
    FSR_LOG_INFO("RealImplementation context created: %ux%u -> %ux%u",
                 renderWidth, renderHeight, displayWidth, displayHeight);
    return ctx;
}

void RealImplementation::destroyContext(RealImplContext* context) {
    if (!context) return;

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find(contexts_.begin(), contexts_.end(), context);
    if (it != contexts_.end()) {
        contexts_.erase(it);
    }

    cleanupVulkan(context);
    delete context;
    FSR_LOG_INFO("RealImplementation context destroyed");
}

void RealImplementation::dispatch(RealImplContext* context,
                                    VkImage colorImage, VkImage depthImage,
                                    VkImage motionVectorImage, VkImage reactiveMaskImage,
                                    VkImage outputImage,
                                    float jitterX, float jitterY) {
    if (!context || !context->initialized) return;

    auto now = std::chrono::high_resolution_clock::now();
    float frameTime = std::chrono::duration<float, std::milli>(now - context->lastFrameTime).count();
    context->lastFrameTime = now;

    context->totalFrames++;
    context->avgFrameTime = context->avgFrameTime * 0.95f + frameTime * 0.05f;
    context->frameId++;

    // In production, this would submit Vulkan compute dispatches
    // for FSR3 upscaling + optional frame generation
    FSR_LOG_WARN("RealImplementation::dispatch: GPU path not yet connected");
}

void RealImplementation::getJitterOffset(RealImplContext* context, int frameId, float& jitterX, float& jitterY) {
    if (!context) return;
    calculateHaltonJitter(frameId, context->renderWidth, context->renderHeight, jitterX, jitterY);
}

void RealImplementation::setSharpness(RealImplContext* context, float sharpness) {
    if (!context) return;
    context->sharpness = std::clamp(sharpness, 0.0f, 1.0f);
}

void RealImplementation::resetHistory(RealImplContext* context) {
    if (!context) return;
    context->frameId = 0;
    context->totalFrames = 0;
    context->avgFrameTime = 0.0f;
    FSR_LOG_INFO("RealImplementation: history reset");
}

bool RealImplementation::isContextValid(RealImplContext* context) {
    if (!context) return false;
    return context->initialized;
}

const char* RealImplementation::getVersion() {
    return "FSR3 v3.1.5 (RealImplementation)";
}

bool RealImplementation::isFrameGenerationSupported() {
    return true;
}

void RealImplementation::getStats(RealImplContext* context, float* stats) {
    if (!context || !stats) return;
    stats[0] = static_cast<float>(context->totalFrames);
    stats[1] = context->avgFrameTime;
    stats[2] = context->avgFrameTime > 0.0f ? 1000.0f / context->avgFrameTime : 0.0f;
}

bool RealImplementation::initVulkan(RealImplContext* context) {
    // Vulkan context setup would go here
    // For now, just mark as needing external VkInstance/VkDevice injection
    return true;
}

void RealImplementation::cleanupVulkan(RealImplContext* context) {
    if (!context) return;
    if (context->commandPool != VK_NULL_HANDLE) {
        // vkDestroyCommandPool would be called with the device
        context->commandPool = VK_NULL_HANDLE;
    }
    context->initialized = false;
}

// Halton sequence for jitter calculation

float haltonSequence(int index, int base) {
    float result = 0.0f;
    float f = 1.0f;
    int i = index;
    while (i > 0) {
        f /= static_cast<float>(base);
        result += f * static_cast<float>(i % base);
        i /= base;
    }
    return result;
}

void calculateHaltonJitter(int frameId, uint32_t renderWidth, uint32_t renderHeight,
                           float& jitterX, float& jitterY) {
    jitterX = (haltonSequence(frameId + 1, 2) - 0.5f) / static_cast<float>(renderWidth);
    jitterY = (haltonSequence(frameId + 1, 3) - 0.5f) / static_cast<float>(renderHeight);
}

} // namespace fsr3