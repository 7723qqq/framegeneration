#include "vulkan_context.h"
#include "vulkan_resource_manager.h"
#include "fsr3_logging.h"
#include "vulkan_semaphore_utils.h"

#ifdef _WIN32
    #include <windows.h>
#endif

#include <algorithm>
#include <set>

namespace framegen {
namespace vulkan {

VulkanContext::VulkanContext()
    : instance_(VK_NULL_HANDLE)
    , physicalDevice_(VK_NULL_HANDLE)
    , device_(VK_NULL_HANDLE)
    , graphicsQueue_(VK_NULL_HANDLE)
    , computeQueue_(VK_NULL_HANDLE)
    , transferQueue_(VK_NULL_HANDLE)
    , commandPool_(VK_NULL_HANDLE)
    , debugMessenger_(VK_NULL_HANDLE)
    , initialized_(false)
    , glInteropSupported_(false) {
}

VulkanContext::~VulkanContext() {
    Cleanup();
}

VulkanContext::VulkanContext(VulkanContext&& other) noexcept
    : instance_(other.instance_)
    , physicalDevice_(other.physicalDevice_)
    , device_(other.device_)
    , graphicsQueue_(other.graphicsQueue_)
    , computeQueue_(other.computeQueue_)
    , transferQueue_(other.transferQueue_)
    , commandPool_(other.commandPool_)
    , debugMessenger_(other.debugMessenger_)
    , deviceProperties_(other.deviceProperties_)
    , deviceFeatures_(other.deviceFeatures_)
    , memoryProperties_(other.memoryProperties_)
    , queueFamilyIndices_(other.queueFamilyIndices_)
    , initialized_(other.initialized_)
    , glInteropSupported_(other.glInteropSupported_)
    , lastError_(std::move(other.lastError_))
    , resourceManager_(std::move(other.resourceManager_)) {
    other.instance_ = VK_NULL_HANDLE;
    other.physicalDevice_ = VK_NULL_HANDLE;
    other.device_ = VK_NULL_HANDLE;
    other.graphicsQueue_ = VK_NULL_HANDLE;
    other.computeQueue_ = VK_NULL_HANDLE;
    other.transferQueue_ = VK_NULL_HANDLE;
    other.commandPool_ = VK_NULL_HANDLE;
    other.debugMessenger_ = VK_NULL_HANDLE;
    other.initialized_ = false;
}

VulkanContext& VulkanContext::operator=(VulkanContext&& other) noexcept {
    if (this != &other) {
        Cleanup();
        instance_ = other.instance_;
        physicalDevice_ = other.physicalDevice_;
        device_ = other.device_;
        graphicsQueue_ = other.graphicsQueue_;
        computeQueue_ = other.computeQueue_;
        transferQueue_ = other.transferQueue_;
        commandPool_ = other.commandPool_;
        debugMessenger_ = other.debugMessenger_;
        deviceProperties_ = other.deviceProperties_;
        deviceFeatures_ = other.deviceFeatures_;
        memoryProperties_ = other.memoryProperties_;
        queueFamilyIndices_ = other.queueFamilyIndices_;
        initialized_ = other.initialized_;
        glInteropSupported_ = other.glInteropSupported_;
        lastError_ = std::move(other.lastError_);
        resourceManager_ = std::move(other.resourceManager_);
        other.instance_ = VK_NULL_HANDLE;
        other.physicalDevice_ = VK_NULL_HANDLE;
        other.device_ = VK_NULL_HANDLE;
        other.graphicsQueue_ = VK_NULL_HANDLE;
        other.computeQueue_ = VK_NULL_HANDLE;
        other.transferQueue_ = VK_NULL_HANDLE;
        other.commandPool_ = VK_NULL_HANDLE;
        other.debugMessenger_ = VK_NULL_HANDLE;
        other.initialized_ = false;
    }
    return *this;
}

bool VulkanContext::Initialize(const VulkanInitConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_) {
        return true;
    }

    initConfig_ = config;

    if (!CreateInstance(config)) {
        return false;
    }

    if (!SetupDebugMessenger()) {
        LOG_WARN("[VulkanContext] Debug messenger setup failed, continuing...");
    }

    if (!SelectPhysicalDevice(config)) {
        return false;
    }

    if (!CreateLogicalDevice()) {
        return false;
    }

    if (!CreateCommandPool()) {
        return false;
    }

    CheckGLInteropSupport();

    // Mark the context initialised before handing `this` to the resource
    // manager: VulkanResourceManager::Initialize() rejects a context whose
    // IsInitialized() is still false, so claiming it afterwards was a
    // guaranteed failure that aborted device bring-up.
    initialized_ = true;

