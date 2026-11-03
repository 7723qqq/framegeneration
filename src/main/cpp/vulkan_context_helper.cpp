#include "vulkan_context.h"

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
    #define NOMINMAX
    #endif
    #include <windows.h>
#endif

namespace framegen {
namespace vulkan {

static VulkanContext* g_vulkanContext = nullptr;

const char* vkResultString(VkResult result) {
    switch (result) {
        case VK_SUCCESS: return "VK_SUCCESS";
        case VK_NOT_READY: return "VK_NOT_READY";
        case VK_TIMEOUT: return "VK_TIMEOUT";
        case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
        case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
        case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
        case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
        case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
        case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
        case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
        default: return "VK_UNKNOWN";
    }
}

std::string getDeviceName(VkPhysicalDevice device) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(device, &props);
    return std::string(props.deviceName);
}

VulkanContext* getVulkanContext() {
    return g_vulkanContext;
}

bool isVulkanInitialized() {
    return g_vulkanContext != nullptr && g_vulkanContext->IsInitialized();
}

VkInstance getVkInstance() {
    return g_vulkanContext ? g_vulkanContext->GetInstance() : VK_NULL_HANDLE;
}

VkPhysicalDevice getVkPhysicalDevice() {
    return g_vulkanContext ? g_vulkanContext->GetPhysicalDevice() : VK_NULL_HANDLE;
}

VkDevice getVkDevice() {
    return g_vulkanContext ? g_vulkanContext->GetDevice() : VK_NULL_HANDLE;
}

VkQueue getVkGraphicsQueue() {
    return g_vulkanContext ? g_vulkanContext->GetGraphicsQueue() : VK_NULL_HANDLE;
}

uint32_t getVkGraphicsQueueFamilyIndex() {
    return g_vulkanContext ? g_vulkanContext->GetGraphicsQueueFamily() : 0;
}

VkCommandPool getVkCommandPool() {
    return g_vulkanContext ? g_vulkanContext->GetCommandPool() : VK_NULL_HANDLE;
}

bool initializeVulkanBackend(bool enableDebug) {
    if (g_vulkanContext == nullptr) {
        g_vulkanContext = new VulkanContext();
    }

    VulkanInitConfig config;
    config.enableValidation = enableDebug;
    config.enableDebugUtils = enableDebug;
    return g_vulkanContext->Initialize(config);
}

void cleanupVulkanBackend() {
    if (g_vulkanContext != nullptr) {
        g_vulkanContext->Cleanup();
        delete g_vulkanContext;
        g_vulkanContext = nullptr;
    }
}

}
}
