#include "fsr3_vulkan_base.h"
#include "fsr3_error_handling.h"
#include <vector>
#include <set>
#include <cstring>

namespace fsr3 {

VulkanBase& VulkanBase::getInstance() {
    static VulkanBase instance;
    return instance;
}

VulkanBase::~VulkanBase() {
    shutdown();
}

bool VulkanBase::initialize(const VulkanBaseConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        FSR3_LOG_WARN("VulkanBase already initialized");
        return true;
    }

    FSR3_LOG_INFO("Initializing Vulkan base...");

    if (!createInstance(config)) {
        FSR3_LOG_ERROR("Failed to create Vulkan instance");
        return false;
    }

    if (!selectPhysicalDevice(config)) {
        FSR3_LOG_ERROR("Failed to select physical device");
        return false;
    }

    if (!createDevice(config)) {
        FSR3_LOG_ERROR("Failed to create device");
        return false;
    }

    if (!createCommandPools()) {
        FSR3_LOG_ERROR("Failed to create command pools");
        return false;
    }

    initialized_ = true;
    FSR3_LOG_INFO("Vulkan base initialized successfully");
    FSR3_LOG_INFO("Device: %s", context_.deviceProperties.deviceName);

    return true;
}

void VulkanBase::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) return;

    FSR3_LOG_INFO("Shutting down Vulkan base...");

    if (context_.device != VK_NULL_HANDLE) {
        VkResult result = vkDeviceWaitIdle(context_.device);
        if (result != VK_SUCCESS) {
            FSR3_LOG_ERROR_FMT("vkDeviceWaitIdle : %d", result);
        }
    }

    if (context_.computeCommandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(context_.device, context_.computeCommandPool, nullptr);
        context_.computeCommandPool = VK_NULL_HANDLE;
    }

    if (context_.commandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(context_.device, context_.commandPool, nullptr);
        context_.commandPool = VK_NULL_HANDLE;
    }

    if (context_.device != VK_NULL_HANDLE) {
        vkDestroyDevice(context_.device, nullptr);
        context_.device = VK_NULL_HANDLE;
    }

    if (context_.instance != VK_NULL_HANDLE) {
        vkDestroyInstance(context_.instance, nullptr);
        context_.instance = VK_NULL_HANDLE;
    }

    context_.physicalDevice = VK_NULL_HANDLE;
    context_.graphicsQueue = VK_NULL_HANDLE;
    context_.computeQueue = VK_NULL_HANDLE;
    context_.transferQueue = VK_NULL_HANDLE;

    initialized_ = false;
    FSR3_LOG_INFO("Vulkan base shutdown complete");
}

bool VulkanBase::createInstance(const VulkanBaseConfig& config) {
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = config.applicationName;
    appInfo.applicationVersion = config.applicationVersion;
    appInfo.pEngineName = "FSR3 Engine";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = config.apiVersion;

    std::vector<const char*> extensions = {
        VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME,
        VK_KHR_EXTERNAL_MEMORY_CAPABILITIES_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_CAPABILITIES_EXTENSION_NAME
    };

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();

    std::vector<const char*> validationLayers;
    if (config.enableValidation) {
        validationLayers.push_back("VK_LAYER_KHRONOS_validation");
        createInfo.enabledLayerCount = static_cast<uint32_t>(validationLayers.size());
        createInfo.ppEnabledLayerNames = validationLayers.data();
    }

    VkResult result = vkCreateInstance(&createInfo, nullptr, &context_.instance);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("vkCreateInstance failed: %s", vkResultToString(result));
        return false;
    }

    return true;
}

bool VulkanBase::selectPhysicalDevice(const VulkanBaseConfig& config) {
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(context_.instance, &deviceCount, nullptr);

    if (deviceCount == 0) {
        FSR3_LOG_ERROR("No Vulkan-capable devices found");
        return false;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(context_.instance, &deviceCount, devices.data());

    VkPhysicalDevice selectedDevice = VK_NULL_HANDLE;
    uint32_t selectedGraphicsFamily = UINT32_MAX;

    for (const auto& device : devices) {
        vkGetPhysicalDeviceProperties(device, &context_.deviceProperties);
        vkGetPhysicalDeviceFeatures(device, &context_.deviceFeatures);
        vkGetPhysicalDeviceMemoryProperties(device, &context_.memoryProperties);

        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);

        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());

        uint32_t graphicsFamily = UINT32_MAX;
        uint32_t computeFamily = UINT32_MAX;
        uint32_t transferFamily = UINT32_MAX;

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
                if (transferFamily == UINT32_MAX) {
                    transferFamily = i;
                }
            }
        }

        if (graphicsFamily != UINT32_MAX) {
            bool isDiscrete = context_.deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;

            if (config.preferDiscreteGPU && isDiscrete) {
                selectedDevice = device;
                selectedGraphicsFamily = graphicsFamily;
                context_.computeQueueFamily = computeFamily;
                context_.transferQueueFamily = transferFamily;
                break;
            }

            if (selectedDevice == VK_NULL_HANDLE) {
                selectedDevice = device;
                selectedGraphicsFamily = graphicsFamily;
                context_.computeQueueFamily = computeFamily;
                context_.transferQueueFamily = transferFamily;
            }
        }
    }

    if (selectedDevice == VK_NULL_HANDLE) {
        FSR3_LOG_ERROR("Failed to find suitable GPU");
        return false;
    }

    context_.physicalDevice = selectedDevice;
    context_.graphicsQueueFamily = selectedGraphicsFamily;

    return true;
}

