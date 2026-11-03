#include "FidelityFX/host/ffx_fsr3upscaler.h"
#include "FidelityFX/host/ffx_types.h"
#include <vulkan/vulkan.h>
#include <vector>
#include <cstdio>

#ifndef VK_FORMAT_D32_FLOAT
#define VK_FORMAT_D32_FLOAT static_cast<VkFormat>(45)
#endif

#ifndef VK_FORMAT_R16G16_SFLOAT
#define VK_FORMAT_R16G16_SFLOAT static_cast<VkFormat>(50)
#endif

#ifndef VK_FORMAT_R8G8B8A8_UNORM
#define VK_FORMAT_R8G8B8A8_UNORM static_cast<VkFormat>(43)
#endif

namespace fsr3 {
namespace resources {

struct SharedResourceDesc {
    uint32_t width;
    uint32_t height;
    VkFormat format;
    VkImageUsageFlags usage;
};

struct SharedResource {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    FfxResource ffxResource = {};
    SharedResourceDesc desc = {};
    bool initialized = false;

    bool Create(VkDevice device, VkPhysicalDevice physicalDevice) {
        if (initialized) return true;

        VkImageCreateInfo imageInfo = {};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent.width = desc.width;
        imageInfo.extent.height = desc.height;
        imageInfo.extent.depth = 1;
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.format = desc.format;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage = desc.usage;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkResult result = vkCreateImage(device, &imageInfo, nullptr, &image);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "Failed to create FSR3 shared image: %d\n", result);
            return false;
        }

        VkMemoryRequirements memRequirements;
        vkGetImageMemoryRequirements(device, image, &memRequirements);

        VkMemoryAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        VkPhysicalDeviceMemoryProperties memProperties;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);
        uint32_t memoryTypeIndex = 0;
        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
            if ((memRequirements.memoryTypeBits & (1 << i)) &&
                (memProperties.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
                memoryTypeIndex = i;
                break;
            }
        }
        allocInfo.memoryTypeIndex = memoryTypeIndex;
        result = vkAllocateMemory(device, &allocInfo, nullptr, &memory);
        if (result != VK_SUCCESS) {
            vkDestroyImage(device, image, nullptr);
            fprintf(stderr, "Failed to allocate FSR3 shared memory: %d\n", result);
            return false;
        }
        vkBindImageMemory(device, image, memory, 0);

        VkImageViewCreateInfo viewInfo = {};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = desc.format;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;
        result = vkCreateImageView(device, &viewInfo, nullptr, &view);
        if (result != VK_SUCCESS) {
            vkFreeMemory(device, memory, nullptr);
            vkDestroyImage(device, image, nullptr);
            fprintf(stderr, "Failed to create FSR3 shared image view: %d\n", result);
            return false;
        }

        ffxResource.resource = image;
        ffxResource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;

        VkFormat vkFormat = desc.format;
        if (vkFormat == VK_FORMAT_R8G8B8A8_UNORM || vkFormat == VK_FORMAT_B8G8R8A8_UNORM) {
            ffxResource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        } else if (vkFormat == VK_FORMAT_R8G8B8A8_SRGB || vkFormat == VK_FORMAT_B8G8R8A8_SRGB) {

            ffxResource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_SRGB;
        } else if (vkFormat == VK_FORMAT_R16G16_SFLOAT) {
            ffxResource.description.format = FFX_SURFACE_FORMAT_R16G16_FLOAT;
        } else if (vkFormat == VK_FORMAT_R16G16B16A16_SFLOAT) {
            ffxResource.description.format = FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        } else if (vkFormat == VK_FORMAT_R32_SFLOAT || vkFormat == VK_FORMAT_D32_SFLOAT) {
            ffxResource.description.format = FFX_SURFACE_FORMAT_R32_FLOAT;
        } else {
            ffxResource.description.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        }
        ffxResource.description.width = desc.width;
        ffxResource.description.height = desc.height;
        ffxResource.description.mipCount = 1;
        ffxResource.description.depth = 1;
        ffxResource.state = FFX_RESOURCE_STATE_COMMON;
        initialized = true;
        printf("[OK] FSR3 Shared Resource created: %dx%d, format=%d\n", desc.width, desc.height, desc.format);
        return true;
    }

    void Destroy(VkDevice device) {
        if (!initialized) return;
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, view, nullptr);
            view = VK_NULL_HANDLE;
        }
        if (memory != VK_NULL_HANDLE) {
            vkFreeMemory(device, memory, nullptr);
            memory = VK_NULL_HANDLE;
        }
        if (image != VK_NULL_HANDLE) {
            vkDestroyImage(device, image, nullptr);
            image = VK_NULL_HANDLE;
        }
        ffxResource = {};
        initialized = false;
        printf("[DEL] FSR3 Shared Resource destroyed\n");
    }
};

