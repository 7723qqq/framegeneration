#pragma once

/**
 * @file fsr1_official_api.h
 * @brief FSR 1.0 official API wrapper for EASU upscaling and RCAS sharpening.
 *
 * Provides a C++ wrapper class around the FSR 1.0 spatial upscaling pipeline,
 * exposing configuration, EASU/RCAS dispatch, sharpness control, and
 * per-frame performance statistics.
 */

#include <cstdint>
#include <string>

namespace fsr1 {

/**
 *
 * @brief Configuration for FSR 1.0 spatial upscaling (render/display resolution, sharpness, RCAS toggle).
 *
 */

struct FSR1Config {
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    float sharpness = 0.5f;
    bool useRCAS = true;
};

/**
 *
 * @brief Cumulative per-frame performance statistics for FSR 1.0 operations.
 *
 */

struct FSR1Stats {
    uint64_t totalFrames = 0;
    float avgFrameTimeMs = 0.0f;
    float avgEasutimeMs = 0.0f;
    float avgRcasTimeMs = 0.0f;
};

/**
 *
 * @brief High-level wrapper for the FSR 1.0 EASU + RCAS spatial upscaling pipeline.
 *
 */

class FSR1OfficialAPI {
public:
    FSR1OfficialAPI();
    ~FSR1OfficialAPI();

    bool initialize(const FSR1Config& config);
    void shutdown();

    bool isInitialized() const { return initialized_; }

    bool dispatchEASU(uint32_t dispatchX, uint32_t dispatchY);
    bool dispatchRCAS(uint32_t dispatchX, uint32_t dispatchY);

    void setSharpness(float sharpness);
    void getStats(FSR1Stats& stats) const;

private:
    bool initialized_ = false;
    FSR1Config config_{};
    FSR1Stats stats_{};
};

} // namespace fsr1
