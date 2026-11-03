#include "fsr3_native.h"
#include "fsr3_context.h"
#include "fsr3_error_handling.h"
#include "fsr3_globals.h"
#include "fsr3_hardware_detection.h"
#include <cstring>
#include <vector>
#include <memory>

static std::vector<std::unique_ptr<fsr3::FSR3Context>> g_contexts;

extern "C" {

FSR3NativeResult FSR3Native_Initialize(const FSR3NativeInitParams* params, FSR3NativeContext* outContext) {
    if (!params || !outContext) {
        return FSR3_NATIVE_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    try {
        auto context = std::make_unique<fsr3::FSR3Context>();

        fsr3::ContextConfig config;
        config.renderWidth = params->renderWidth;
        config.renderHeight = params->renderHeight;
        config.displayWidth = params->displayWidth;
        config.displayHeight = params->displayHeight;
        config.sharpness = params->sharpness;
        config.enableFrameGeneration = params->enableFrameGeneration != 0;
        config.enableDepthInverted = params->enableDepthInverted != 0;
        config.enableDepthInfinite = params->enableDepthInfinite != 0;
        config.enableAutoExposure = params->enableAutoExposure != 0;
        config.qualityMode = static_cast<fsr3::QualityMode>(params->qualityMode);

        VkDevice device = static_cast<VkDevice>(params->device);
        VkPhysicalDevice physicalDevice = static_cast<VkPhysicalDevice>(params->physicalDevice);
        VkQueue queue = static_cast<VkQueue>(params->queue);

        if (!context->initialize(config, device, physicalDevice, queue)) {
            return FSR3_NATIVE_ERROR_INTERNAL;
        }

        *outContext = reinterpret_cast<FSR3NativeContext>(context.get());
        g_contexts.push_back(std::move(context));

        return FSR3_NATIVE_OK;

    } catch (const std::exception& e) {
        FSR_LOG_ERROR("Exception in FSR3Native_Initialize: %s", e.what());
        return FSR3_NATIVE_ERROR_INTERNAL;
    }
}

void FSR3Native_Destroy(FSR3NativeContext context) {
    if (!context) return;

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = std::find_if(g_contexts.begin(), g_contexts.end(),
        [context](const std::unique_ptr<fsr3::FSR3Context>& ctx) {
            return ctx.get() == reinterpret_cast<fsr3::FSR3Context*>(context);
        });

    if (it != g_contexts.end()) {
        (*it)->shutdown();
        g_contexts.erase(it);
    }
}

FSR3NativeResult FSR3Native_Dispatch(FSR3NativeContext context, const FSR3NativeDispatchParams* params) {
    if (!context || !params) {
        return FSR3_NATIVE_ERROR_INVALID_ARGUMENT;
    }

    try {
        auto* ctx = reinterpret_cast<fsr3::FSR3Context*>(context);

        fsr3::FrameData frameData;
        frameData.colorImage = static_cast<VkImage>(params->colorTexture);
        frameData.depthImage = static_cast<VkImage>(params->depthTexture);
        frameData.motionVectorImage = static_cast<VkImage>(params->motionVectorTexture);
        frameData.reactiveMaskImage = static_cast<VkImage>(params->reactiveMaskTexture);
        frameData.outputImage = static_cast<VkImage>(params->outputTexture);
        frameData.jitterX = params->jitterX;
        frameData.jitterY = params->jitterY;
        frameData.deltaTime = params->deltaTime;
        frameData.nearPlane = params->nearPlane;
        frameData.farPlane = params->farPlane;
        frameData.frameId = params->frameId;
        frameData.resetHistory = params->resetHistory != 0;

        VkCommandBuffer cmd = static_cast<VkCommandBuffer>(params->commandBuffer);

        if (!ctx->dispatch(frameData, cmd)) {
            return FSR3_NATIVE_ERROR_INTERNAL;
        }

        return FSR3_NATIVE_OK;

    } catch (const std::exception& e) {
        FSR_LOG_ERROR("Exception in FSR3Native_Dispatch: %s", e.what());
        return FSR3_NATIVE_ERROR_INTERNAL;
    }
}

void FSR3Native_GetJitterOffset(FSR3NativeContext context, int frameId, float* jitterX, float* jitterY) {
    if (!jitterX || !jitterY) return;

    auto* ctx = reinterpret_cast<fsr3::FSR3Context*>(context);
    if (ctx) {
        ctx->getJitterOffset(frameId, *jitterX, *jitterY);
    } else {
        *jitterX = 0.0f;
        *jitterY = 0.0f;
    }
}

FSR3NativeResult FSR3Native_SetSharpness(FSR3NativeContext context, float sharpness) {
    if (!context) {
        return FSR3_NATIVE_ERROR_INVALID_ARGUMENT;
    }

    auto* ctx = reinterpret_cast<fsr3::FSR3Context*>(context);
    ctx->setSharpness(sharpness);

    return FSR3_NATIVE_OK;
}

FSR3NativeResult FSR3Native_ResetHistory(FSR3NativeContext context) {
    if (!context) {
        return FSR3_NATIVE_ERROR_INVALID_ARGUMENT;
    }

    auto* ctx = reinterpret_cast<fsr3::FSR3Context*>(context);
    ctx->resetHistory();

    return FSR3_NATIVE_OK;
}

FSR3NativeResult FSR3Native_UpdateResolution(FSR3NativeContext context,
                                              uint32_t renderWidth, uint32_t renderHeight,
                                              uint32_t displayWidth, uint32_t displayHeight) {
    if (!context) {
        return FSR3_NATIVE_ERROR_INVALID_ARGUMENT;
    }

    auto* ctx = reinterpret_cast<fsr3::FSR3Context*>(context);
    ctx->updateResolution(renderWidth, renderHeight, displayWidth, displayHeight);

    return FSR3_NATIVE_OK;
}

int FSR3Native_IsFrameGenerationSupported(void) {
    return IsFSR3FrameGenerationSupported() ? 1 : 0;
}

const char* FSR3Native_GetVersion(void) {
    return "FSR3 Native v3.1.0";
}

void FSR3Native_GetRenderResolution(uint32_t displayWidth, uint32_t displayHeight,
                                     FSR3NativeQualityMode mode,
                                     uint32_t* outRenderWidth, uint32_t* outRenderHeight) {
    if (!outRenderWidth || !outRenderHeight) return;

    auto res = fsr3::getRenderResolutionForQuality(
        displayWidth, displayHeight, static_cast<fsr3::QualityMode>(mode));

    *outRenderWidth = res.first;
    *outRenderHeight = res.second;
}

}
