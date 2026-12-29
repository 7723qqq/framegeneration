#pragma once

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifdef _WIN32
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#endif
#include <vulkan/vulkan.h>

#ifdef FSR3_USE_OPENGL
#include <GL/gl.h>
#endif

#include <cstdint>
#include <vector>
#include <string>
#include <memory>
#include <mutex>

#include "fsr3_constants.h"
#include "vulkan_swapchain.h"
#include "vulkan_errors.h"

namespace framegen {
namespace vulkan {

class VulkanResourceManager;
class VulkanRenderPass;

uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties);

struct VulkanInitConfig {
    bool enableValidation = true;
    bool enableDebugUtils = true;
    bool preferDiscreteGPU = true;
    uint32_t renderWidth = fsr3::constants::DEFAULT_RENDER_WIDTH;
    uint32_t renderHeight = fsr3::constants::DEFAULT_RENDER_HEIGHT;
    uint32_t displayWidth = fsr3::constants::DEFAULT_DISPLAY_WIDTH;
    uint32_t displayHeight = fsr3::constants::DEFAULT_DISPLAY_HEIGHT;
    void* nativeWindowHandle = nullptr;
#ifdef _WIN32
    HDC deviceContext = nullptr;
    HGLRC glContext = nullptr;
#else
    void* deviceContext = nullptr;
    void* glContext = nullptr;
#endif
};

struct QueueFamilyIndices {
    int graphicsFamily = -1;
    int computeFamily = -1;
    int transferFamily = -1;
    bool isComplete() const {
        return graphicsFamily >= 0;
    }
};

class VulkanContext {
public:
    VulkanContext();
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    VulkanContext(VulkanContext&&) noexcept;
    VulkanContext& operator=(VulkanContext&&) noexcept;

    bool Initialize(const VulkanInitConfig& config);

    void Cleanup();

    bool IsInitialized() const { return initialized_; }

    bool SupportsGLInterop() const { return glInteropSupported_; }

    VkInstance GetInstance() const { return instance_; }
    VkPhysicalDevice GetPhysicalDevice() const { return physicalDevice_; }
    VkDevice GetDevice() const { return device_; }
    VkQueue GetGraphicsQueue() const { return graphicsQueue_; }
    VkQueue GetComputeQueue() const { return computeQueue_; }
    VkQueue GetTransferQueue() const { return transferQueue_; }
    VkCommandPool GetCommandPool() const { return commandPool_; }
    VkPhysicalDeviceProperties GetDeviceProperties() const { return deviceProperties_; }
    uint32_t GetGraphicsQueueFamily() const { return queueFamilyIndices_.graphicsFamily; }
    uint32_t GetComputeQueueFamily() const { return queueFamilyIndices_.computeFamily; }
    uint32_t GetTransferQueueFamily() const { return queueFamilyIndices_.transferFamily; }

    uint32_t GetRenderWidth() const { return initConfig_.renderWidth; }
    uint32_t GetRenderHeight() const { return initConfig_.renderHeight; }
    uint32_t GetDisplayWidth() const { return initConfig_.displayWidth; }
    uint32_t GetDisplayHeight() const { return initConfig_.displayHeight; }

    VkCommandBuffer CreateCommandBuffer(VkCommandBufferLevel level = VK_COMMAND_BUFFER_LEVEL_PRIMARY);

    void SubmitCommandBuffer(VkCommandBuffer cmdBuffer, VkFence fence = VK_NULL_HANDLE);

    void WaitIdle();

    uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);

    VkFormatProperties GetFormatProperties(VkFormat format);

    bool IsFormatSupported(VkFormat format, VkImageTiling tiling, VkFormatFeatureFlags features);

    const std::string& GetLastError() const { return lastError_; }

    VulkanResourceManager* GetResourceManager() const { return resourceManager_.get(); }

private:

    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    VkQueue computeQueue_ = VK_NULL_HANDLE;
    VkQueue transferQueue_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;

    VkDebugUtilsMessengerEXT debugMessenger_ = VK_NULL_HANDLE;

    VkPhysicalDeviceProperties deviceProperties_;
    VkPhysicalDeviceFeatures deviceFeatures_;
    VkPhysicalDeviceMemoryProperties memoryProperties_;

    QueueFamilyIndices queueFamilyIndices_;

    bool initialized_ = false;
    bool glInteropSupported_ = false;
    std::string lastError_;
    VulkanInitConfig initConfig_;

    std::unique_ptr<VulkanResourceManager> resourceManager_;

    mutable std::mutex mutex_;

    bool CreateInstance(const VulkanInitConfig& config);
    bool SetupDebugMessenger();
    bool SelectPhysicalDevice(const VulkanInitConfig& config);
    bool CreateLogicalDevice();
    bool CreateCommandPool();
    bool CheckGLInteropSupport();

    std::vector<const char*> GetRequiredExtensions();
    std::vector<const char*> GetRequiredValidationLayers();
    bool CheckValidationLayerSupport();
    QueueFamilyIndices FindQueueFamilies(VkPhysicalDevice device);
    bool IsDeviceSuitable(VkPhysicalDevice device, const VulkanInitConfig& config);
    bool CheckDeviceExtensionSupport(VkPhysicalDevice device);

    static VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(
        VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
        VkDebugUtilsMessageTypeFlagsEXT messageType,
        const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
        void* pUserData);
};

// ---------------------------------------------------------------------------
// Process-wide Vulkan context accessors.
//
// Implemented in vulkan_context_helper.cpp. The context is a lazily created
// singleton; initializeVulkanBackend() creates instance + physical device +
// logical device + command pool, cleanupVulkanBackend() tears them down.
// ---------------------------------------------------------------------------
bool initializeVulkanBackend(bool enableDebug);
void cleanupVulkanBackend();

VulkanContext* getVulkanContext();
bool isVulkanInitialized();

VkInstance getVkInstance();
VkPhysicalDevice getVkPhysicalDevice();
VkDevice getVkDevice();
VkQueue getVkGraphicsQueue();
uint32_t getVkGraphicsQueueFamilyIndex();
VkCommandPool getVkCommandPool();

std::string getDeviceName(VkPhysicalDevice device);
const char* vkResultString(VkResult result);

// Deprecated: Use VK_CHECK_RETURN(call) from vulkan_errors.h instead of VK_CHECK(result, msg).
// The two-parameter VK_CHECK is replaced by VK_CHECK_RETURN which uses unified logging.
// For void-returning checks, use VK_CHECK_LOG(call) instead of VK_CHECK_VOID.
//
// Migration guide:
//   Old: VK_CHECK(vkCreateInstance(&info, nullptr, &instance_), "vkCreateInstance");
//   New: VK_CHECK_RETURN(vkCreateInstance(&info, nullptr, &instance_));
//
//   Old: VK_CHECK_VOID(vkQueueSubmit(queue, 1, &submitInfo, fence));
//   New: VK_CHECK_LOG(vkQueueSubmit(queue, 1, &submitInfo, fence));

}
}
