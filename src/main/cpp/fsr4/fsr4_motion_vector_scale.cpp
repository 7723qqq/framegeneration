#include "fsr4_motion_vector_scale.h"
#include "fsr4_log.h"

#include <cmath>

namespace fsr4 {
namespace vulkan {

// ============================================================================
// MotionVectorTimeScaleCalculator Implementation
// ============================================================================

MotionVectorTimeScaleCalculator::MotionVectorTimeScaleCalculator()
    : deltaTimeScale_(1.0f)
    , targetFrameTimeMs_(16.67f)
    , actualFrameTimeMs_(16.67f)
    , viewSpaceToMetersFactor_(1.0f)
{
}

void MotionVectorTimeScaleCalculator::update(float actualFrameTimeMs, float targetRefreshRateHz) {
    if (targetRefreshRateHz <= 0.0f) {
        FSR4_LOG_WARN("[FSR4 MV Scale] Invalid refresh rate: %.2f Hz", targetRefreshRateHz);
        return;
    }

    actualFrameTimeMs_ = actualFrameTimeMs;
    targetFrameTimeMs_ = 1000.0f / targetRefreshRateHz;

    // Calculate delta time scale
    deltaTimeScale_ = calculateDeltaTimeScale(actualFrameTimeMs_, targetRefreshRateHz);

    FSR4_LOG_DEBUG("[FSR4 MV Scale] Actual: %.2f ms, Target: %.2f ms, Scale: %.4f",
                   actualFrameTimeMs_, targetFrameTimeMs_, deltaTimeScale_);
}

void MotionVectorTimeScaleCalculator::reset() {
    deltaTimeScale_ = 1.0f;
    targetFrameTimeMs_ = 16.67f;
    actualFrameTimeMs_ = 16.67f;
}

// ============================================================================
// Utility Functions Implementation
// ============================================================================

float calculateDeltaTimeScale(float actualFrameTimeMs, float targetRefreshRateHz) {
    if (targetRefreshRateHz <= 0.0f) {
        return 1.0f;
    }

    float targetFrameTimeMs = 1000.0f / targetRefreshRateHz;
    if (targetFrameTimeMs <= 0.0f) {
        return 1.0f;
    }

    float scale = actualFrameTimeMs / targetFrameTimeMs;

    // Clamp to [0.5, 2.0] for safety
    // Scale < 0.5: Frame time too short, limit to prevent over-amplification
    // Scale > 2.0: Frame time too long, limit to prevent motion blur
    constexpr float MIN_TIME_SCALE = 0.5f;
    constexpr float MAX_TIME_SCALE = 2.0f;

    if (scale < MIN_TIME_SCALE) {
        FSR4_LOG_WARN("[FSR4 MV Scale] Time scale %.4f < %.4f, clamping", scale, MIN_TIME_SCALE);
        scale = MIN_TIME_SCALE;
    } else if (scale > MAX_TIME_SCALE) {
        FSR4_LOG_WARN("[FSR4 MV Scale] Time scale %.4f > %.4f, clamping", scale, MAX_TIME_SCALE);
        scale = MAX_TIME_SCALE;
    }

    return scale;
}

void correctMotionVector(float rawMotionX, float rawMotionY,
                         float deltaTimeScale,
                         float& correctedMotionX, float& correctedMotionY) {
    // Apply time scale correction
    correctedMotionX = rawMotionX * deltaTimeScale;
    correctedMotionY = rawMotionY * deltaTimeScale;
}

bool isMotionVectorValid(float motionX, float motionY, uint32_t maxResolution) {
    if (maxResolution == 0) {
        return false;
    }

    // Maximum motion is half of screen dimension
    float maxMotion = static_cast<float>(maxResolution) * 0.5f;

    // Check if motion vector magnitude exceeds maximum
    float motionMagnitude = std::sqrt(motionX * motionX + motionY * motionY);

    if (motionMagnitude > maxMotion) {
        FSR4_LOG_DEBUG("[FSR4 MV Scale] Motion vector too large: %.2f > %.2f", motionMagnitude, maxMotion);
        return false;
    }

    // Check for NaN or Inf
    if (std::isnan(motionX) || std::isnan(motionY) ||
        std::isinf(motionX) || std::isinf(motionY)) {
        FSR4_LOG_WARN("[FSR4 MV Scale] Invalid motion vector: (%.2f, %.2f)", motionX, motionY);
        return false;
    }

    return true;
}

} // namespace vulkan
} // namespace fsr4
