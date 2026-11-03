// Prevent Windows macros interference
#ifdef _WIN32
#ifndef NOMINMAX

#endif
#ifdef constants
#undef constants
#endif
#endif

#include "fsr3_texture_sharing.h"
#include "fsr3_error_handling.h"
#include "fsr3_resource_manager.h"

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#ifdef _WIN32
#include <GL/gl.h>
#include <GL/glu.h>
#else
#include <GL/gl.h>
#include <GL/glx.h>
#include "platform_compat.h"
#endif

#ifndef VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPENGL_TEXTURE_BIT_KHR
#define VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPENGL_TEXTURE_BIT_KHR 0x00000002
#endif

namespace fsr3 {

TextureSharing& TextureSharing::getInstance() {
    static TextureSharing instance;
    return instance;
}

void TextureSharing::initialize(VkDevice device, VkPhysicalDevice physicalDevice) {
    device_ = device;
    physicalDevice_ = physicalDevice;
    initialized_ = true;
}

VkImage TextureSharing::importGLTexture(uint32_t glTextureId, uint32_t width, uint32_t height, VkFormat format) {
    if (!initialized_) return VK_NULL_HANDLE;
    if (device_ == VK_NULL_HANDLE) return VK_NULL_HANDLE;

    VkExternalMemoryImageCreateInfo externalInfo{};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPENGL_TEXTURE_BIT_KHR;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = format;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.pNext = &externalInfo;

    VkImage image;
    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("Failed to create Vulkan image from GL texture: %s", vkResultToString(result));
        return VK_NULL_HANDLE;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device_, image, &memReqs);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

    uint32_t memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((memReqs.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        FSR3_LOG_ERROR("Failed to find suitable memory type for imported GL texture");
        vkDestroyImage(device_, image, nullptr);
        return VK_NULL_HANDLE;
    }

    VkExportMemoryAllocateInfoKHR exportAllocInfo{};
    exportAllocInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO_KHR;
    exportAllocInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPENGL_TEXTURE_BIT_KHR;

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.pNext = &exportAllocInfo;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory memory;
    result = vkAllocateMemory(device_, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("Failed to allocate memory for imported GL texture: %s", vkResultToString(result));
        vkDestroyImage(device_, image, nullptr);
        return VK_NULL_HANDLE;
    }

    result = vkBindImageMemory(device_, image, memory, 0);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("Failed to bind memory for imported GL texture: %s", vkResultToString(result));
        vkFreeMemory(device_, memory, nullptr);
        vkDestroyImage(device_, image, nullptr);
        return VK_NULL_HANDLE;
    }

    FSR3_LOG_DEBUG("Imported GL texture %d as Vulkan image with bound memory", glTextureId);

    importedMemories_[image] = memory;

    return image;
}

void TextureSharing::copyGLTextureToVulkan(uint32_t glTextureId, VkImage vkImage, 
                                            uint32_t width, uint32_t height) {
    glBindTexture(GL_TEXTURE_2D, glTextureId);

    size_t widthSize = static_cast<size_t>(width);
    size_t heightSize = static_cast<size_t>(height);
    if (widthSize > 0 && heightSize > SIZE_MAX / widthSize) {
        FSR3_LOG_ERROR("copyGLTextureToVulkan: width*height overflow");
        glBindTexture(GL_TEXTURE_2D, 0);
        return;
    }
    size_t pixelCount = widthSize * heightSize;
    if (pixelCount > SIZE_MAX / 4) {
        FSR3_LOG_ERROR("copyGLTextureToVulkan: pixelCount*4 overflow");
        glBindTexture(GL_TEXTURE_2D, 0);
        return;
    }
    std::vector<uint8_t> data(pixelCount * 4);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());

    auto& resourceMgr = FSR3ResourceManager::getInstance();

    VulkanImage tempImage = resourceMgr.createImage(VK_FORMAT_R8G8B8A8_UNORM, width, height,
                                                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    resourceMgr.uploadData(tempImage, data.data(), data.size());

    resourceMgr.executeOneTimeCommands([&](VkCommandBuffer cmd) {
        VkImageCopy copyRegion{};
        copyRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copyRegion.srcSubresource.layerCount = 1;
        copyRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copyRegion.dstSubresource.layerCount = 1;
        copyRegion.extent.width = width;
        copyRegion.extent.height = height;
        copyRegion.extent.depth = 1;

        vkCmdCopyImage(cmd, tempImage.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copyRegion);
    });

    resourceMgr.destroyImage(tempImage);

    glBindTexture(GL_TEXTURE_2D, 0);
}

void TextureSharing::copyVulkanToGLTexture(VkImage vkImage, uint32_t glTextureId,
                                            uint32_t width, uint32_t height) {
    auto& resourceMgr = FSR3ResourceManager::getInstance();

    VulkanImage tempImage = resourceMgr.createImage(VK_FORMAT_R8G8B8A8_UNORM, width, height,
                                                      VK_IMAGE_USAGE_TRANSFER_DST_BIT);

    resourceMgr.executeOneTimeCommands([&](VkCommandBuffer cmd) {
        VkImageCopy copyRegion{};
        copyRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copyRegion.srcSubresource.layerCount = 1;
        copyRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copyRegion.dstSubresource.layerCount = 1;
        copyRegion.extent.width = width;
        copyRegion.extent.height = height;
        copyRegion.extent.depth = 1;

        vkCmdCopyImage(cmd, vkImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       tempImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copyRegion);
    });

    std::vector<uint8_t> data = resourceMgr.readImage(tempImage);

    glBindTexture(GL_TEXTURE_2D, glTextureId);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    glBindTexture(GL_TEXTURE_2D, 0);

    resourceMgr.destroyImage(tempImage);
}

void TextureSharing::shutdown() {
    if (device_ != VK_NULL_HANDLE) {
        for (auto& pair : importedMemories_) {
            if (pair.second != VK_NULL_HANDLE) {
                vkFreeMemory(device_, pair.second, nullptr);
            }
        }
        importedMemories_.clear();
    }
    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    initialized_ = false;
}

}
