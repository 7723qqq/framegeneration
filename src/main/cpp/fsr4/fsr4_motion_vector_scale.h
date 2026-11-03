#pragma once

#include <cstdint>

namespace fsr4 {
namespace vulkan {

/**
 * Motion Vector Time Scale Calculator
 *
 * Calculates the deltaTimeScale for FSR4 motion vector correction.
 * FSR AI model assumes fixed frame intervals (e.g., 16.67ms at 60Hz),
 * but zero-latency mode has variable frame intervals.
 *
 * correctedMotion = rawMotion * deltaTimeScale
 *
 * where deltaTimeScale = actualFrameTime / targetFrameTime
 */
class MotionVectorTimeScaleCalculator {
public:
    MotionVectorTimeScaleCalculator();

    /**
     * Update the calculator with new frame timing
     * @param actualFrameTimeMs Actual frame time in milliseconds
     * @param targetRefreshRateHz Target refresh rate in Hz
     */
    void update(float actualFrameTimeMs, float targetRefreshRateHz);

    /**
     * Get the calculated delta time scale
     * @return deltaTimeScale clamped to [0.5, 2.0]
     */
    float getDeltaTimeScale() const { return deltaTimeScale_; }

    /**
     * Get the target frame time in ms
     * @return Target frame time (1000 / refreshRate)
     */
    float getTargetFrameTimeMs() const { return targetFrameTimeMs_; }

    /**
     * Get the actual frame time in ms
     * @return Actual frame time from last update
     */
    float getActualFrameTimeMs() const { return actualFrameTimeMs_; }

    /**
     * Get the view space to meters conversion factor
     * @return Conversion factor
     */
    float getViewSpaceToMetersFactor() const { return viewSpaceToMetersFactor_; }

    /**
     * Set the view space to meters conversion factor
     * @param factor Conversion factor
     */
    void setViewSpaceToMetersFactor(float factor) { viewSpaceToMetersFactor_ = factor; }

    /**
     * Reset the history
     */
    void reset();

private:
    float deltaTimeScale_ = 1.0f;
    float targetFrameTimeMs_ = 16.67f;
    float actualFrameTimeMs_ = 16.67f;
    float viewSpaceToMetersFactor_ = 1.0f;

    static constexpr float MIN_TIME_SCALE = 0.5f;
    static constexpr float MAX_TIME_SCALE = 2.0f;
};

/**
 * Calculate delta time scale from frame times
 *
 * @param actualFrameTimeMs Actual frame time in milliseconds
 * @param targetRefreshRateHz Target refresh rate in Hz
 * @return deltaTimeScale clamped to [0.5, 2.0]
 */
float calculateDeltaTimeScale(float actualFrameTimeMs, float targetRefreshRateHz);

/**
 * Correct motion vector with time scale
 *
 * @param rawMotionX Raw motion vector X component
 * @param rawMotionY Raw motion vector Y component
 * @param deltaTimeScale Time scale factor
 * @param correctedMotionX Output corrected motion vector X
 * @param correctedMotionY Output corrected motion vector Y
 */
void correctMotionVector(float rawMotionX, float rawMotionY,
                         float deltaTimeScale,
                         float& correctedMotionX, float& correctedMotionY);

/**
 * Check if motion vector is valid (not too large)
 *
 * @param motionX Motion vector X
 * @param motionY Motion vector Y
 * @param maxResolution Maximum screen dimension
 * @return true if motion vector is valid
 */
bool isMotionVectorValid(float motionX, float motionY, uint32_t maxResolution);

} // namespace vulkan
} // namespace fsr4