    resourceManager_ = std::make_unique<VulkanResourceManager>();
    if (!resourceManager_->Initialize(this)) {
        lastError_ = "Failed to initialize resource manager";
        LOG_ERROR("[VulkanContext] %s", lastError_.c_str());
        initialized_ = false;
        return false;
    }

    LOG_INFO("[VulkanContext] Initialized successfully");
    return true;
}

void VulkanContext::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }

    if (commandPool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, commandPool_, nullptr);
        commandPool_ = VK_NULL_HANDLE;
    }

    if (device_ != VK_NULL_HANDLE) {
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }

    if (debugMessenger_ != VK_NULL_HANDLE) {
        auto destroyMessenger = (PFN_vkDestroyDebugUtilsMessengerEXT)
            vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT");
        if (destroyMessenger) {
            destroyMessenger(instance_, debugMessenger_, nullptr);
        }
        debugMessenger_ = VK_NULL_HANDLE;
    }

    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }

    initialized_ = false;
    LOG_INFO("[VulkanContext] Cleaned up");
}

bool VulkanContext::CreateInstance(const VulkanInitConfig& config) {
    VkApplicationInfo appInfo = {};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FrameGeneration";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "FrameGeneration Engine";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    auto extensions = GetRequiredExtensions();

    VkInstanceCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();

    if (config.enableValidation && CheckValidationLayerSupport()) {
        auto layers = GetRequiredValidationLayers();
        createInfo.enabledLayerCount = static_cast<uint32_t>(layers.size());
        createInfo.ppEnabledLayerNames = layers.data();
    }

    VkResult result = vkCreateInstance(&createInfo, nullptr, &instance_);
    if (result != VK_SUCCESS) {
        lastError_ = "Failed to create instance: " + std::to_string(result);
        LOG_ERROR("[VulkanContext] %s", lastError_.c_str());
        return false;
    }

    return true;
}

bool VulkanContext::SetupDebugMessenger() {
    PFN_vkCreateDebugUtilsMessengerEXT createMessenger = 
        (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT");

    if (!createMessenger) {
        return false;
    }

    VkDebugUtilsMessengerCreateInfoEXT createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                  VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                             VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                             VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = DebugCallback;

    VkResult result = createMessenger(instance_, &createInfo, nullptr, &debugMessenger_);
    return result == VK_SUCCESS;
}

bool VulkanContext::SelectPhysicalDevice(const VulkanInitConfig& config) {
    uint32_t deviceCount = 0;
    VkResult result = vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr);
    if (result != VK_SUCCESS || deviceCount == 0) {
        lastError_ = "No Vulkan devices found";
        LOG_ERROR("[VulkanContext] %s", lastError_.c_str());
        return false;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance_, &deviceCount, devices.data());

    for (const auto& device : devices) {
        if (IsDeviceSuitable(device, config)) {
            physicalDevice_ = device;
            vkGetPhysicalDeviceProperties(physicalDevice_, &deviceProperties_);
            vkGetPhysicalDeviceFeatures(physicalDevice_, &deviceFeatures_);
            vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memoryProperties_);
            
            LOG_INFO("[VulkanContext] Selected device: %s", deviceProperties_.deviceName);
            return true;
        }
    }

    lastError_ = "No suitable device found";
    LOG_ERROR("[VulkanContext] %s", lastError_.c_str());
    return false;
}

