#ifndef FSR3_CAMERA_JITTER_H
#define FSR3_CAMERA_JITTER_H

#include <cstdint>

namespace fsr3 {

class CameraJitter {
public:

    static CameraJitter& getInstance();

    static void calculateHaltonJitter(int frameIndex, float& jitterX, float& jitterY);

    static void applyJitterToProjection(float* projectionMatrix, float jitterX, float jitterY,
                                         uint32_t renderWidth, uint32_t renderHeight);

    void initialize(uint32_t renderWidth, uint32_t renderHeight, int sampleCount = DEFAULT_SAMPLE_COUNT);

    void setSampleCount(int sampleCount);

    int getSampleCount() const { return sampleCount_; }

    void update();

    void getJitter(float& jitterX, float& jitterY) const;

    void getScaledJitter(float& jitterX, float& jitterY) const;

    int getFrameIndex() const { return frameIndex_; }

    bool isInitialized() const { return initialized_; }

private:
    CameraJitter() = default;

    static float haltonSequence(int index, int base);

    uint32_t renderWidth_ = 0;
    uint32_t renderHeight_ = 0;
    int frameIndex_ = 0;
    float jitterX_ = 0.0f;
    float jitterY_ = 0.0f;
    bool initialized_ = false;

    static constexpr int DEFAULT_SAMPLE_COUNT = 16;
    int sampleCount_ = DEFAULT_SAMPLE_COUNT;
};

}

#endif
