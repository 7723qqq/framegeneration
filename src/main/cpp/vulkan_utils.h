#pragma once

#include <vulkan/vulkan.h>
#include "vulkan_context.h"
#include <vector>
#include <string>

namespace framegen {
namespace vulkan {

struct DeviceSelectionConfig {
    bool preferDiscreteGPU = true;
    bool requireGraphicsQueue = true;
    bool requireComputeQueue = false;
    bool requireTransferQueue = false;
    const char* appName = "FSR3";
    uint32_t apiVersion = VK_API_VERSION_1_2;
};

struct DeviceSelectionResult {
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties deviceProperties{};
    uint32_t graphicsQueueFamily = UINT32_MAX;
    uint32_t computeQueueFamily = UINT32_MAX;
    uint32_t transferQueueFamily = UINT32_MAX;
    bool success = false;
    std::string errorMessage;
};

inline DeviceSelectionResult SelectPhysicalDevice(
    VkInstance instance,
    const DeviceSelectionConfig& config = DeviceSelectionConfig{}) {
    DeviceSelectionResult result{};

    uint32_t deviceCount = 0;
    VkResult vkResult = vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
    if (vkResult != VK_SUCCESS || deviceCount == 0) {
        result.errorMessage = "No Vulkan physical devices found";
        return result;
    }
    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkResult = vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());
    if (vkResult != VK_SUCCESS) {
        result.errorMessage = "Failed to enumerate Vulkan physical devices";
        return result;
    }

    auto findQueueFamilies = [](VkPhysicalDevice device, uint32_t& graphicsFamily, 
                                uint32_t& computeFamily, uint32_t& transferFamily) {
        graphicsFamily = UINT32_MAX;
        computeFamily = UINT32_MAX;
        transferFamily = UINT32_MAX;
        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);
        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());
        for (uint32_t i = 0; i < queueFamilyCount; i++) {
            if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                if (graphicsFamily == UINT32_MAX) {
                    graphicsFamily = i;
                }
            }
            if (queueFamilies[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
                if (computeFamily == UINT32_MAX || !(queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                    computeFamily = i;
                }
            }
            if (queueFamilies[i].queueFlags & VK_QUEUE_TRANSFER_BIT) {
                if (transferFamily == UINT32_MAX || 
                    (!(queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && 
                     !(queueFamilies[i].queueFlags & VK_QUEUE_COMPUTE_BIT))) {
                    transferFamily = i;
                }
            }
        }
    };

    VkPhysicalDevice selectedDevice = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties selectedProps{};
    uint32_t selectedGraphicsFamily = UINT32_MAX;
    uint32_t selectedComputeFamily = UINT32_MAX;
    uint32_t selectedTransferFamily = UINT32_MAX;
    for (const auto& device : devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);
        uint32_t graphicsFamily = UINT32_MAX;
        uint32_t computeFamily = UINT32_MAX;
        uint32_t transferFamily = UINT32_MAX;
        findQueueFamilies(device, graphicsFamily, computeFamily, transferFamily);

        if (config.requireGraphicsQueue && graphicsFamily == UINT32_MAX) {
            continue;
        }
        if (config.requireComputeQueue && computeFamily == UINT32_MAX) {
            continue;
        }
        if (config.requireTransferQueue && transferFamily == UINT32_MAX) {
            continue;
        }

        if (config.preferDiscreteGPU) {
            if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                selectedDevice = device;
                selectedProps = props;
                selectedGraphicsFamily = graphicsFamily;
                selectedComputeFamily = computeFamily;
                selectedTransferFamily = transferFamily;
                break;
            }
        }
        if (selectedDevice == VK_NULL_HANDLE) {
            selectedDevice = device;
            selectedProps = props;
            selectedGraphicsFamily = graphicsFamily;
            selectedComputeFamily = computeFamily;
            selectedTransferFamily = transferFamily;
        }
    }
    if (selectedDevice == VK_NULL_HANDLE) {
        result.errorMessage = "No suitable Vulkan physical device found matching requirements";
        return result;
    }
    result.physicalDevice = selectedDevice;
    result.deviceProperties = selectedProps;
    result.graphicsQueueFamily = selectedGraphicsFamily;
    result.computeQueueFamily = selectedComputeFamily;
    result.transferQueueFamily = selectedTransferFamily;
    result.success = true;
    return result;
}