bool VulkanContext::CreateLogicalDevice() {
    queueFamilyIndices_ = FindQueueFamilies(physicalDevice_);

    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    std::vector<std::vector<float>> queuePriorities;
    
    std::set<int> uniqueFamilies = {
        queueFamilyIndices_.graphicsFamily,
        queueFamilyIndices_.computeFamily,
        queueFamilyIndices_.transferFamily
    };

    for (int family : uniqueFamilies) {
        if (family >= 0) {
            queuePriorities.push_back({1.0f});
            VkDeviceQueueCreateInfo queueCreateInfo = {};
            queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            queueCreateInfo.queueFamilyIndex = family;
            queueCreateInfo.queueCount = 1;
            queueCreateInfo.pQueuePriorities = queuePriorities.back().data();
            queueCreateInfos.push_back(queueCreateInfo);
        }
    }

    VkPhysicalDeviceFeatures deviceFeatures = {};
    deviceFeatures.samplerAnisotropy = VK_TRUE;

    std::vector<const char*> extensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME,
#ifdef _WIN32
        VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME,
#endif
    };

    VkDeviceCreateInfo deviceCreateInfo = {};
    deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceCreateInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    deviceCreateInfo.pQueueCreateInfos = queueCreateInfos.data();
    deviceCreateInfo.pEnabledFeatures = &deviceFeatures;
    deviceCreateInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    deviceCreateInfo.ppEnabledExtensionNames = extensions.data();

    VkPhysicalDeviceTimelineSemaphoreFeatures supportedTimelineFeatures = {};
    supportedTimelineFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
    VkPhysicalDeviceFeatures2 supportedFeatures = {};
    supportedFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    supportedFeatures.pNext = &supportedTimelineFeatures;
    vkGetPhysicalDeviceFeatures2(physicalDevice_, &supportedFeatures);

    VkPhysicalDeviceTimelineSemaphoreFeatures enabledTimelineFeatures = {};
    if (supportedTimelineFeatures.timelineSemaphore == VK_TRUE) {
        zerocopy::ConfigureTimelineDeviceFeatures(enabledTimelineFeatures, deviceCreateInfo);
    }

    VkResult result = vkCreateDevice(physicalDevice_, &deviceCreateInfo, nullptr, &device_);
    if (result != VK_SUCCESS) {
        lastError_ = "Failed to create logical device: " + std::to_string(result);
        LOG_ERROR("[VulkanContext] %s", lastError_.c_str());
        return false;
    }

    vkGetDeviceQueue(device_, queueFamilyIndices_.graphicsFamily, 0, &graphicsQueue_);
    
    if (queueFamilyIndices_.computeFamily >= 0) {
        vkGetDeviceQueue(device_, queueFamilyIndices_.computeFamily, 0, &computeQueue_);
    } else {
        computeQueue_ = graphicsQueue_;
    }
    
    if (queueFamilyIndices_.transferFamily >= 0) {
        vkGetDeviceQueue(device_, queueFamilyIndices_.transferFamily, 0, &transferQueue_);
    } else {
        transferQueue_ = graphicsQueue_;
    }

    return true;
}

bool VulkanContext::CreateCommandPool() {
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = queueFamilyIndices_.graphicsFamily;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    VkResult result = vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_);
    if (result != VK_SUCCESS) {
        lastError_ = "Failed to create command pool: " + std::to_string(result);
        LOG_ERROR("[VulkanContext] %s", lastError_.c_str());
        return false;
    }

    return true;
}

bool VulkanContext::CheckGLInteropSupport() {
    // GL/Vulkan sharing needs BOTH:
    //   1. external memory that can be exported/imported as a Win32 handle
    //      (GL_EXT_memory_object_win32 <-> VK_KHR_external_memory_win32)
    //   2. external timeline semaphores that can be exported/imported
    //      (GL_EXT_semaphore_win32 <-> VK_KHR_external_semaphore_win32)
    //
    // This used to be a compile-time constant gated on FSR3_USE_OPENGL, which
    // reported "No" on every build that did not define that macro even when the
    // driver fully supported sharing. Probe the driver instead.
    glInteropSupported_ = false;

    if (physicalDevice_ == VK_NULL_HANDLE) {
        LOG_WARN("[VulkanContext] GL Interop check skipped: no physical device");
        return false;
    }

    VkPhysicalDeviceExternalBufferInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
#ifdef _WIN32
    bufferInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
    bufferInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif

    VkExternalBufferProperties bufferProps = {};
    bufferProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES;
    vkGetPhysicalDeviceExternalBufferProperties(physicalDevice_, &bufferInfo, &bufferProps);
    const bool memoryExportable =
        (bufferProps.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) != 0;

    VkPhysicalDeviceExternalSemaphoreInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO;
#ifdef _WIN32
    semaphoreInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
    semaphoreInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif

    VkExternalSemaphoreProperties semaphoreProps = {};
    semaphoreProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES;
    vkGetPhysicalDeviceExternalSemaphoreProperties(physicalDevice_, &semaphoreInfo, &semaphoreProps);
    const bool semaphoreExportable =
        (semaphoreProps.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_EXPORTABLE_BIT) != 0;

    glInteropSupported_ = memoryExportable && semaphoreExportable;

    LOG_INFO("[VulkanContext] GL Interop: memoryExport=%s semaphoreExport=%s -> %s",
             memoryExportable ? "yes" : "no",
             semaphoreExportable ? "yes" : "no",
             glInteropSupported_ ? "supported" : "unsupported");
    return glInteropSupported_;
}

std::vector<const char*> VulkanContext::GetRequiredExtensions() {
    std::vector<const char*> extensions;

    extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
#ifdef _WIN32
    extensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#endif
    extensions.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
    extensions.push_back(VK_KHR_EXTERNAL_MEMORY_CAPABILITIES_EXTENSION_NAME);
    extensions.push_back(VK_KHR_EXTERNAL_SEMAPHORE_CAPABILITIES_EXTENSION_NAME);

    return extensions;
}

