#ifndef FSR3_VULKAN_UTILS_H
#define FSR3_VULKAN_UTILS_H

#include <vulkan/vulkan.h>
#include <vector>
#include <cstdint>
#include <string>

namespace fsr3 {
namespace vulkan_utils {

VkFormat findSupportedFormat(VkPhysicalDevice physicalDevice, const std::vector<VkFormat>& candidates,
                              VkImageTiling tiling, VkFormatFeatureFlags features);

VkFormat findDepthFormat(VkPhysicalDevice physicalDevice);

bool hasStencilComponent(VkFormat format);

uint32_t findMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, 
                         VkMemoryPropertyFlags properties);

VkCommandBuffer beginSingleTimeCommands(VkDevice device, VkCommandPool commandPool);

void endSingleTimeCommands(VkDevice device, VkCommandPool commandPool, 
                            VkCommandBuffer commandBuffer, VkQueue queue);

void transitionImageLayout(VkCommandBuffer commandBuffer, VkImage image,
                            VkImageLayout oldLayout, VkImageLayout newLayout,
                            VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                            VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                            VkAccessFlags srcAccess = 0, VkAccessFlags dstAccess = 0);

VkResult transitionMultipleLayouts(VkCommandBuffer commandBuffer, 
                                    const std::vector<VkImage>& images,
                                    VkImageLayout oldLayout, VkImageLayout newLayout);

void copyBuffer(VkCommandBuffer commandBuffer, VkBuffer srcBuffer, VkBuffer dstBuffer,
                 VkDeviceSize size);

void copyBufferToImage(VkCommandBuffer commandBuffer, VkBuffer buffer, VkImage image,
                        uint32_t width, uint32_t height);

void copyImageToBuffer(VkCommandBuffer commandBuffer, VkImage image, VkBuffer buffer,
                        uint32_t width, uint32_t height);

VkImageView createImageView(VkDevice device, VkImage image, VkFormat format,
                             VkImageAspectFlags aspectFlags = VK_IMAGE_ASPECT_COLOR_BIT);

VkSampler createSampler(VkDevice device, VkFilter filter = VK_FILTER_LINEAR,
                         VkSamplerAddressMode addressMode = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                         float maxAnisotropy = 1.0f);

uint32_t getFormatSize(VkFormat format);

bool isDepthFormat(VkFormat format);

std::vector<uint32_t> LoadSPIRVFile(const std::string& filename);

// P1-01 Fix: Set the directory where LoadSPIRVFile searches for .spv files.
// Called from JNI (setShaderResourcePath) with the path where Java extracted shaders.
void SetShaderSearchPath(const std::string& path);

const char* VkResultToString(VkResult result);

const char* VkErrorCodeToString(VkResult error);

const char* VkImageLayoutToString(VkImageLayout layout);

}
}

#endif
