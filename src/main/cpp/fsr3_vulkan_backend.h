#ifndef FSR3_VULKAN_BACKEND_H
#define FSR3_VULKAN_BACKEND_H

#include <vulkan/vulkan.h>
#include <stdint.h>
#include <memory>

namespace framegen {
namespace vulkan {
    class VulkanContext;
}
}

namespace fsr3 {
namespace vulkan {

struct VulkanBackendImpl;
struct FSR3Resources;

struct VulkanBackend {
    void* impl;
};

struct FSR3Resources {
    VkImage colorImage = VK_NULL_HANDLE;
    VkDeviceMemory colorMemory = VK_NULL_HANDLE;
    VkImageView colorView = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkDevice device = VK_NULL_HANDLE;
    bool isValid = false;

    FSR3Resources() = default;
    FSR3Resources(const FSR3Resources&) = delete;
    FSR3Resources& operator=(const FSR3Resources&) = delete;

    FSR3Resources(FSR3Resources&& other) noexcept
        : colorImage(other.colorImage),
          colorMemory(other.colorMemory),
          colorView(other.colorView),
          width(other.width),
          height(other.height),
          format(other.format),
          device(other.device),
          isValid(other.isValid) {
        other.colorImage = VK_NULL_HANDLE;
        other.colorMemory = VK_NULL_HANDLE;
        other.colorView = VK_NULL_HANDLE;
        other.device = VK_NULL_HANDLE;
        other.isValid = false;
    }

    FSR3Resources& operator=(FSR3Resources&& other) noexcept {
        if (this != &other) {
            cleanup();
            colorImage = other.colorImage;
            colorMemory = other.colorMemory;
            colorView = other.colorView;
            width = other.width;
            height = other.height;
            format = other.format;
            device = other.device;
            isValid = other.isValid;
            other.colorImage = VK_NULL_HANDLE;
            other.colorMemory = VK_NULL_HANDLE;
            other.colorView = VK_NULL_HANDLE;
            other.device = VK_NULL_HANDLE;
            other.isValid = false;
        }
        return *this;
    }

    ~FSR3Resources() {
        cleanup();
    }

    void markValid(VkDevice dev) {
        device = dev;
        isValid = true;
    }

private:
    void cleanup() {
        if (!isValid || device == VK_NULL_HANDLE) {
            return;
        }
        if (colorView != VK_NULL_HANDLE) {
            vkDestroyImageView(device, colorView, nullptr);
            colorView = VK_NULL_HANDLE;
        }
        if (colorImage != VK_NULL_HANDLE) {
            vkDestroyImage(device, colorImage, nullptr);
            colorImage = VK_NULL_HANDLE;
        }
        if (colorMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device, colorMemory, nullptr);
            colorMemory = VK_NULL_HANDLE;
        }
        isValid = false;
        device = VK_NULL_HANDLE;
    }
};

using FSR3ResourcesPtr = std::unique_ptr<FSR3Resources>;

VulkanBackend* createBackend(framegen::vulkan::VulkanContext* vkContext);
void destroyBackend(VulkanBackend* backend);

FSR3ResourcesPtr createResources(
    VulkanBackend* backend,
    uint32_t width,
    uint32_t height,
    VkFormat format
);
// Note: destroyResources() kept for API compatibility, but prefer RAII (unique_ptr)
void destroyResources(VulkanBackend* backend, FSR3Resources* resources);

VkCommandBuffer beginCommandBuffer(VulkanBackend* backend);
void endAndSubmitCommandBuffer(VulkanBackend* backend, VkCommandBuffer commandBuffer);

uint32_t findMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties);

}
}

#endif
