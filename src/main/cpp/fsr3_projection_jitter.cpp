#include "fsr3_projection_jitter.h"
#include "fsr3_camera_jitter.h"
#include "fsr3_error_handling.h"
#include <cmath>
#include <cstring>

namespace fsr3 {

ProjectionJitter& ProjectionJitter::getInstance() {
    static ProjectionJitter instance;
    return instance;
}

void ProjectionJitter::initialize(uint32_t renderWidth, uint32_t renderHeight) {
    renderWidth_ = renderWidth;
    renderHeight_ = renderHeight;
    frameIndex_ = 0;
    initialized_ = true;

    CameraJitter::getInstance().initialize(renderWidth, renderHeight);
}

void ProjectionJitter::applyJitter(float* projectionMatrix) {
    if (!projectionMatrix || !initialized_) return;

    float jitterX, jitterY;
    CameraJitter::calculateHaltonJitter(frameIndex_, jitterX, jitterY);

    float offsetX = 2.0f * jitterX / static_cast<float>(renderWidth_);
    float offsetY = 2.0f * jitterY / static_cast<float>(renderHeight_);

    projectionMatrix[8] += offsetX;
    projectionMatrix[9] -= offsetY;

    currentJitterX_ = jitterX;
    currentJitterY_ = jitterY;

    frameIndex_++;
}

void ProjectionJitter::removeJitter(float* projectionMatrix) {
    if (!projectionMatrix || !initialized_) return;

    float offsetX = 2.0f * currentJitterX_ / static_cast<float>(renderWidth_);
    float offsetY = 2.0f * currentJitterY_ / static_cast<float>(renderHeight_);

    projectionMatrix[8] -= offsetX;
    projectionMatrix[9] += offsetY;
}

void ProjectionJitter::getJitterOffset(float& jitterX, float& jitterY) const {
    jitterX = currentJitterX_;
    jitterY = currentJitterY_;
}

void ProjectionJitter::getSubpixelOffset(float& offsetX, float& offsetY) const {
    offsetX = currentJitterX_ / static_cast<float>(renderWidth_);
    offsetY = currentJitterY_ / static_cast<float>(renderHeight_);
}

void ProjectionJitter::reset() {
    frameIndex_ = 0;
    currentJitterX_ = 0.0f;
    currentJitterY_ = 0.0f;
}

}
