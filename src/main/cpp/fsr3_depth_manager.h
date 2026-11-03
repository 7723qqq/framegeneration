#ifndef FSR3_DEPTH_MANAGER_H
#define FSR3_DEPTH_MANAGER_H

#include <cstdint>

#include "fsr3_constants.h"

struct DepthConfiguration {
    bool depthInverted;
    bool infiniteFarPlane;
    float nearPlane;
    float farPlane;
    float confidence;
};

struct DepthStatistics {
    float minDepth;
    float maxDepth;
    float avgDepth;
    uint32_t pixelCount;
    uint32_t validPixelCount;
    float coverage;
};

class DepthManager {
public:

    static DepthConfiguration AutoDetectDepthConfiguration(
        const float* depthData,
        uint32_t width,
        uint32_t height,
        float nearPlane = fsr3::constants::DEFAULT_NEAR_PLANE,
        float farPlane = fsr3::constants::DEFAULT_FAR_PLANE
    );

    static DepthConfiguration DetectFromProjectionMatrix(
        const float* projectionMatrix,
        float nearPlane = fsr3::constants::DEFAULT_NEAR_PLANE,
        float farPlane = fsr3::constants::DEFAULT_FAR_PLANE
    );

    static float LinearizeDepth(
        float depth,
        float nearPlane,
        float farPlane,
        bool inverted
    );

    static float DepthFromLinear(
        float linearDepth,
        float nearPlane,
        float farPlane,
        bool inverted
    );

    static uint32_t ConvertToFSR3Flags(const DepthConfiguration& config);

    static DepthConfiguration ParseFromFSR3Flags(uint32_t flags);

    static bool ValidateDepthBuffer(
        const float* depthData,
        uint32_t width,
        uint32_t height
    );

    static DepthStatistics GetDepthStatistics(
        const float* depthData,
        uint32_t width,
        uint32_t height
    );
};

#endif
