#ifndef FSR3_TEXTURE_SHARING_H
#define FSR3_TEXTURE_SHARING_H

#include <vulkan/vulkan.h>
#include <cstdint>
#include <unordered_map>

namespace fsr3 {

class TextureSharing {
public:

    static TextureSharing& getInstance();

    void initialize(VkDevice device, VkPhysicalDevice physicalDevice);

    VkImage importGLTexture(uint32_t glTextureId, uint32_t width, uint32_t height, VkFormat format);

    void copyGLTextureToVulkan(uint32_t glTextureId, VkImage vkImage, 
                                uint32_t width, uint32_t height);

    void copyVulkanToGLTexture(VkImage vkImage, uint32_t glTextureId,
                                uint32_t width, uint32_t height);

    bool isInitialized() const { return initialized_; }

    void shutdown();

private:
    TextureSharing() = default;
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    bool initialized_ = false;
    std::unordered_map<VkImage, VkDeviceMemory> importedMemories_;
};

}

#endif
