#pragma once

#include <cstdint>
#include <string>

namespace fsr4 {

struct FSR4Config {
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    float sharpness = 0.5f;
    bool enableFrameGeneration = true;
    bool enableAutoExposure = false;
    bool enableReactiveMask = false;
    int qualityMode = 2;
};

struct FSR4Stats {
    uint64_t totalFrames = 0;
    uint64_t generatedFrames = 0;
    float avgFrameTimeMs = 0.0f;
    float avgInterpolationTimeMs = 0.0f;
    float avgUpscaleTimeMs = 0.0f;
};

class FSR4OfficialAPI {
public:
    FSR4OfficialAPI();
    ~FSR4OfficialAPI();

    bool initialize(const FSR4Config& config);
    void shutdown();

    bool isInitialized() const { return initialized_; }

    bool dispatchUpscale(uint32_t dispatchX, uint32_t dispatchY);
    bool dispatchFrameGeneration(uint32_t dispatchX, uint32_t dispatchY);

    void setSharpness(float sharpness);
    void setQualityMode(int mode);
    void getJitterOffset(int frameId, float& jitterX, float& jitterY) const;
    void getStats(FSR4Stats& stats) const;

private:
    bool initialized_ = false;
    FSR4Config config_{};
    FSR4Stats stats_{};
    int frameId_ = 0;
};

} // namespace fsr4
