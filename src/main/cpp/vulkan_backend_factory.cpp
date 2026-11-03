#include "vulkan_backend_factory.h"
#include "fsr3_logging.h"

#ifdef _WIN32
#include <windows.h>
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#endif

#include <vulkan/vulkan.h>

#ifndef VK_ERROR_PHYSICAL_DEVICE_UNAVAILABLE
#define VK_ERROR_PHYSICAL_DEVICE_UNAVAILABLE (-13)
#endif

namespace framegen {
namespace vulkan {

InitResult VulkanBackendFactory::Create(const VulkanConfig& config) {
    InitResult result = {};
    
    LOG_INFO("Initializing Vulkan backend...");
    
    if (!CreateInstance(config, &result.instance, &result.errorMessage)) {
        result.result = VK_ERROR_INITIALIZATION_FAILED;
        return result;
    }
    LOG_INFO("[OK] Vulkan Instance created");
    
    uint32_t graphicsQF = UINT32_MAX;
    uint32_t computeQF = UINT32_MAX;
    
    if (!SelectPhysicalDevice(result.instance, config,
                              &result.physicalDevice,
                              &graphicsQF,
                              &computeQF,
                              &result.errorMessage)) {
        vkDestroyInstance(result.instance, nullptr);
        result.instance = VK_NULL_HANDLE;
        result.result = static_cast<VkResult>(VK_ERROR_PHYSICAL_DEVICE_UNAVAILABLE);
        return result;
    }
    LOG_INFO("[OK] Queue families selected (graphicsQF=%u, computeQF=%u)", graphicsQF, computeQF);
    
    result.graphicsQueueFamily = graphicsQF;
    result.computeQueueFamily = computeQF;
    
    if (!CreateLogicalDevice(result.physicalDevice, config,
                             graphicsQF,
                             computeQF,
                             &result.device,
                             &result.graphicsQueue,
                             &result.computeQueue,
                             &result.errorMessage)) {
        vkDestroyInstance(result.instance, nullptr);
        result.instance = VK_NULL_HANDLE;
        result.physicalDevice = VK_NULL_HANDLE;
        result.result = VK_ERROR_DEVICE_LOST;
        return result;
    }
    LOG_INFO("[OK] Vulkan logical device created");
    
    return result;
}

void VulkanBackendFactory::Destroy(VkInstance instance, VkDevice device) {
    if (device != VK_NULL_HANDLE) {
        vkDestroyDevice(device, nullptr);
    }
    if (instance != VK_NULL_HANDLE) {
        vkDestroyInstance(instance, nullptr);
    }
}

bool VulkanBackendFactory::CreateInstance(const VulkanConfig& config,
                                          VkInstance* outInstance,
                                          std::string* outError) {
    VkApplicationInfo appInfo = {};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = config.applicationName;
    appInfo.applicationVersion = config.applicationVersion;
    appInfo.apiVersion = VK_API_VERSION_1_2;

    std::vector<const char*> extensions = {
        VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME,
        VK_KHR_SURFACE_EXTENSION_NAME,
#ifdef _WIN32
        VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
#endif
    };

    if (!config.requiredExtensions.empty()) {
        extensions.insert(extensions.end(),
                         config.requiredExtensions.begin(),
                         config.requiredExtensions.end());
    }

    std::vector<const char*> layers;
    if (config.enableValidationLayers) {
        uint32_t layerCount = 0;
        vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
        if (layerCount > 0) {
            std::vector<VkLayerProperties> availableLayers(layerCount);
            vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

            static const char* VALIDATION_LAYERS[] = {
                "VK_LAYER_KHRONOS_validation",
                "VK_LAYER_LUNARG_standard_validation",
                "VK_LAYER_LUNARG_core_validation"
            };
            for (const char* layerName : VALIDATION_LAYERS) {
                for (const auto& props : availableLayers) {
                    if (strcmp(props.layerName, layerName) == 0) {
                        layers.push_back(layerName);
                        LOG_INFO("  Found validation layer: %s", layerName);
                        break;
                    }
                }
            }
        }
        if (layers.empty()) {
            LOG_WARN("No Vulkan validation layers found");
        }
    }

    VkInstanceCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();
    createInfo.enabledLayerCount = static_cast<uint32_t>(layers.size());
    createInfo.ppEnabledLayerNames = layers.data();

    VkResult result = vkCreateInstance(&createInfo, nullptr, outInstance);
    if (result != VK_SUCCESS) {
        *outError = "vkCreateInstance failed: " + std::to_string(result);
        LOG_ERROR("%s", outError->c_str());
        return false;
    }

    return true;
}

bool VulkanBackendFactory::SelectPhysicalDevice(VkInstance instance,
                                                const VulkanConfig& config,
                                                VkPhysicalDevice* outDevice,
                                                uint32_t* outGraphicsQF,
                                                uint32_t* outComputeQF,
                                                std::string* outError) {
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
    
    if (deviceCount == 0) {
        *outError = "No physical devices found";
        LOG_ERROR("%s", outError->c_str());
        return false;
    }
    
    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());
    
    VkPhysicalDevice selectedDevice = VK_NULL_HANDLE;
    int selectedPriority = -1;
    uint32_t foundGraphicsQF = UINT32_MAX;
    uint32_t foundComputeQF = UINT32_MAX;
    
    for (uint32_t i = 0; i < deviceCount; i++) {
        VkPhysicalDevice device = devices[i];
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);
        
