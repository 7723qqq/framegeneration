#ifndef FSR3_VULKAN_BASE_H
#define FSR3_VULKAN_BASE_H

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <vector>
#include <string>
#include <memory>
#include <mutex>
#include <functional>

namespace fsr3 {

struct VulkanBaseConfig {
    const char* applicationName = "FSR3 Mod";
    uint32_t applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    uint32_t apiVersion = VK_API_VERSION_1_3;
    bool enableValidation = false;
    bool preferDiscreteGPU = true;
};

struct VulkanBaseContext {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkQueue computeQueue = VK_NULL_HANDLE;
    VkQueue transferQueue = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandPool computeCommandPool = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily = UINT32_MAX;
    uint32_t computeQueueFamily = UINT32_MAX;
    uint32_t transferQueueFamily = UINT32_MAX;
    VkPhysicalDeviceProperties deviceProperties{};
    VkPhysicalDeviceFeatures deviceFeatures{};
    VkPhysicalDeviceMemoryProperties memoryProperties{};

    bool isValid() const {
        return instance != VK_NULL_HANDLE && 
               device != VK_NULL_HANDLE && 
               graphicsQueue != VK_NULL_HANDLE;
    }
};

class VulkanBase {
public:

    static VulkanBase& getInstance();

    bool initialize(const VulkanBaseConfig& config = VulkanBaseConfig{});

    void shutdown();

    const VulkanBaseContext& getContext() const { return context_; }

    VkDevice getDevice() const { return context_.device; }

    VkPhysicalDevice getPhysicalDevice() const { return context_.physicalDevice; }

    VkInstance getVkInstance() const { return context_.instance; }

    VkQueue getGraphicsQueue() const { return context_.graphicsQueue; }

    uint32_t getGraphicsQueueFamily() const { return context_.graphicsQueueFamily; }

    VkCommandPool getCommandPool() const { return context_.commandPool; }

    VkCommandBuffer allocateCommandBuffer(VkCommandPool pool = VK_NULL_HANDLE);

    void freeCommandBuffer(VkCommandBuffer cmd, VkCommandPool pool = VK_NULL_HANDLE);

    void executeOneTimeCommands(std::function<void(VkCommandBuffer)> func,
                                 VkQueue queue = VK_NULL_HANDLE);

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);

    void waitIdle();

    bool isInitialized() const { return initialized_; }

private:
    VulkanBase() = default;
    ~VulkanBase();
    VulkanBase(const VulkanBase&) = delete;
    VulkanBase& operator=(const VulkanBase&) = delete;

    bool createInstance(const VulkanBaseConfig& config);

    bool selectPhysicalDevice(const VulkanBaseConfig& config);

    bool createDevice(const VulkanBaseConfig& config);

    bool createCommandPools();
    VulkanBaseContext context_;
    bool initialized_ = false;
    std::mutex mutex_;
};

}

#endif
