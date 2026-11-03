#include "fsr3_manager.h"
#include "fsr3_context.h"
#include "fsr3_vulkan_base.h"
#include "fsr3_vulkan_upscaler.h"
#include "fsr3_error_handling.h"
#include "performance_optimizer.h"
#include <mutex>
#include <cstdlib>

namespace fsr3 {

FSR3Manager& FSR3Manager::getInstance() {
    static FSR3Manager instance;
    return instance;
}

bool FSR3Manager::initialize(const ManagerConfig& config) {
    PROFILE_FUNCTION();

    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_.load(std::memory_order_acquire)) {
        FSR_LOG_WARN("FSR3Manager already initialized");
        return true;
    }

    FSR_LOG_INFO("Initializing FSR3 Manager...");

    VulkanBase& vulkanBase = VulkanBase::getInstance();

    VulkanBaseConfig vulkanConfig;
    vulkanConfig.applicationName = "FSR3 Mod";
    vulkanConfig.apiVersion = VK_API_VERSION_1_2;
    vulkanConfig.preferDiscreteGPU = true;

    if (!vulkanBase.initialize(vulkanConfig)) {
        FSR_LOG_ERROR("Failed to initialize Vulkan base");
        return false;
    }

    {
        PROFILE_SCOPE("VulkanBase::initialize");
        FSR_LOG_INFO("GPU Profiler: Not available in current version");
    }

    {
        PROFILE_SCOPE("VulkanUpscaler::initialize");
        auto& upscaler = VulkanUpscaler::getInstance();
        if (!upscaler.initialize(vulkanBase.getDevice(), vulkanBase.getPhysicalDevice(),
                                 vulkanBase.getGraphicsQueue())) {
            FSR_LOG_ERROR("Failed to initialize Vulkan upscaler");
            return false;
        }
    }

    config_ = config;
    initialized_.store(true, std::memory_order_release);

    FSR_LOG_INFO("FSR3 Manager initialized successfully");
    return true;
}

void FSR3Manager::shutdown() {
    PROFILE_FUNCTION();

    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_.load(std::memory_order_acquire)) return;

    FSR_LOG_INFO("Shutting down FSR3 Manager...");

    {
        PROFILE_SCOPE("VulkanUpscaler::shutdown");
        auto& upscaler = VulkanUpscaler::getInstance();
        upscaler.shutdown();
    }

    {
        PROFILE_SCOPE("VulkanBase::shutdown");
        auto& vulkanBase = VulkanBase::getInstance();
        vulkanBase.shutdown();
    }

    initialized_.store(false, std::memory_order_release);
    FSR_LOG_INFO("FSR3 Manager shutdown complete");
}

void FSR3Manager::shutdownAtExit() {
    getInstance().shutdown();
}

UpscalerContext* FSR3Manager::createUpscalerContext(const UpscalerConfig& config) {
    PROFILE_FUNCTION();

    if (!initialized_.load(std::memory_order_acquire)) {
        FSR_LOG_ERROR("FSR3Manager not initialized");
        return nullptr;
    }

    auto& upscaler = VulkanUpscaler::getInstance();
    UpscalerContext* context = upscaler.createContext(config);
    if (!context) {
        FSR_LOG_ERROR("Failed to create upscaler context");
        return nullptr;
    }
    return context;
}

UpscalerContextPtr FSR3Manager::createUpscalerContextOwned(const UpscalerConfig& config) {
    return UpscalerContextPtr(createUpscalerContext(config));
}

void UpscalerContextDeleter::operator()(UpscalerContext* ctx) const {
    if (ctx) {
        FSR3Manager::getInstance().destroyUpscalerContext(ctx);
    }
}

void FSR3Manager::destroyUpscalerContext(UpscalerContext* context) {
    PROFILE_FUNCTION();

    if (!context) return;

    auto& upscaler = VulkanUpscaler::getInstance();
    upscaler.destroyContext(context);
}

bool FSR3Manager::dispatchUpscaler(UpscalerContext* context, const UpscalerDispatchParams& params) {
    PROFILE_FUNCTION();

    if (!initialized_.load(std::memory_order_acquire) || !context) {
        FSR_LOG_ERROR("Invalid state for upscaler dispatch");
        return false;
    }

    auto& upscaler = VulkanUpscaler::getInstance();
    return upscaler.dispatch(context, params);
}

void FSR3Manager::getJitterOffset(UpscalerContext* context, float& jitterX, float& jitterY) {
    if (!context) {
        FSR_LOG_ERROR("Null context in getJitterOffset");
        jitterX = 0.0f;
        jitterY = 0.0f;
        return;
    }
    auto& upscaler = VulkanUpscaler::getInstance();
    upscaler.getJitterOffset(context, jitterX, jitterY);
}

void FSR3Manager::setSharpness(UpscalerContext* context, float sharpness) {
    if (!context) {
        FSR_LOG_ERROR("Null context in setSharpness");
        return;
    }
    auto& upscaler = VulkanUpscaler::getInstance();
    upscaler.setSharpness(context, sharpness);
}