class SharedResourceManager {
public:

    bool Initialize(
        VkDevice device,
        VkPhysicalDevice physicalDevice,
        uint32_t renderWidth,
        uint32_t renderHeight
    ) {
        device_ = device;
        physicalDevice_ = physicalDevice;

        SharedResourceDesc dilatedDepthDesc = {};
        dilatedDepthDesc.width = renderWidth;
        dilatedDepthDesc.height = renderHeight;
        dilatedDepthDesc.format = VK_FORMAT_D32_FLOAT;
        dilatedDepthDesc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

        SharedResourceDesc dilatedMotionVectorsDesc = {};
        dilatedMotionVectorsDesc.width = renderWidth;
        dilatedMotionVectorsDesc.height = renderHeight;
        dilatedMotionVectorsDesc.format = VK_FORMAT_R16G16_SFLOAT;
        dilatedMotionVectorsDesc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

        SharedResourceDesc reconstructedDepthDesc = {};
        reconstructedDepthDesc.width = renderWidth;
        reconstructedDepthDesc.height = renderHeight;
        reconstructedDepthDesc.format = VK_FORMAT_D32_FLOAT;
        reconstructedDepthDesc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

        if (!dilatedDepth_.Create(device, physicalDevice)) {
            fprintf(stderr, "Failed to create dilated depth resource\n");
            return false;
        }
        if (!dilatedMotionVectors_.Create(device, physicalDevice)) {
            fprintf(stderr, "Failed to create dilated motion vectors resource\n");
            return false;
        }
        if (!reconstructedPrevNearestDepth_.Create(device, physicalDevice)) {
            fprintf(stderr, "Failed to create reconstructed prev nearest depth resource\n");
            return false;
        }
        printf("[OK] FSR3 Shared Resource Manager initialized\n");
        return true;
    }

    void Destroy() {
        dilatedDepth_.Destroy(device_);
        dilatedMotionVectors_.Destroy(device_);
        reconstructedPrevNearestDepth_.Destroy(device_);
        printf("[DEL] FSR3 Shared Resource Manager destroyed\n");
    }

    FfxResource GetDilatedDepth() const {
        return dilatedDepth_.ffxResource;
    }

    const SharedResource& GetDilatedDepthResource() const {
        return dilatedDepth_;
    }

    FfxResource GetDilatedMotionVectors() const {
        return dilatedMotionVectors_.ffxResource;
    }

    const SharedResource& GetDilatedMotionVectorsResource() const {
        return dilatedMotionVectors_;
    }

    FfxResource GetReconstructedPrevNearestDepth() const {
        return reconstructedPrevNearestDepth_.ffxResource;
    }

    const SharedResource& GetReconstructedPrevNearestDepthResource() const {
        return reconstructedPrevNearestDepth_;
    }

    bool IsInitialized() const {
        return dilatedDepth_.initialized && 
               dilatedMotionVectors_.initialized && 
               reconstructedPrevNearestDepth_.initialized;
    }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    SharedResource dilatedDepth_;
    SharedResource dilatedMotionVectors_;
    SharedResource reconstructedPrevNearestDepth_;
};

}
}
