/**
 * @file fsr3_vulkan_foundation.h
 * @brief FSR3 Vulkan foundation module declarations
 */
#pragma once

#include <vulkan/vulkan.h>
#include <string>

namespace fsr3 {

struct FoundationConfig {
    std::string applicationName = "FSR3";
    uint32_t applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    uint32_t apiVersion = VK_API_VERSION_1_2;
    bool preferDiscreteGPU = true;
};

class VulkanFoundation {
public:
    static VulkanFoundation& getInstance();

    bool initialize(const FoundationConfig& config);
    void shutdown();

    VkInstance getDeviceInstance() const { return instance_; }
    VkPhysicalDevice getPhysicalDevice() const { return physicalDevice_; }
    VkDevice getDevice() const { return device_; }
    VkQueue getGraphicsQueue() const { return graphicsQueue_; }
    uint32_t getGraphicsQueueFamily() const { return graphicsQueueFamily_; }
    VkCommandPool getCommandPool() const { return commandPool_; }
    bool isInitialized() const { return initialized_; }

private:
    VulkanFoundation() = default;
    ~VulkanFoundation() = default;
    VulkanFoundation(const VulkanFoundation&) = delete;
    VulkanFoundation& operator=(const VulkanFoundation&) = delete;

    bool createInstance(const FoundationConfig& config);
    bool selectPhysicalDevice(const FoundationConfig& config);
    bool createDevice(const FoundationConfig& config);
    bool createCommandPool();

    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily_ = 0;
    bool initialized_ = false;
};

}

#ifdef __cplusplus
extern "C" {
#endif

void fsr3_vulkan_foundation_init(void);
void fsr3_vulkan_foundation_shutdown(void);

#ifdef __cplusplus
}
#endif