void FSR3Manager::resetHistory(UpscalerContext* context) {
    if (!context) {
        FSR_LOG_ERROR("Null context in resetHistory");
        return;
    }
    auto& upscaler = VulkanUpscaler::getInstance();
    upscaler.resetHistory(context);
}

VkDevice FSR3Manager::getDevice() const {
    return VulkanBase::getInstance().getDevice();
}

VkPhysicalDevice FSR3Manager::getPhysicalDevice() const {
    return VulkanBase::getInstance().getPhysicalDevice();
}

VkQueue FSR3Manager::getGraphicsQueue() const {
    return VulkanBase::getInstance().getGraphicsQueue();
}

VkCommandPool FSR3Manager::getCommandPool() const {
    return VulkanBase::getInstance().getCommandPool();
}

uint32_t FSR3Manager::getGraphicsQueueFamily() const {
    return VulkanBase::getInstance().getGraphicsQueueFamily();
}

const char* FSR3Manager::getVersion() const {
    return "FSR3 Manager v3.1.0";
}

bool FSR3Manager::isFrameGenerationSupported() const {
    if (!initialized_.load(std::memory_order_acquire)) {
        return false;
    }

    VkPhysicalDevice physicalDevice = getPhysicalDevice();
    if (physicalDevice == VK_NULL_HANDLE) {
        FSR_LOG_WARN("[isFrameGenerationSupported] No physical device available");
        return false;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);

    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physicalDevice, &features);

    uint32_t extensionCount = 0;
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data());

    bool hasTimelineSemaphore = false;
    bool hasExternalMemory = false;
    bool hasExternalSemaphore = false;

    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME) == 0) {
            hasTimelineSemaphore = true;
        }
        if (strcmp(ext.extensionName, VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME) == 0) {
            hasExternalMemory = true;
        }
        if (strcmp(ext.extensionName, VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME) == 0) {
            hasExternalSemaphore = true;
        }
    }

    bool amdGpu = (props.vendorID == 0x1002);
    bool nvidiaGpu = (props.vendorID == 0x10DE);
    bool intelGpu = (props.vendorID == 0x8086);

    bool supported = false;
    std::string reason;

    if (amdGpu) {
        uint32_t gpuGeneration = (props.deviceID >> 8) & 0xFF;
        if (gpuGeneration >= 0x74) {
            supported = true;
            reason = "AMD RDNA3+ GPU detected";
        } else if (gpuGeneration >= 0x70 && gpuGeneration < 0x74) {
            supported = true;
            reason = "AMD RDNA2 GPU detected (limited support)";
        } else {
            reason = "AMD GPU too old for frame generation";
        }
    } else if (nvidiaGpu) {
        uint32_t arch = (props.deviceID >> 4) & 0xF0;
        if (arch >= 0x90) {
            supported = true;
            reason = "NVIDIA Ampere+ GPU detected";
        } else if (arch >= 0x70 && props.apiVersion >= VK_API_VERSION_1_2) {
            supported = true;
            reason = "NVIDIA Turing GPU with Vulkan 1.2+";
        } else {
            reason = "NVIDIA GPU architecture too old";
        }
    } else if (intelGpu && props.apiVersion >= VK_API_VERSION_1_3) {
        supported = true;
        reason = "Intel Arc GPU with Vulkan 1.3+";
    } else {
        reason = "Unsupported GPU vendor: " + std::to_string(props.vendorID);
    }

    if (supported && !hasTimelineSemaphore) {
        supported = false;
        reason += " | Missing timeline semaphore support";
    }
    if (supported && !hasExternalMemory) {
        supported = false;
        reason += " | Missing external memory support";
    }
    if (supported && !hasExternalSemaphore) {
        supported = false;
        reason += " | Missing external semaphore support";
    }
    if (supported && props.apiVersion < VK_API_VERSION_1_2) {
        supported = false;
        reason += " | Vulkan version too old (need 1.2+)";
    }

    FSR_LOG_INFO("[isFrameGenerationSupported] %s: %s (GPU: %s, API: %u.%u.%u)",
                supported ? "YES" : "NO",
                reason.c_str(),
                props.deviceName,
                VK_VERSION_MAJOR(props.apiVersion),
                VK_VERSION_MINOR(props.apiVersion),
                VK_VERSION_PATCH(props.apiVersion));

    return supported;
}

void FSR3Manager::printPerformanceReport() {
    printf("=== FSR3 Performance Report ===\n");
    printf("FSR3 Manager initialized: %s\n", initialized_.load(std::memory_order_acquire) ? "Yes" : "No");
    printf("Frame Generation Supported: %s\n", isFrameGenerationSupported() ? "Yes" : "No");
    printf("Debug Mode: %s\n", config_.enableDebug ? "Yes" : "No");
    printf("Frame Generation Enabled: %s\n", config_.enableFrameGeneration ? "Yes" : "No");
    printf("================================\n");
}

void FSR3Manager::resetPerformanceStats() {
    FSR_LOG_DEBUG("Performance stats reset requested");
}

}
