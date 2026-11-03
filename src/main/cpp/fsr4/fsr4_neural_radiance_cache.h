#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

struct VulkanBackendImpl;

namespace fsr4 {
namespace vulkan {

struct RadianceCacheInput {
    uint32_t width = 0;
    uint32_t height = 0;

    VkImageView rayHitView = VK_NULL_HANDLE;
    VkImageView sampleCountView = VK_NULL_HANDLE;
    VkImageView worldPositionView = VK_NULL_HANDLE;
    VkImageView normalView = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
};

struct RadianceCacheOutput {
    VkImage radianceImage = VK_NULL_HANDLE;
    VkImageView radianceView = VK_NULL_HANDLE;
    VkDeviceMemory radianceMemory = VK_NULL_HANDLE;
};

bool RadianceCacheInitialize(VulkanBackendImpl* backend,
                             class ShaderCompiler* shaderCompiler,
                             uint32_t renderWidth,
                             uint32_t renderHeight,
                             VkQueue graphicsQueue,
                             VkCommandPool commandPool);

void RadianceCacheShutdown();

bool RadianceCacheUpdate(RadianceCacheInput* input);

bool RadianceCacheSample(RadianceCacheInput* input, RadianceCacheOutput* output);

void RadianceCacheSetTemporalStability(bool enabled);

void RadianceCacheSetSpatialSmoothing(bool enabled);

void RadianceCacheSetProbeCompression(bool enabled);

void RadianceCacheSetWeights(float historyWeight, float updateThreshold);

void RadianceCacheReset();

float RadianceCacheGetAverageUpdateCost();

uint32_t RadianceCacheGetSamplesPerFrame();

}
}
