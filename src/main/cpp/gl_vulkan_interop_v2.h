#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>

namespace fsr3 {

struct VulkaninteropV2Config {
    bool enableRobustness;
    bool enableAlternativeValidation;
    uint32_t maxDescriptorSets;
    uint32_t descriptorPoolSize;
};

class GLVulkanInteropV2 {
public:
    GLVulkanInteropV2();
    ~GLVulkanInteropV2();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue graphicsQueue, uint32_t graphicsQueueFamily);
    void shutdown();

    bool importGLTexture(uint32_t glTexture, VkImage* outVkImage, VkDeviceMemory* outVkMemory);
    bool releaseGLTexture(uint32_t glTexture);

    bool createSharedImage(VkImage vkImage, uint32_t width, uint32_t height, VkFormat format, VkImageLayout initialLayout);

    VkImage getSharedImage() const { return sharedImage_; }
    VkImageView getSharedImageView() const { return sharedImageView_; }

private:
    VkDevice device_;
    VkPhysicalDevice physicalDevice_;
    VkQueue graphicsQueue_;
    uint32_t graphicsQueueFamily_;
    bool initialized_;

    VkImage sharedImage_;
    VkImageView sharedImageView_;
    VkDeviceMemory sharedMemory_;
};

}
