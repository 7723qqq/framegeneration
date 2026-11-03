#pragma once

/**
 * @file fsr3_temporal_framegen.h
 * @brief FSR 3 temporal frame generator -- upscale + frame interpolation.
 *
 * Provides TemporalFrameGenerator, which combines temporal upscaling and
 * frame interpolation in a single class with Vulkan compute dispatch,
 * jitter offset generation, history management, and per-frame statistics.
 */

#include <cstdint>
#include <vulkan/vulkan.h>

namespace fsr3 {

struct TemporalFrameGenConfig {
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    float sharpness = 0.5f;
    bool enableFrameGeneration = true;
    bool enableAutoExposure = false;
    bool enableReactiveMask = false;
};

struct TemporalFrameGenStats {
    uint64_t totalFrames = 0;
    uint64_t generatedFrames = 0;
    float avgFrameTimeMs = 0.0f;
    float avgInterpolationTimeMs = 0.0f;
};

class TemporalFrameGenerator {
public:
    TemporalFrameGenerator() = default;
    ~TemporalFrameGenerator();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                    VkQueue queue, uint32_t queueFamilyIndex,
                    const TemporalFrameGenConfig& config);
    void shutdown();

    bool dispatchUpscale(VkCommandBuffer cmd,
                         VkImageView colorInput, VkImageView depthInput,
                         VkImageView motionVectors, VkImageView reactiveMask,
                         VkImageView outputImage,
                         float jitterX, float jitterY,
                         float frameTimeDelta, bool resetHistory);

    bool dispatchFrameGeneration(VkCommandBuffer cmd,
                                  VkImageView currentColor, VkImageView previousColor,
                                  VkImageView opticalFlow, VkImageView outputImage,
                                  float frameTimeDelta, bool resetHistory);

    void getJitterOffset(int frameId, float& jitterX, float& jitterY) const;
    void setSharpness(float sharpness);
    void resetHistory();
    void getStats(TemporalFrameGenStats& stats) const;

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    bool initialized_ = false;
    TemporalFrameGenConfig config_{};
    TemporalFrameGenStats stats_{};
    int frameId_ = 0;
};

} // namespace fsr3