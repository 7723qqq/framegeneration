// Prevent Windows macros interference
#ifdef _WIN32
#ifndef NOMINMAX

#endif
// Prevent Windows ERROR macro interference
#ifdef ERROR
#undef ERROR
#endif
#endif

#include "fsr3_camera_jitter.h"
#include "fsr3_error_handling.h"
#include <cmath>

// Undef Windows SDK 'constants' macro AFTER all includes
// Windows SDK defines this macro which conflicts with fsr3::constants namespace
#ifdef constants
#undef constants
#endif

namespace fsr3 {

void CameraJitter::calculateHaltonJitter(int frameIndex, float& jitterX, float& jitterY) {
    int sampleCount = DEFAULT_SAMPLE_COUNT;
    if (CameraJitter::getInstance().initialized_) {
        sampleCount = CameraJitter::getInstance().sampleCount_;
    }

    int index = frameIndex % sampleCount;

    jitterX = haltonSequence(index + 1, 2) - 0.5f;
    jitterY = haltonSequence(index + 1, 3) - 0.5f;
}

void CameraJitter::applyJitterToProjection(float* projectionMatrix, float jitterX, float jitterY,
                                            uint32_t renderWidth, uint32_t renderHeight) {
    if (!projectionMatrix) return;

    float offsetX = 2.0f * jitterX / static_cast<float>(renderWidth);
    float offsetY = 2.0f * jitterY / static_cast<float>(renderHeight);

    projectionMatrix[8] += offsetX;
    projectionMatrix[9] += offsetY;
}

float CameraJitter::haltonSequence(int index, int base) {
    float f = 1.0f;
    float result = 0.0f;
    int i = index;

    while (i > 0) {
        f /= static_cast<float>(base);
        result += f * static_cast<float>(i % base);
        i /= base;
    }

    return result;
}

CameraJitter& CameraJitter::getInstance() {
    static CameraJitter instance;
    return instance;
}

void CameraJitter::initialize(uint32_t renderWidth, uint32_t renderHeight, int sampleCount) {
    if (renderWidth == 0 || renderHeight == 0) {
        FSR3_LOG_ERROR_FMT("CameraJitter::initialize - : %ux%u", renderWidth, renderHeight);
        return;
    }

    if (sampleCount <= 0 || sampleCount > 64) {
        FSR3_LOG_WARN_FMT("CameraJitter::initialize - Invalid sampleCount: %d, defaulting to %d", 
                      sampleCount, DEFAULT_SAMPLE_COUNT);
        sampleCount = DEFAULT_SAMPLE_COUNT;
    }

    renderWidth_ = renderWidth;
    renderHeight_ = renderHeight;
    sampleCount_ = sampleCount;
    frameIndex_ = 0;
    initialized_ = true;

    FSR3_LOG_INFO_FMT("CameraJitter : =%ux%u, =%d", 
                  renderWidth, renderHeight, sampleCount);
}

void CameraJitter::setSampleCount(int sampleCount) {
    if (sampleCount <= 0 || sampleCount > 64) {
        FSR3_LOG_WARN_FMT("CameraJitter::setSampleCount - : %d", sampleCount);
        return;
    }

    sampleCount_ = sampleCount;
    frameIndex_ = 0;

    FSR3_LOG_INFO_FMT("CameraJitter : %d", sampleCount);
}

void CameraJitter::update() {
    if (!initialized_) return;

    calculateHaltonJitter(frameIndex_, jitterX_, jitterY_);
    frameIndex_++;
}

void CameraJitter::getJitter(float& jitterX, float& jitterY) const {
    jitterX = jitterX_;
    jitterY = jitterY_;
}

void CameraJitter::getScaledJitter(float& jitterX, float& jitterY) const {
    if (renderWidth_ == 0 || renderHeight_ == 0) {
        jitterX = 0.0f;
        jitterY = 0.0f;
        return;
    }

    jitterX = jitterX_ / static_cast<float>(renderWidth_);
    jitterY = jitterY_ / static_cast<float>(renderHeight_);
}

}
