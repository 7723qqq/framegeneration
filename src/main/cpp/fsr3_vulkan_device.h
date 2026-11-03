#ifndef FSR3_VULKAN_DEVICE_H
#define FSR3_VULKAN_DEVICE_H

#include <vulkan/vulkan.h>
#include <cstdint>

namespace fsr3 {

class VulkanDevice {
public:
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkQueue computeQueue = VK_NULL_HANDLE;

    static bool createImage(
        VulkanDevice* vulkanDevice,
        uint32_t width,
        uint32_t height,
        VkFormat format,
        VkImageUsageFlags usage,
        VkImage* outImage,
        VkDeviceMemory* outMemory,
        VkImageView* outView,
        uint32_t mipLevels = 1
    );

    static void destroyImage(
        VulkanDevice* vulkanDevice,
        VkImage* image,
        VkDeviceMemory* memory,
        VkImageView* view
    );

    static uint32_t findMemoryType(
        VkPhysicalDevice physicalDevice,
        uint32_t typeFilter,
        VkMemoryPropertyFlags properties
    );
private:
    VulkanDevice() = default;
};

}

#endif
