#pragma once

/**
 * @file texture_mapper_utils.h
 * @brief OpenGL/Vulkan texture mapping utilities
 * 
 * Extracts common texture mapping operations to reduce code duplication
 * between GL->VK and VK->GL texture import/export paths.
 */

#include <vulkan/vulkan.h>
#include <GL/gl.h>
#include <cstdint>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fsr3 {
namespace interop {

// GL texture parameter constants
constexpr GLint DEFAULT_TEXTURE_MIN_FILTER = GL_LINEAR;
constexpr GLint DEFAULT_TEXTURE_MAG_FILTER = GL_LINEAR;
constexpr GLint DEFAULT_TEXTURE_WRAP_S = GL_CLAMP_TO_EDGE;
constexpr GLint DEFAULT_TEXTURE_WRAP_T = GL_CLAMP_TO_EDGE;
constexpr GLuint DEFAULT_MIP_LEVELS = 1;
constexpr GLuint DEFAULT_ARRAY_LAYERS = 1;
constexpr GLuint DEFAULT_SAMPLE_COUNT = 1;

// Vulkan image defaults
constexpr VkImageUsageFlags DEFAULT_IMAGE_USAGE = 
    VK_IMAGE_USAGE_SAMPLED_BIT | 
    VK_IMAGE_USAGE_STORAGE_BIT | 
    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | 
    VK_IMAGE_USAGE_TRANSFER_DST_BIT |
    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

constexpr VkSampleCountFlagBits DEFAULT_SAMPLE_COUNT_VK = VK_SAMPLE_COUNT_1_BIT;
constexpr VkImageTiling DEFAULT_IMAGE_TILING = VK_IMAGE_TILING_OPTIMAL;
constexpr VkSharingMode DEFAULT_SHARING_MODE = VK_SHARING_MODE_EXCLUSIVE;

/**
 * @brief Apply standard texture parameters to a GL texture
 * @param target GL texture target (e.g., GL_TEXTURE_2D)
 * @param texture GL texture handle
 */
inline void applyDefaultTextureParameters(GLenum target, GLuint texture) {
    glBindTexture(target, texture);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, DEFAULT_TEXTURE_MIN_FILTER);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, DEFAULT_TEXTURE_MAG_FILTER);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, DEFAULT_TEXTURE_WRAP_S);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, DEFAULT_TEXTURE_WRAP_T);
    glBindTexture(target, 0);
}

/**
 * @brief Create Vulkan image create info for external memory export
 * Note: externalImageInfo must outlive the returned imageInfo (pNext chain).
 */
inline VkImageCreateInfo createExternalImageCreateInfo(
    VkFormat format,
    uint32_t width,
    uint32_t height,
    VkExternalMemoryImageCreateInfo& externalImageInfo,
    VkImageUsageFlags usage = DEFAULT_IMAGE_USAGE) {
    
    externalImageInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalImageInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = &externalImageInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = format;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = DEFAULT_MIP_LEVELS;
    imageInfo.mipLevels = DEFAULT_MIP_LEVELS;
    imageInfo.arrayLayers = DEFAULT_ARRAY_LAYERS;
    imageInfo.samples = DEFAULT_SAMPLE_COUNT_VK;
    imageInfo.tiling = DEFAULT_IMAGE_TILING;
    imageInfo.usage = usage;
    imageInfo.sharingMode = DEFAULT_SHARING_MODE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    
    return imageInfo;
}

/**
 * @brief Create Vulkan memory allocate info for export
 * Note: exportMemoryInfo must outlive the returned allocateInfo (pNext chain).
 */
inline VkMemoryAllocateInfo createExportMemoryAllocateInfo(
    VkDeviceSize allocationSize,
    uint32_t memoryTypeIndex,
    VkExportMemoryAllocateInfo& exportMemoryInfo) {
    
    exportMemoryInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportMemoryInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkMemoryAllocateInfo allocateInfo{};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.pNext = &exportMemoryInfo;
    allocateInfo.allocationSize = allocationSize;
    allocateInfo.memoryTypeIndex = memoryTypeIndex;
    
    return allocateInfo;
}

/**
 * @brief Vulkan format to GL format conversion helper
 */
inline GLenum vulkanFormatToGLFormat(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
            return 0x8058;  // GL_RGBA8
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return 0x881A;  // GL_RGBA16F
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return 0x8814;  // GL_RGBA32F
        case VK_FORMAT_R16G16_SFLOAT:
            return 0x822A;  // GL_RG16F
        default:
            return 0x8058;  // Default to GL_RGBA8
    }
}

/**
 * @brief GL format to Vulkan format conversion helper
 */
inline VkFormat glFormatToVulkanFormat(uint32_t glFormat) {
    switch (glFormat) {
        case 0x8058:  // GL_RGBA8
        case 0x8059:  // GL_RGB10_A2
            return VK_FORMAT_R8G8B8A8_UNORM;
        case 0x881A:  // GL_RGBA16F
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case 0x8814:  // GL_RGBA32F
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case 0x822A:  // GL_RG16F
            return VK_FORMAT_R16G16_SFLOAT;
        case 0x8229:  // GL_R8
            return VK_FORMAT_R8_UNORM;
        case 0x81A6:  // GL_DEPTH24_STENCIL8
            return VK_FORMAT_D24_UNORM_S8_UINT;
        case 0x8CAC:  // GL_DEPTH32F_STENCIL8
            return VK_FORMAT_D32_SFLOAT_S8_UINT;
        default:
            return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

}  // namespace interop
}  // namespace fsr3