// FindMemoryType is declared in vulkan_context.h

static inline uint32_t FindMemoryTypeWithFallback(
    VkPhysicalDevice physicalDevice,
    uint32_t typeFilter,
    VkMemoryPropertyFlags requiredProperties,
    VkMemoryPropertyFlags fallbackProperties) {
    if (physicalDevice == VK_NULL_HANDLE) {
        return UINT32_MAX;
    }

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & requiredProperties) == requiredProperties) {
            return i;
        }
    }

    if (fallbackProperties != 0) {
        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
            if ((typeFilter & (1 << i)) &&
                (memProperties.memoryTypes[i].propertyFlags & fallbackProperties) == fallbackProperties) {
                return i;
            }
        }
    }

    return UINT32_MAX;
}

inline bool IsMemoryTypeAvailable(
    VkPhysicalDevice physicalDevice,
    uint32_t typeFilter,
    VkMemoryPropertyFlags properties) {
    return FindMemoryType(physicalDevice, typeFilter, properties) != UINT32_MAX;
}

inline VkMemoryPropertyFlags GetMemoryTypeProperties(
    VkPhysicalDevice physicalDevice,
    uint32_t memoryTypeIndex) {
    if (physicalDevice == VK_NULL_HANDLE) {
        return static_cast<VkMemoryPropertyFlags>(0);
    }

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    if (memoryTypeIndex >= memProperties.memoryTypeCount) {
        return static_cast<VkMemoryPropertyFlags>(0);
    }

    return memProperties.memoryTypes[memoryTypeIndex].propertyFlags;
}

struct InstanceCreateConfig {
    const char* appName = "FSR3";
    uint32_t appVersion = VK_MAKE_VERSION(1, 0, 0);
    const char* engineName = "FSR3 Engine";
    uint32_t engineVersion = VK_MAKE_VERSION(1, 0, 0);
    uint32_t apiVersion = VK_API_VERSION_1_2;
    bool enableValidation = false;
    const char** validationLayers = nullptr;
    uint32_t validationLayerCount = 0;
    const char** extensions = nullptr;
    uint32_t extensionCount = 0;
};

inline bool CreateVulkanInstance(
    const InstanceCreateConfig& config,
    VkInstance& outInstance,
    std::string& outError) {
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = config.appName;
    appInfo.applicationVersion = config.appVersion;
    appInfo.pEngineName = config.engineName;
    appInfo.engineVersion = config.engineVersion;
    appInfo.apiVersion = config.apiVersion;
    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    if (config.extensionCount > 0 && config.extensions != nullptr) {
        createInfo.enabledExtensionCount = config.extensionCount;
        createInfo.ppEnabledExtensionNames = config.extensions;
    }
    if (config.enableValidation && config.validationLayerCount > 0 && config.validationLayers != nullptr) {
        createInfo.enabledLayerCount = config.validationLayerCount;
        createInfo.ppEnabledLayerNames = config.validationLayers;
    }
    VkResult result = vkCreateInstance(&createInfo, nullptr, &outInstance);
    if (result != VK_SUCCESS) {
        outError = "Failed to create Vulkan instance";
        return false;
    }
    return true;
}

