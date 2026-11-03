#pragma once

#ifdef _WIN32
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#endif

#include <vulkan/vulkan.h>
#include <string>
#include <vector>

/**
 * Vulkan backend factory for FSR
 * 
 * Purpose: Abstract Vulkan initialization for FSR
 * References:
 * - fsr_jni_impl.cpp (Line 1295-1469)
 * - fsr3_vulkan_jni.cpp (Line 167-)
 * - vulkan_context.cpp
 * 
 * Usage:
 */

namespace framegen {
namespace vulkan {

/**
 * Vulkan configuration
 */
struct VulkanConfig {
    const char* applicationName = "FSR3 Mod";
    uint32_t applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    bool enableValidationLayers = false;
    std::vector<const char*> requiredExtensions;
    void* nativeWindowHandle = nullptr;  // Windows HWND
};

/**
 * Initialization result
 */
struct InitResult {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkQueue computeQueue = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily = UINT32_MAX;
    uint32_t computeQueueFamily = UINT32_MAX;
    
    VkResult result = VK_SUCCESS;
    std::string errorMessage;
    
    /**
     * Check if initialization succeeded
     */
    bool IsSuccess() const {
        return result == VK_SUCCESS && 
               instance != VK_NULL_HANDLE &&
               physicalDevice != VK_NULL_HANDLE &&
               device != VK_NULL_HANDLE;
    }
};

/**
 * Vulkan 
 * 
 *  Vulkan 
 */
class VulkanBackendFactory {
public:
    /**
     *  Vulkan 
     * @param config Vulkan 
     * @return 
     */
    static InitResult Create(const VulkanConfig& config);
    
    /**
     *  Vulkan 
     * @param instance Vulkan 
     * @param device Vulkan 
     */
    static void Destroy(VkInstance instance, VkDevice device);
    
private:

    /**
     *  Vulkan 
     */
    static bool CreateInstance(const VulkanConfig& config, 
                               VkInstance* outInstance,
                               std::string* outError);
    
    /**
     * 
     */
    static bool SelectPhysicalDevice(VkInstance instance,
                                     const VulkanConfig& config,
                                     VkPhysicalDevice* outDevice,
                                     uint32_t* outGraphicsQueueFamily,
                                     uint32_t* outComputeQueueFamily,
                                     std::string* outError);
    
    /**
     * 
     */
    static bool CreateLogicalDevice(VkPhysicalDevice physicalDevice,
                                    const VulkanConfig& config,
                                    uint32_t graphicsQueueFamily,
                                    uint32_t computeQueueFamily,
                                    VkDevice* outDevice,
                                    VkQueue* outGraphicsQueue,
                                    VkQueue* outComputeQueue,
                                    std::string* outError);
};

} // namespace vulkan
} // namespace framegen
