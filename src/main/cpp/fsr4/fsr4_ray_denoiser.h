#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

struct VulkanBackendImpl;

namespace fsr4 {
namespace vulkan {

struct RayDenoiserInput {
    VkImageView colorView = VK_NULL_HANDLE;
    VkImageView normalView = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkImageView motionVectorView = VK_NULL_HANDLE;
};

struct RayDenoiserOutput {
    VkImageView denoisedView = VK_NULL_HANDLE;
    VkImage denoisedImage = VK_NULL_HANDLE;
    VkDeviceMemory denoisedMemory = VK_NULL_HANDLE;
};

bool RayDenoiserInitialize(VulkanBackendImpl* backend,
                           class ShaderCompiler* shaderCompiler,
                           uint32_t renderWidth,
                           uint32_t renderHeight,
                           VkQueue graphicsQueue,
                           VkCommandPool commandPool);

void RayDenoiserShutdown();

bool RayDenoiserDenoise(RayDenoiserInput* input, RayDenoiserOutput* output);

void RayDenoiserSetTemporalStability(bool enabled);

void RayDenoiserSetGhostDetection(bool enabled);

void RayDenoiserSetVarianceClamping(bool enabled);

void RayDenoiserSetWeights(float temporalWeight, float ghostThreshold, float confidenceThreshold);

void RayDenoiserResetHistory();

}
}
