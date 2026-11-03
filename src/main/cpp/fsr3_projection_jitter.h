#ifndef FSR3_PROJECTION_JITTER_H
#define FSR3_PROJECTION_JITTER_H

#include <cstdint>

#include "fsr3_constants.h"

namespace fsr3 {

class ProjectionJitter {
public:

    static ProjectionJitter& getInstance();

    void initialize(uint32_t renderWidth, uint32_t renderHeight);

    void applyJitter(float* projectionMatrix);

    void removeJitter(float* projectionMatrix);

    void getJitterOffset(float& jitterX, float& jitterY) const;

    void getSubpixelOffset(float& offsetX, float& offsetY) const;

    int getFrameIndex() const { return frameIndex_; }

    bool isInitialized() const { return initialized_; }

    void reset();

private:
    ProjectionJitter() = default;
    uint32_t renderWidth_ = fsr3::constants::DEFAULT_RENDER_WIDTH;
    uint32_t renderHeight_ = fsr3::constants::DEFAULT_RENDER_HEIGHT;
    int frameIndex_ = 0;
    float currentJitterX_ = 0.0f;
    float currentJitterY_ = 0.0f;
    bool initialized_ = false;
};

}

#endif