// Helper function to convert VkFormat to string
inline const char* VkFormatToString(VkFormat format) {
    switch (format) {
        case VK_FORMAT_UNDEFINED: return "UNDEFINED";
        case VK_FORMAT_R4G4_UNORM_PACK8: return "R4G4_UNORM_PACK8";
        case VK_FORMAT_R4G4B4A4_UNORM_PACK16: return "R4G4B4A4_UNORM_PACK16";
        case VK_FORMAT_B4G4R4A4_UNORM_PACK16: return "B4G4R4A4_UNORM_PACK16";
        case VK_FORMAT_R5G6B5_UNORM_PACK16: return "R5G6B5_UNORM_PACK16";
        case VK_FORMAT_B5G6R5_UNORM_PACK16: return "B5G6R5_UNORM_PACK16";
        case VK_FORMAT_R5G5B5A1_UNORM_PACK16: return "R5G5B5A1_UNORM_PACK16";
        case VK_FORMAT_A1R5G5B5_UNORM_PACK16: return "A1R5G5B5_UNORM_PACK16";
        case VK_FORMAT_R8_UNORM: return "R8_UNORM";
        case VK_FORMAT_R8_SNORM: return "R8_SNORM";
        case VK_FORMAT_R8_USCALED: return "R8_USCALED";
        case VK_FORMAT_R8_SSCALED: return "R8_SSCALED";
        case VK_FORMAT_R8_UINT: return "R8_UINT";
        case VK_FORMAT_R8_SINT: return "R8_SINT";
        case VK_FORMAT_R8_SRGB: return "R8_SRGB";
        case VK_FORMAT_R8G8_UNORM: return "R8G8_UNORM";
        case VK_FORMAT_R8G8_SNORM: return "R8G8_SNORM";
        case VK_FORMAT_R8G8_USCALED: return "R8G8_USCALED";
        case VK_FORMAT_R8G8_SSCALED: return "R8G8_SSCALED";
        case VK_FORMAT_R8G8_UINT: return "R8G8_UINT";
        case VK_FORMAT_R8G8_SINT: return "R8G8_SINT";
        case VK_FORMAT_R8G8_SRGB: return "R8G8_SRGB";
        case VK_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
        case VK_FORMAT_R8G8B8A8_SNORM: return "R8G8B8A8_SNORM";
        case VK_FORMAT_R8G8B8A8_USCALED: return "R8G8B8A8_USCALED";
        case VK_FORMAT_R8G8B8A8_SSCALED: return "R8G8B8A8_SSCALED";
        case VK_FORMAT_R8G8B8A8_UINT: return "R8G8B8A8_UINT";
        case VK_FORMAT_R8G8B8A8_SINT: return "R8G8B8A8_SINT";
        case VK_FORMAT_R8G8B8A8_SRGB: return "R8G8B8A8_SRGB";
        case VK_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8_UNORM";
        case VK_FORMAT_B8G8R8A8_SNORM: return "B8G8R8A8_SNORM";
        case VK_FORMAT_B8G8R8A8_USCALED: return "B8G8R8A8_USCALED";
        case VK_FORMAT_B8G8R8A8_SSCALED: return "B8G8R8A8_SSCALED";
        case VK_FORMAT_B8G8R8A8_UINT: return "B8G8R8A8_UINT";
        case VK_FORMAT_B8G8R8A8_SINT: return "B8G8R8A8_SINT";
        case VK_FORMAT_B8G8R8A8_SRGB: return "B8G8R8A8_SRGB";
        case VK_FORMAT_D32_SFLOAT: return "D32_SFLOAT";
        case VK_FORMAT_D32_SFLOAT_S8_UINT: return "D32_SFLOAT_S8_UINT";
        case VK_FORMAT_D24_UNORM_S8_UINT: return "D24_UNORM_S8_UINT";
        case VK_FORMAT_D16_UNORM: return "D16_UNORM";
        case VK_FORMAT_D16_UNORM_S8_UINT: return "D16_UNORM_S8_UINT";
        case VK_FORMAT_S8_UINT: return "S8_UINT";
        default: return "UNKNOWN";
    }
}

}
}
