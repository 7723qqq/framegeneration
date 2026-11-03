#include "fsr3_complete_implementation.h"
#include "fsr3_native_interface.h"
#include "fsr_log.h"
#include <cstring>

namespace fsr3 {

CompleteImplementation& CompleteImplementation::getInstance() {
    static CompleteImplementation instance;
    return instance;
}

CompleteImplementation::~CompleteImplementation() {
    if (initialized_) shutdown();
}

bool CompleteImplementation::initialize() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (initialized_) return true;
    initialized_ = true;
    FSR_LOG_INFO("CompleteImplementation initialized");
    return true;
}

void CompleteImplementation::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    initialized_ = false;
    FSR_LOG_INFO("CompleteImplementation shut down");
}

::FSR3Context* CompleteImplementation::createContext(const FSR3InitParams* params) {
    if (!params) return nullptr;

    ::FSR3Context* ctx = nullptr;
    FSR3Result result = FSR3_Initialize(params, ctx);
    if (result != FSR3_OK) {
        FSR_LOG_ERROR("createContext failed: result=%d", result);
        return nullptr;
    }
    return ctx;
}

void CompleteImplementation::destroyContext(::FSR3Context* context) {
    if (!context) return;
    FSR3_Destroy(reinterpret_cast<::FSR3Context>(context));
}

FSR3Result CompleteImplementation::dispatch(::FSR3Context* context, const FSR3DispatchParams* params) {
    if (!context || !params) return FSR3_ERROR_INVALID_ARGUMENT;
    return FSR3_Dispatch(reinterpret_cast<::FSR3Context>(context), params);
}

FSR3Result CompleteImplementation::dispatchFrameGeneration(::FSR3Context* context, const FSR3FrameGenParams* params) {
    if (!context || !params) return FSR3_ERROR_INVALID_ARGUMENT;
    return FSR3_DispatchFrameGeneration(reinterpret_cast<::FSR3Context>(context), params);
}

FSR3Result CompleteImplementation::dispatchOpticalFlow(::FSR3Context* context, const FSR3OpticalFlowParams* params) {
    if (!context || !params) return FSR3_ERROR_INVALID_ARGUMENT;
    return FSR3_DispatchOpticalFlow(reinterpret_cast<::FSR3Context>(context), params);
}

void CompleteImplementation::getJitterOffset(::FSR3Context* context, int frameId, float& jitterX, float& jitterY) {
    FSR3JitterParams params{};
    FSR3_GetJitterOffset(reinterpret_cast<::FSR3Context>(context), &params, frameId);
    jitterX = params.offsetX;
    jitterY = params.offsetY;
}

FSR3Result CompleteImplementation::setSharpness(::FSR3Context* context, float sharpness) {
    if (!context) return FSR3_ERROR_INVALID_ARGUMENT;
    return FSR3_SetSharpness(reinterpret_cast<::FSR3Context>(context), sharpness);
}

FSR3Result CompleteImplementation::setQualityMode(::FSR3Context* context, FSR3QualityMode mode) {
    if (!context) return FSR3_ERROR_INVALID_ARGUMENT;
    return FSR3_SetQualityMode(reinterpret_cast<::FSR3Context>(context), mode);
}

FSR3Result CompleteImplementation::setDepthConfig(::FSR3Context* context, int inverted, int infinite, float nearPlane, float farPlane) {
    if (!context) return FSR3_ERROR_INVALID_ARGUMENT;
    return FSR3_SetDepthConfig(reinterpret_cast<::FSR3Context>(context), inverted, infinite, nearPlane, farPlane);
}

FSR3Result CompleteImplementation::resetHistory(::FSR3Context* context) {
    if (!context) return FSR3_ERROR_INVALID_ARGUMENT;
    return FSR3_ResetHistory(reinterpret_cast<::FSR3Context>(context));
}

void CompleteImplementation::getStats(::FSR3Context* context, FSR3Stats* stats) {
    if (!context || !stats) return;
    FSR3_GetStats(reinterpret_cast<::FSR3Context>(context), stats);
}

bool CompleteImplementation::isFrameGenerationSupported() const {
    return FSR3_IsFrameGenerationSupported() != 0;
}

bool CompleteImplementation::isFSR4Supported() const {
    return FSR3_IsFSR4Supported() != 0;
}

bool CompleteImplementation::isMLSupported() const {
    return FSR3_IsMLSupported() != 0;
}

const char* CompleteImplementation::getVersion() const {
    return "FSR3 v3.1.5 (CompleteImplementation)";
}

uint32_t CompleteImplementation::getVersionCode() const {
    return FSR3_VERSION;
}

} // namespace fsr3