#include "fsr3_vulkan_device.h"
#include "fsr3_error_handling.h"

#include <cstdio>

namespace fsr3 {

uint32_t VulkanDevice::findMemoryType(
    VkPhysicalDevice physicalDevice,
    uint32_t typeFilter,
    VkMemoryPropertyFlags properties
) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && 
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    return 0;
}

bool VulkanDevice::createImage(
    VulkanDevice* vulkanDevice,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    VkImageUsageFlags usage,
    VkImage* outImage,
    VkDeviceMemory* outMemory,
    VkImageView* outView,
    uint32_t mipLevels
) {
    if (!vulkanDevice || !vulkanDevice->device || !vulkanDevice->physicalDevice) {
        return false;
    }

    VkDevice device = vulkanDevice->device;
    VkPhysicalDevice physicalDevice = vulkanDevice->physicalDevice;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = mipLevels;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateImage(device, &imageInfo, nullptr, outImage);
    if (result != VK_SUCCESS) {
        printf("[VulkanDevice] vkCreateImage failed: VkResult=%d\n", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, *outImage, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(
        physicalDevice,
        memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );

    result = vkAllocateMemory(device, &allocInfo, nullptr, outMemory);
    if (result != VK_SUCCESS) {
        printf("[VulkanDevice] vkAllocateMemory failed: VkResult=%d\n", result);
        vkDestroyImage(device, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindImageMemory(device, *outImage, *outMemory, 0);
    if (result != VK_SUCCESS) {
        printf("[VulkanDevice] vkBindImageMemory failed: VkResult=%d\n", result);
        vkFreeMemory(device, *outMemory, nullptr);
        vkDestroyImage(device, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        *outMemory = VK_NULL_HANDLE;
        return false;
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = *outImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device, &viewInfo, nullptr, outView);
    if (result != VK_SUCCESS) {
        printf("[VulkanDevice] : %d\n", result);
        vkFreeMemory(device, *outMemory, nullptr);
        vkDestroyImage(device, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        *outMemory = VK_NULL_HANDLE;
        return false;
    }

    return true;
}

void VulkanDevice::destroyImage(
    VulkanDevice* vulkanDevice,
    VkImage* image,
    VkDeviceMemory* memory,
    VkImageView* view
) {
    if (!vulkanDevice || !vulkanDevice->device) {
        return;
    }

    VkDevice device = vulkanDevice->device;

    if (view && *view != VK_NULL_HANDLE) {
        vkDestroyImageView(device, *view, nullptr);
        *view = VK_NULL_HANDLE;
    }

    if (image && *image != VK_NULL_HANDLE) {
        vkDestroyImage(device, *image, nullptr);
        *image = VK_NULL_HANDLE;
    }

    if (memory && *memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, *memory, nullptr);
        *memory = VK_NULL_HANDLE;
    }
}

}