        LOG_INFO("  [%u]: %s", i, props.deviceName);
        LOG_INFO("      Vendor ID: 0x%04X, Device Type: %d", props.vendorID, props.deviceType);

        if (props.vendorID == 0x1D34 || 
            strstr(props.deviceName, "Virtual") != nullptr ||
            strstr(props.deviceName, "OrayIdd") != nullptr ||
            strstr(props.deviceName, "Todesk") != nullptr ||
            strstr(props.deviceName, "GameViewer") != nullptr) {
            LOG_INFO("     [SKIP] Virtual device detected");
            continue;
        }

        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);
        
        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());
        
        uint32_t currentGraphicsQF = UINT32_MAX;
        uint32_t currentComputeQF = UINT32_MAX;
        
        for (uint32_t j = 0; j < queueFamilyCount; j++) {
            if (queueFamilies[j].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                currentGraphicsQF = j;
            }
            if (queueFamilies[j].queueFlags & VK_QUEUE_COMPUTE_BIT) {
                currentComputeQF = j;
            }
        }
        
        if (currentGraphicsQF == UINT32_MAX) {
            LOG_INFO("     [SKIP] No graphics queue family");
            continue;
        }

        int currentPriority = 0;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            currentPriority = 3;
            LOG_INFO("     [OK] Discrete GPU (+3 points)");
        } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
            currentPriority = 2;
            LOG_INFO("     [OK] Integrated GPU (+2 points)");
        } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) {
            currentPriority = 1;
            LOG_INFO("     [OK] Virtual GPU (+1 point)");
        }
        
        if (currentPriority > selectedPriority) {
            selectedPriority = currentPriority;
            selectedDevice = device;
            foundGraphicsQF = currentGraphicsQF;
            foundComputeQF = currentComputeQF;
        }
    }
    
    if (selectedDevice == VK_NULL_HANDLE) {
        *outError = "No suitable physical device found";
        LOG_ERROR("%s", outError->c_str());
        return false;
    }
    
    *outDevice = selectedDevice;
    *outGraphicsQF = foundGraphicsQF;
    *outComputeQF = foundComputeQF;
    
    VkPhysicalDeviceProperties selectedProps;
    vkGetPhysicalDeviceProperties(selectedDevice, &selectedProps);
    LOG_INFO("  [OK] Selected device: %s (priority=%d)", selectedProps.deviceName, selectedPriority);
    
    return true;
}

bool VulkanBackendFactory::CreateLogicalDevice(VkPhysicalDevice physicalDevice,
                                               const VulkanConfig& config,
                                               uint32_t graphicsQF,
                                               uint32_t computeQF,
                                               VkDevice* outDevice,
                                               VkQueue* outGraphicsQueue,
                                               VkQueue* outComputeQueue,
                                               std::string* outError) {
    float queuePriority = 1.0f;
    
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    
    VkDeviceQueueCreateInfo graphicsQueueInfo = {};
    graphicsQueueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    graphicsQueueInfo.queueFamilyIndex = graphicsQF;
    graphicsQueueInfo.queueCount = 1;
    graphicsQueueInfo.pQueuePriorities = &queuePriority;
    queueCreateInfos.push_back(graphicsQueueInfo);
    
    if (computeQF != graphicsQF) {
        VkDeviceQueueCreateInfo computeQueueInfo = {};
        computeQueueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        computeQueueInfo.queueFamilyIndex = computeQF;
        computeQueueInfo.queueCount = 1;
        computeQueueInfo.pQueuePriorities = &queuePriority;
        queueCreateInfos.push_back(computeQueueInfo);
    }
    
    VkDeviceCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();

    // Zero-copy GL-Vulkan interop needs external memory/semaphore sharing.
    // Enable the extensions only when the driver reports them, otherwise
    // vkCreateDevice would fail on drivers without sharing support.
    static const char* kSharingExtensions[] = {
        VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME,
#ifdef _WIN32
        VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME,
#endif
    };
    std::vector<const char*> enabledExtensions;
    {
        uint32_t extCount = 0;
        if (vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extCount, nullptr) == VK_SUCCESS) {
            std::vector<VkExtensionProperties> available(extCount);
            if (vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extCount, available.data()) == VK_SUCCESS) {
                for (const char* wanted : kSharingExtensions) {
                    for (const auto& have : available) {
                        if (strcmp(have.extensionName, wanted) == 0) {
                            enabledExtensions.push_back(wanted);
                            LOG_INFO("[OK] Enabling device extension: %s", wanted);
                            break;
                        }
                    }
                }
            }
        }
    }
    if (!enabledExtensions.empty()) {
        createInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExtensions.size());
        createInfo.ppEnabledExtensionNames = enabledExtensions.data();
    }

    VkResult result = vkCreateDevice(physicalDevice, &createInfo, nullptr, outDevice);
    if (result != VK_SUCCESS) {
        *outError = "vkCreateDevice failed: " + std::to_string(result);
        LOG_ERROR("%s", outError->c_str());
        return false;
    }
    
    vkGetDeviceQueue(*outDevice, graphicsQF, 0, outGraphicsQueue);
    if (computeQF != graphicsQF) {
        vkGetDeviceQueue(*outDevice, computeQF, 0, outComputeQueue);
    } else {
        *outComputeQueue = *outGraphicsQueue;
    }
    
    return true;
}

} // namespace vulkan
} // namespace framegen
