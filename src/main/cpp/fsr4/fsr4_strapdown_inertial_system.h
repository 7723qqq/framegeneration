#pragma once

#include <cstdint>
#include <cmath>
#include <algorithm>

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace fsr4 {
namespace vulkan {

/**
 * Strapdown Inertial Navigation System (INS)
 *
 * Implements frame time scaling correction for FSR4 by tracking
 * camera orientation and velocity using inertial measurements.
 *
 * Used for Motion Vector Time Scale Correction (FSR4-02) to
 * account for variable frame times when scaling motion vectors.
 */
class StrapdownInertialSystem {
public:
    struct Config {
        float deltaTimeScaleMin = 0.5f;
        float deltaTimeScaleMax = 2.0f;
        float velocityDamping = 0.98f;
        float orientationSmoothing = 0.95f;
        float defaultViewSpaceToMeters = 1.0f;
        bool enableTimeScaleCorrection = true;
    };

    struct State {
        glm::quat orientation;
        glm::vec3 velocity;
        glm::vec3 angularVelocity;
        float deltaTimeScale;
        float frameTimeRatio;
        uint64_t lastFrameIndex;
        bool isValid;
    };

    struct CameraParameters {
        float cameraNear;
        float cameraFar;
        float fovVertical;
        float aspectRatio;
    };

    struct MotionVectorCorrection {
        glm::vec2 correctedMotionVector;
        float timeScaleFactor;
        float confidence;
        bool isValid;
    };

    StrapdownInertialSystem();
    ~StrapdownInertialSystem();

    void initialize(const Config& config);
    void shutdown();

    void reset();

    void setCameraParameters(const CameraParameters& params);
    void setViewSpaceToMetersFactor(float factor);

    void update(
        uint64_t frameIndex,
        float deltaTimeMs,
        const glm::quat& cameraOrientation,
        const glm::vec3& cameraPosition,
        const glm::vec3& cameraVelocity
    );

    MotionVectorCorrection correctMotionVector(
        const glm::vec2& motionVector,
        float motionVectorScaleX,
        float motionVectorScaleY,
        float cameraNear,
        float cameraFar
    ) const;

    float computeDeltaTimeScale(float targetFrameTimeMs, float actualFrameTimeMs) const;
    float computeViewSpaceToMetersFactor(float cameraNear, float cameraFovVertical) const;

    bool isInitialized() const { return initialized_; }
    const State& getState() const { return state_; }
    const Config& getConfig() const { return config_; }

    float getAverageLatencyMs() const;
    float getTimeScaleCorrectionFactor() const { return state_.deltaTimeScale; }

private:
    void updateOrientation(const glm::quat& newOrientation, float deltaTime);
    void updateVelocity(const glm::vec3& newVelocity, float deltaTime);
    void updateDeltaTimeScale(float targetDt, float actualDt);
    void smoothOrientation(const glm::quat& measured, const glm::quat& predicted, float alpha);
    void dampVelocity(float deltaTime);

    glm::quat predictOrientation(float deltaTime) const;
    glm::vec3 predictVelocity(float deltaTime) const;

    float computeMotionVectorMagnitude(const glm::vec2& mv) const;
    float computeConfidence(const glm::vec2& motionVector) const;

    bool initialized_;
    Config config_;
    State state_;
    CameraParameters cameraParams_;

    uint64_t totalFrames_;
    float cumulativeLatencyMs_;
    float lastPredictedDeltaTimeMs_;
};

inline StrapdownInertialSystem::StrapdownInertialSystem()
    : initialized_(false)
    , totalFrames_(0)
    , cumulativeLatencyMs_(0.0f)
    , lastPredictedDeltaTimeMs_(16.67f)
{
    state_.orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    state_.velocity = glm::vec3(0.0f);
    state_.angularVelocity = glm::vec3(0.0f);
    state_.deltaTimeScale = 1.0f;
    state_.frameTimeRatio = 1.0f;
    state_.lastFrameIndex = 0;
    state_.isValid = false;

    cameraParams_.cameraNear = 0.1f;
    cameraParams_.cameraFar = 1000.0f;
    cameraParams_.fovVertical = 1.0472f;
    cameraParams_.aspectRatio = 16.0f / 9.0f;
}

inline StrapdownInertialSystem::~StrapdownInertialSystem() {
    shutdown();
}

inline void StrapdownInertialSystem::initialize(const Config& config) {
    config_ = config;
    reset();
    initialized_ = true;
}

inline void StrapdownInertialSystem::shutdown() {
    initialized_ = false;
}

inline void StrapdownInertialSystem::reset() {
    state_.orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    state_.velocity = glm::vec3(0.0f);
    state_.angularVelocity = glm::vec3(0.0f);
    state_.deltaTimeScale = 1.0f;
    state_.frameTimeRatio = 1.0f;
    state_.lastFrameIndex = 0;
    state_.isValid = true;

    totalFrames_ = 0;
    cumulativeLatencyMs_ = 0.0f;
    lastPredictedDeltaTimeMs_ = 16.67f;
}

inline void StrapdownInertialSystem::setCameraParameters(const CameraParameters& params) {
    cameraParams_ = params;
}

inline void StrapdownInertialSystem::setViewSpaceToMetersFactor(float factor) {
    config_.defaultViewSpaceToMeters = factor;
}

inline void StrapdownInertialSystem::update(
    uint64_t frameIndex,
    float deltaTimeMs,
    const glm::quat& cameraOrientation,
    const glm::vec3& cameraPosition,
    const glm::vec3& cameraVelocity
) {
    if (!initialized_ || !config_.enableTimeScaleCorrection) {
        return;
    }

    if (frameIndex <= state_.lastFrameIndex) {
        return;
    }

    float deltaTime = deltaTimeMs * 0.001f;

    if (state_.isValid) {
        glm::quat predictedOrientation = predictOrientation(deltaTime);

        smoothOrientation(cameraOrientation, predictedOrientation, config_.orientationSmoothing);

        updateOrientation(cameraOrientation, deltaTime);

        updateVelocity(cameraVelocity, deltaTime);
        dampVelocity(deltaTime);

        float targetDt = 16.67f;
        float actualDt = deltaTimeMs;
        updateDeltaTimeScale(targetDt, actualDt);

        glm::quat orientationDiff = cameraOrientation * glm::inverse(state_.orientation);
        glm::vec3 angularVel = glm::eulerAngles(orientationDiff) / deltaTime;
        state_.angularVelocity = glm::mix(state_.angularVelocity, angularVel, 0.5f);

    } else {
        state_.orientation = cameraOrientation;
        state_.velocity = cameraVelocity;
        state_.deltaTimeScale = 1.0f;
        state_.isValid = true;
    }

    state_.lastFrameIndex = frameIndex;

    float latency = std::abs(deltaTimeMs - lastPredictedDeltaTimeMs_);
    cumulativeLatencyMs_ += latency;
    totalFrames_++;
    lastPredictedDeltaTimeMs_ = deltaTimeMs;
}

inline void StrapdownInertialSystem::updateOrientation(const glm::quat& newOrientation, float deltaTime) {
    state_.orientation = glm::normalize(newOrientation);
}

inline void StrapdownInertialSystem::updateVelocity(const glm::vec3& newVelocity, float deltaTime) {
    state_.velocity = newVelocity;
}

inline void StrapdownInertialSystem::updateDeltaTimeScale(float targetDt, float actualDt) {
    if (targetDt <= 0.0f || actualDt <= 0.0f) {
        state_.deltaTimeScale = 1.0f;
        return;
    }

    state_.frameTimeRatio = targetDt / actualDt;

    float rawScale = actualDt / targetDt;
    state_.deltaTimeScale = std::clamp(rawScale, config_.deltaTimeScaleMin, config_.deltaTimeScaleMax);
}

inline void StrapdownInertialSystem::smoothOrientation(
    const glm::quat& measured,
    const glm::quat& predicted,
    float alpha
) {
    float dot = glm::dot(measured, predicted);

    if (dot < 0.0f) {
        state_.orientation = glm::normalize(glm::mix(measured, -predicted, alpha));
    } else {
        state_.orientation = glm::normalize(glm::mix(measured, predicted, alpha));
    }
}

inline void StrapdownInertialSystem::dampVelocity(float deltaTime) {
    float dampingFactor = std::pow(config_.velocityDamping, deltaTime * 60.0f);
    state_.velocity *= dampingFactor;
}

inline glm::quat StrapdownInertialSystem::predictOrientation(float deltaTime) const {
    float angularMag = glm::length(state_.angularVelocity);
    if (angularMag < 0.0001f) {
        return state_.orientation;
    }

    float halfAngle = angularMag * deltaTime * 0.5f;
    glm::vec3 axis = state_.angularVelocity / angularMag;
    glm::quat prediction = glm::quat(std::cos(halfAngle), axis * std::sin(halfAngle));

    return glm::normalize(prediction * state_.orientation);
}

inline glm::vec3 StrapdownInertialSystem::predictVelocity(float deltaTime) const {
    return state_.velocity;
}

inline float StrapdownInertialSystem::computeMotionVectorMagnitude(const glm::vec2& mv) const {
    return std::sqrt(mv.x * mv.x + mv.y * mv.y);
}

inline float StrapdownInertialSystem::computeConfidence(const glm::vec2& motionVector) const {
    float magnitude = computeMotionVectorMagnitude(motionVector);

    float maxExpectedMv = 0.5f;

    if (magnitude < 0.001f) {
        return 0.0f;
    }

    float confidence = std::min(magnitude / maxExpectedMv, 1.0f);

    confidence *= state_.deltaTimeScale;

    return std::clamp(confidence, 0.0f, 1.0f);
}

inline StrapdownInertialSystem::MotionVectorCorrection
StrapdownInertialSystem::correctMotionVector(
    const glm::vec2& motionVector,
    float motionVectorScaleX,
    float motionVectorScaleY,
    float cameraNear,
    float cameraFovVertical
) const {
    MotionVectorCorrection result = {};
    result.isValid = false;

    if (!initialized_ || !state_.isValid || !config_.enableTimeScaleCorrection) {
        result.correctedMotionVector = motionVector;
        result.timeScaleFactor = 1.0f;
        result.confidence = 1.0f;
        result.isValid = true;
        return result;
    }

    float deltaTimeScale = computeDeltaTimeScale(16.67f, lastPredictedDeltaTimeMs_);

    float viewSpaceToMeters = computeViewSpaceToMetersFactor(cameraNear, cameraFovVertical);

    float timeScaleFactor = state_.deltaTimeScale * viewSpaceToMeters;

    result.correctedMotionVector = motionVector * timeScaleFactor;

    result.timeScaleFactor = timeScaleFactor;
    result.confidence = computeConfidence(motionVector);
    result.isValid = true;

    return result;
}

inline float StrapdownInertialSystem::computeDeltaTimeScale(float targetFrameTimeMs, float actualFrameTimeMs) const {
    if (actualFrameTimeMs <= 0.0f || targetFrameTimeMs <= 0.0f) {
        return 1.0f;
    }

    float scale = targetFrameTimeMs / actualFrameTimeMs;
    return std::clamp(scale, config_.deltaTimeScaleMin, config_.deltaTimeScaleMax);
}

inline float StrapdownInertialSystem::computeViewSpaceToMetersFactor(float cameraNear, float cameraFovVertical) const {
    if (cameraFovVertical <= 0.0f || cameraNear <= 0.0f) {
        return config_.defaultViewSpaceToMeters;
    }

    float tanHalfFov = std::tan(cameraFovVertical * 0.5f);
    if (tanHalfFov < 0.0001f) {
        return config_.defaultViewSpaceToMeters;
    }

    float viewSpaceToMeters = cameraNear * tanHalfFov;

    viewSpaceToMeters = std::clamp(viewSpaceToMeters, 0.01f, 100.0f);

    return viewSpaceToMeters;
}

inline float StrapdownInertialSystem::getAverageLatencyMs() const {
    if (totalFrames_ == 0) {
        return 0.0f;
    }
    return cumulativeLatencyMs_ / static_cast<float>(totalFrames_);
}

}
}