bool VulkanBase::createDevice(const VulkanBaseConfig& config) {
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    std::set<uint32_t> uniqueQueueFamilies = { context_.graphicsQueueFamily };

    if (context_.computeQueueFamily != UINT32_MAX) {
        uniqueQueueFamilies.insert(context_.computeQueueFamily);
    }

    float queuePriority = 1.0f;
    for (uint32_t queueFamily : uniqueQueueFamilies) {
        VkDeviceQueueCreateInfo queueCreateInfo{};
        queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = queueFamily;
        queueCreateInfo.queueCount = 1;
        queueCreateInfo.pQueuePriorities = &queuePriority;
        queueCreateInfos.push_back(queueCreateInfo);
    }

    std::vector<const char*> deviceExtensions = {
        VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME,
        VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME
    };

    #ifdef _WIN32
    deviceExtensions.push_back(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
    deviceExtensions.push_back(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
    #endif

    VkPhysicalDeviceTimelineSemaphoreFeatures timelineFeatures{};
    timelineFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
    timelineFeatures.timelineSemaphore = VK_TRUE;

    VkPhysicalDeviceFeatures deviceFeatures{};

    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.pNext = &timelineFeatures;
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();
    createInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
    createInfo.ppEnabledExtensionNames = deviceExtensions.data();
    createInfo.pEnabledFeatures = &deviceFeatures;

    VkResult result = vkCreateDevice(context_.physicalDevice, &createInfo, nullptr, &context_.device);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("vkCreateDevice failed: %s", vkResultToString(result));
        return false;
    }

    vkGetDeviceQueue(context_.device, context_.graphicsQueueFamily, 0, &context_.graphicsQueue);

    if (context_.computeQueueFamily != UINT32_MAX) {
        vkGetDeviceQueue(context_.device, context_.computeQueueFamily, 0, &context_.computeQueue);
    }

    if (context_.transferQueueFamily != UINT32_MAX) {
        vkGetDeviceQueue(context_.device, context_.transferQueueFamily, 0, &context_.transferQueue);
    }

    return true;
}

bool VulkanBase::createCommandPools() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = context_.graphicsQueueFamily;

    VkResult result = vkCreateCommandPool(context_.device, &poolInfo, nullptr, &context_.commandPool);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("Failed to create command pool: %s", vkResultToString(result));
        return false;
    }

    if (context_.computeQueueFamily != UINT32_MAX && context_.computeQueueFamily != context_.graphicsQueueFamily) {
        poolInfo.queueFamilyIndex = context_.computeQueueFamily;
        result = vkCreateCommandPool(context_.device, &poolInfo, nullptr, &context_.computeCommandPool);
        if (result != VK_SUCCESS) {
            FSR3_LOG_WARN("Failed to create compute command pool: %s", vkResultToString(result));
        }
    }

    return true;
}

VkCommandBuffer VulkanBase::allocateCommandBuffer(VkCommandPool pool) {
    VkCommandPool cmdPool = (pool != VK_NULL_HANDLE) ? pool : context_.commandPool;

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = cmdPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    VkResult result = vkAllocateCommandBuffers(context_.device, &allocInfo, &commandBuffer);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR("Failed to allocate command buffer: %s", vkResultToString(result));
        return VK_NULL_HANDLE;
    }

    return commandBuffer;
}

void VulkanBase::freeCommandBuffer(VkCommandBuffer cmd, VkCommandPool pool) {
    if (cmd == VK_NULL_HANDLE) return;
    VkCommandPool cmdPool = (pool != VK_NULL_HANDLE) ? pool : context_.commandPool;
    vkFreeCommandBuffers(context_.device, cmdPool, 1, &cmd);
}

void VulkanBase::executeOneTimeCommands(std::function<void(VkCommandBuffer)> func, VkQueue queue) {
    VkCommandBuffer cmd = allocateCommandBuffer();
    if (cmd == VK_NULL_HANDLE) return;

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult vkResult = vkBeginCommandBuffer(cmd, &beginInfo);
    if (vkResult != VK_SUCCESS) {
        FSR3_LOG_ERROR_FMT("[executeOneTimeCommands] vkBeginCommandBuffer : %d", vkResult);
        freeCommandBuffer(cmd);
        return;
    }
    func(cmd);
    vkResult = vkEndCommandBuffer(cmd);
    if (vkResult != VK_SUCCESS) {
        FSR3_LOG_ERROR_FMT("[executeOneTimeCommands] vkEndCommandBuffer : %d", vkResult);
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;

    VkQueue targetQueue = (queue != VK_NULL_HANDLE) ? queue : context_.graphicsQueue;
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(context_.device, &fenceInfo, nullptr, &fence);
    vkResult = vkQueueSubmit(targetQueue, 1, &submitInfo, fence);
    if (vkResult != VK_SUCCESS) {
        FSR3_LOG_ERROR_FMT("[executeImmediately] vkQueueSubmit : %d", vkResult);
        vkDestroyFence(context_.device, fence, nullptr);
    } else {
        vkWaitForFences(context_.device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(context_.device, fence, nullptr);
    }

    freeCommandBuffer(cmd);
}

uint32_t VulkanBase::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    for (uint32_t i = 0; i < context_.memoryProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && 
            (context_.memoryProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    FSR3_LOG_ERROR_FMT("findMemoryType failed: no suitable memory type found for filter=0x%X, properties=0x%X",
                   typeFilter, properties);
    return UINT32_MAX;
}

void VulkanBase::waitIdle() {
    if (context_.device != VK_NULL_HANDLE) {
        VkResult result = vkDeviceWaitIdle(context_.device);
        if (result != VK_SUCCESS) {
            FSR3_LOG_ERROR_FMT("vkDeviceWaitIdle : %d", result);
        }
    }
}

}
