#include "fsr3_depth_manager.h"
#include <cstring>
#include <cmath>
#include <algorithm>

DepthConfiguration DepthManager::AutoDetectDepthConfiguration(
    const float* depthData, 
    uint32_t width, 
    uint32_t height,
    float nearPlane,
    float farPlane
) {
    DepthConfiguration config = {};
    config.depthInverted = false;
    config.infiniteFarPlane = false;
    config.nearPlane = nearPlane;
    config.farPlane = farPlane;
    config.confidence = 0.0f;

    if (!depthData || width == 0 || height == 0) {
        return config;
    }

    const uint32_t sampleCount = 16;
    const uint32_t stepX = width / sampleCount;
    const uint32_t stepY = height / sampleCount;

    float minDepth = 1.0f;
    float maxDepth = 0.0f;
    float centerDepth = 0.0f;
    float cornerDepthSum = 0.0f;
    uint32_t cornerCount = 0;

    for (uint32_t y = 0; y < height; y += stepY) {
        for (uint32_t x = 0; x < width; x += stepX) {
            uint32_t index = y * width + x;
            float depth = depthData[index];

            if (depth < minDepth) minDepth = depth;
            if (depth > maxDepth) maxDepth = depth;

            if (x == width / 2 && y == height / 2) {
                centerDepth = depth;
            }

            if ((x == 0 || x == width - 1) && (y == 0 || y == height - 1)) {
                cornerDepthSum += depth;
                cornerCount++;
            }
        }
    }

    float avgCornerDepth = cornerCount > 0 ? cornerDepthSum / cornerCount : 0.0f;

    if (minDepth < 0.1f && maxDepth > 0.9f) {
        if (centerDepth > 0.5f) {
            config.depthInverted = true;
            config.confidence = 0.9f;
        } else {
            config.depthInverted = false;
            config.confidence = 0.7f;
        }
    } else if (maxDepth > 0.9f) {
        config.depthInverted = true;
        config.confidence = 0.6f;
    } else {
        config.depthInverted = true;
        config.confidence = 0.5f;
    }

    if (config.depthInverted) {
        if (avgCornerDepth < 0.01f) {
            config.infiniteFarPlane = true;
            config.confidence = std::max(config.confidence, 0.8f);
        }
    } else {
        if (avgCornerDepth > 0.99f) {
            config.infiniteFarPlane = true;
            config.confidence = std::max(config.confidence, 0.8f);
        }
    }

    return config;
}

DepthConfiguration DepthManager::DetectFromProjectionMatrix(
    const float* projectionMatrix,
    float nearPlane,
    float farPlane
) {
    DepthConfiguration config = {};
    config.depthInverted = false;
    config.infiniteFarPlane = false;
    config.nearPlane = nearPlane;
    config.farPlane = farPlane;
    config.confidence = 1.0f;

    if (!projectionMatrix) {
        return config;
    }

    float m10 = projectionMatrix[10];
    float m14 = projectionMatrix[14];

    if (m10 > 0) {
        config.depthInverted = true;
    } else {
        config.depthInverted = false;
    }

    if (std::abs(m10) > 0.99f) {
        config.infiniteFarPlane = true;
    }

    if (config.depthInverted) {
        if (std::abs(m10 - 1.0f) > 0.001f) {
            config.nearPlane = -m14 / (m10 + 1.0f) / 2.0f;
            config.farPlane = config.nearPlane * m10;
        } else {
            config.infiniteFarPlane = true;
            config.farPlane = 1e10f;
        }
    } else {
        if (std::abs(m10 + 1.0f) > 0.001f) {
            config.nearPlane = -m14 / (-m10 + 1.0f) / 2.0f;
            config.farPlane = config.nearPlane * (-m10);
        }
    }

    return config;
}

float DepthManager::LinearizeDepth(
    float depth,
    float nearPlane,
    float farPlane,
    bool inverted
) {
    if (inverted) {
        if (farPlane > 1e9f) {
            return nearPlane / (nearPlane + (1.0f - depth) * farPlane);
        } else {
            return (nearPlane * farPlane) / (farPlane + (nearPlane - farPlane) * depth);
        }
    } else {
        if (farPlane > 1e9f) {
            return nearPlane / (1.0f - depth);
        } else {
            return (nearPlane * farPlane) / (farPlane - (farPlane - nearPlane) * depth);
        }
    }
}

float DepthManager::DepthFromLinear(
    float linearDepth,
    float nearPlane,
    float farPlane,
    bool inverted
) {
    if (inverted) {
        if (farPlane > 1e9f) {
            return 1.0f - nearPlane / linearDepth;
        } else {
            return (farPlane + nearPlane * farPlane / linearDepth) / (farPlane - nearPlane);
        }
    } else {
        if (farPlane > 1e9f) {
            return 1.0f - nearPlane / linearDepth;
        } else {
            return (farPlane - nearPlane * farPlane / linearDepth) / (farPlane - nearPlane);
        }
    }
}

uint32_t DepthManager::ConvertToFSR3Flags(const DepthConfiguration& config) {
    uint32_t flags = 0;

    if (config.depthInverted) {
        flags |= 0x00000001;
    }

    if (config.infiniteFarPlane) {
        flags |= 0x00000002;
    }

    return flags;
}

DepthConfiguration DepthManager::ParseFromFSR3Flags(uint32_t flags) {
    DepthConfiguration config = {};

    config.depthInverted = (flags & 0x00000001) != 0;
    config.infiniteFarPlane = (flags & 0x00000002) != 0;
    config.confidence = 1.0f;

    return config;
}

bool DepthManager::ValidateDepthBuffer(
    const float* depthData,
    uint32_t width,
    uint32_t height
) {
    if (!depthData || width == 0 || height == 0) {
        return false;
    }

    const uint32_t sampleCount = 64;
    const uint32_t stepX = std::max(1u, width / sampleCount);
    const uint32_t stepY = std::max(1u, height / sampleCount);

    uint32_t validCount = 0;
    uint32_t invalidCount = 0;

    for (uint32_t y = 0; y < height; y += stepY) {
        for (uint32_t x = 0; x < width; x += stepX) {
            uint32_t index = y * width + x;
            float depth = depthData[index];

            if (depth >= 0.0f && depth <= 1.0f) {
                validCount++;
            } else {
                invalidCount++;
            }

            if (invalidCount > validCount) {
                return false;
            }
        }
    }

    float validRatio = static_cast<float>(validCount) / (validCount + invalidCount);
    return validRatio > 0.9f;
}

DepthStatistics DepthManager::GetDepthStatistics(
    const float* depthData,
    uint32_t width,
    uint32_t height
) {
    DepthStatistics stats = {};

    if (!depthData || width == 0 || height == 0) {
        return stats;
    }

    stats.minDepth = 1.0f;
    stats.maxDepth = 0.0f;
    stats.avgDepth = 0.0f;

    uint32_t count = 0;

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t index = y * width + x;
            float depth = depthData[index];

            if (depth >= 0.0f && depth <= 1.0f) {
                if (depth < stats.minDepth) stats.minDepth = depth;
                if (depth > stats.maxDepth) stats.maxDepth = depth;
                stats.avgDepth += depth;
                count++;
            }
        }
    }

    if (count > 0) {
        stats.avgDepth /= count;
    }

    stats.pixelCount = width * height;
    stats.validPixelCount = count;
    stats.coverage = static_cast<float>(count) / stats.pixelCount;

    return stats;
}