std::vector<const char*> VulkanContext::GetRequiredValidationLayers() {
    return {"VK_LAYER_KHRONOS_validation"};
}

bool VulkanContext::CheckValidationLayerSupport() {
    uint32_t layerCount;
    vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
    
    if (layerCount == 0) {
        return false;
    }

    std::vector<VkLayerProperties> availableLayers(layerCount);
    vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

    for (const char* layerName : GetRequiredValidationLayers()) {
        bool found = false;
        for (const auto& layer : availableLayers) {
            if (strcmp(layerName, layer.layerName) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }

    return true;
}

QueueFamilyIndices VulkanContext::FindQueueFamilies(VkPhysicalDevice device) {
    QueueFamilyIndices indices;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);
    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());

    int i = 0;
    for (const auto& queueFamily : queueFamilies) {
        if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            indices.graphicsFamily = i;
        }

        if (queueFamily.queueFlags & VK_QUEUE_COMPUTE_BIT) {
            indices.computeFamily = i;
        }

        if (queueFamily.queueFlags & VK_QUEUE_TRANSFER_BIT) {
            indices.transferFamily = i;
        }

        if (indices.isComplete()) {
            break;
        }

        i++;
    }

    return indices;
}

bool VulkanContext::IsDeviceSuitable(VkPhysicalDevice device, const VulkanInitConfig& config) {
    QueueFamilyIndices indices = FindQueueFamilies(device);
    
    if (!indices.isComplete()) {
        return false;
    }

    if (!CheckDeviceExtensionSupport(device)) {
        return false;
    }

    if (config.enableValidation) {
        uint32_t extensionCount;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);
        if (extensionCount == 0) {
            return false;
        }
    }

    return true;
}

bool VulkanContext::CheckDeviceExtensionSupport(VkPhysicalDevice device) {
    uint32_t extensionCount;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);
    
    std::vector<VkExtensionProperties> availableExtensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, availableExtensions.data());

    std::set<std::string> requiredExtensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
        VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME
    };

    for (const auto& extension : availableExtensions) {
        requiredExtensions.erase(extension.extensionName);
    }

    return requiredExtensions.empty();
}

VkCommandBuffer VulkanContext::CreateCommandBuffer(VkCommandBufferLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (device_ == VK_NULL_HANDLE) {
        LOG_ERROR("[VulkanContext] CreateCommandBuffer: device not initialized");
        return VK_NULL_HANDLE;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = level;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("[VulkanContext] CreateCommandBuffer: vkAllocateCommandBuffers failed: %d", result);
        return VK_NULL_HANDLE;
    }

    return cmdBuffer;
}

void VulkanContext::SubmitCommandBuffer(VkCommandBuffer cmdBuffer, VkFence fence) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (device_ == VK_NULL_HANDLE || cmdBuffer == VK_NULL_HANDLE) {
        return;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkResult result = vkQueueSubmit(graphicsQueue_, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        LOG_ERROR("[VulkanContext] SubmitCommandBuffer: vkQueueSubmit failed: %d", result);
    }
}

void VulkanContext::WaitIdle() {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }
}

uint32_t VulkanContext::FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    return framegen::vulkan::FindMemoryType(physicalDevice_, typeFilter, properties);
}

VkFormatProperties VulkanContext::GetFormatProperties(VkFormat format) {
    VkFormatProperties props;
    vkGetPhysicalDeviceFormatProperties(physicalDevice_, format, &props);
    return props;
}

bool VulkanContext::IsFormatSupported(VkFormat format, VkImageTiling tiling, VkFormatFeatureFlags features) {
    VkFormatProperties props = GetFormatProperties(format);
    
    if (tiling == VK_IMAGE_TILING_LINEAR) {
        return (props.linearTilingFeatures & features) == features;
    } else {
        return (props.optimalTilingFeatures & features) == features;
    }
}

VKAPI_ATTR VkBool32 VKAPI_CALL VulkanContext::DebugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT messageType,
    const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
    void* pUserData) {
    
    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        LOG_ERROR("[Vulkan Validation] %s", pCallbackData->pMessage);
    } else if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        LOG_WARN("[Vulkan Validation] %s", pCallbackData->pMessage);
    }
    
    return VK_FALSE;
}

uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && 
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    LOG_ERROR("[VulkanResource] FindMemoryType: failed to find suitable memory type");
    return UINT32_MAX;
}

}
}
