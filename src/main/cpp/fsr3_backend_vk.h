#ifndef FSR3_BACKEND_VK_H
#define FSR3_BACKEND_VK_H

#include <vulkan/vulkan.h>
#include <FidelityFX/host/ffx_types.h>

namespace fsr3 {
namespace backend {

bool InitializeVulkanBackend(
    VkInstance instance,
    VkPhysicalDevice physicalDevice,
    VkDevice device,
    VkQueue graphicsQueue,
    uint32_t graphicsQueueFamilyIndex
);

void CleanupVulkanBackend();

FfxResource CreateResource(
    const char* name,
    VkImage image,
    VkImageView view,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    FfxResourceUsage usage
);

VkDevice GetVulkanDevice();

VkPhysicalDevice GetVulkanPhysicalDevice();

VkQueue GetGraphicsQueue();

}
}

#endif
