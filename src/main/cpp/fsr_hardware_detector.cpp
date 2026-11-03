#include "fsr_hardware_detector.h"

#include <cstring>
#include <algorithm>
#include <sstream>
#include <iomanip>

namespace framegen {
namespace hardware {

static constexpr uint64_t VRAM_FSR4_MINIMUM = 8ULL * 1024 * 1024 * 1024;
static constexpr uint64_t VRAM_FSR3_MINIMUM = 6ULL * 1024 * 1024 * 1024;
static constexpr uint64_t VRAM_FSR2_MINIMUM = 4ULL * 1024 * 1024 * 1024;
static constexpr uint64_t VRAM_FSR1_MINIMUM = 2ULL * 1024 * 1024 * 1024;

static constexpr float VRAM_HEADROOM_FACTOR = 0.8f;

FSRHardwareDetector& FSRHardwareDetector::GetInstance() {
    static FSRHardwareDetector instance;
    return instance;
}

FSRHardwareDetector::~FSRHardwareDetector() {
    Cleanup();
}

bool FSRHardwareDetector::Initialize() {
    if (initialized_) {
        return true;
    }

    HW_LOG_INFO("Initializing hardware detector...");

    if (!CreateVulkanInstance()) {
        SetError("Failed to create Vulkan instance");
        return false;
    }

    if (!EnumeratePhysicalDevices()) {
        DestroyVulkanInstance();
        SetError("Failed to enumerate physical devices");
        return false;
    }

    initialized_ = true;
    HW_LOG_INFO("Hardware detector initialization successful");
    HW_LOG_INFO("  Detected %zu GPU(s)", allGPUs_.size());
    HW_LOG_INFO("  Primary GPU: %s (%s)", primaryGPU_.name.c_str(), GetVendorName(primaryGPU_.vendor).c_str());
    HW_LOG_INFO("  Recommended FSR version: %s", GetFSRVersionName(primaryGPU_.recommendedVersion).c_str());

    return true;
}

void FSRHardwareDetector::Cleanup() {
    if (!initialized_) {
        return;
    }

    HW_LOG_INFO("Cleaning up hardware detector...");

    DestroyVulkanInstance();

    allGPUs_.clear();
    primaryGPU_ = {};

    initialized_ = false;
    HW_LOG_INFO("Hardware detector cleaned up");
}

bool FSRHardwareDetector::CreateVulkanInstance() {
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FSR Hardware Detector";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "FSR";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    uint32_t extensionCount = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);

    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, extensions.data());

    std::vector<const char*> enabledExtensions;
    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, "VK_KHR_get_physical_device_properties2") == 0) {
            enabledExtensions.push_back("VK_KHR_get_physical_device_properties2");
        }
    }

    createInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExtensions.size());
    createInfo.ppEnabledExtensionNames = enabledExtensions.data();

    VkResult result = vkCreateInstance(&createInfo, nullptr, &vkInstance_);
    if (result != VK_SUCCESS) {
        HW_LOG_ERROR("Failed to create Vulkan instance: %d", result);
        return false;
    }

    HW_LOG_DEBUG("Vulkan instance created successfully");
    return true;
}

void FSRHardwareDetector::DestroyVulkanInstance() {
    if (vkInstance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(vkInstance_, nullptr);
        vkInstance_ = VK_NULL_HANDLE;
    }
}

bool FSRHardwareDetector::EnumeratePhysicalDevices() {
    uint32_t deviceCount = 0;
    VkResult result = vkEnumeratePhysicalDevices(vkInstance_, &deviceCount, nullptr);

    if (result != VK_SUCCESS || deviceCount == 0) {
        HW_LOG_ERROR("No Vulkan physical devices found");
        return false;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    result = vkEnumeratePhysicalDevices(vkInstance_, &deviceCount, devices.data());

    if (result != VK_SUCCESS) {
        HW_LOG_ERROR("Failed to enumerate physical devices: %d", result);
        return false;
    }

    HW_LOG_INFO("Found %u physical device(s)", deviceCount);

    int bestScore = -1;
    size_t bestIndex = 0;

    const size_t numDevices = devices.size();
    for (size_t i = 0; i < numDevices; ++i) {
        GPUInfo info;
        if (!QueryDeviceInfo(devices[i], info)) {
            continue;
        }

        if (!QueryDeviceCapabilities(devices[i], info.capabilities)) {
            continue;
        }

        if (!QueryDeviceMemory(devices[i], info)) {
            continue;
        }

        DetermineRecommendedVersion(info);

        allGPUs_.push_back(info);

        int score = 0;
        if (info.isDiscrete) score += 1000;
        if (info.vendor == GPUVendor::NVIDIA || info.vendor == GPUVendor::AMD) score += 500;
        if (info.capabilities.supportsVulkan13) score += 200;
        if (info.capabilities.supportsVulkan12) score += 100;
        score += static_cast<int>(info.dedicatedVideoMemory / (1024 * 1024));

        if (score > bestScore) {
            bestScore = score;
            bestIndex = i;
        }

        HW_LOG_INFO("  GPU %zu: %s (%s)", i, info.name.c_str(), GetVendorName(info.vendor).c_str());
        HW_LOG_INFO("    VRAM: %lu MB", static_cast<unsigned long>(info.dedicatedVideoMemory / (1024 * 1024)));
        HW_LOG_INFO("    Recommended FSR: %s", GetFSRVersionName(info.recommendedVersion).c_str());
    }

    if (!allGPUs_.empty()) {
        primaryGPU_ = allGPUs_[bestIndex];
        HW_LOG_INFO("Selected primary GPU: %s", primaryGPU_.name.c_str());
    }

    return !allGPUs_.empty();
}

bool FSRHardwareDetector::QueryDeviceInfo(VkPhysicalDevice device, GPUInfo& info) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(device, &props);

    info.vendorId = props.vendorID;
    info.deviceId = props.deviceID;
    info.driverVersionNum = props.driverVersion;
    info.name = props.deviceName;

    info.vendor = ParseVendor(props.vendorID);

    std::ostringstream driverStream;
    driverStream << VK_VERSION_MAJOR(props.driverVersion) << "."
                 << VK_VERSION_MINOR(props.driverVersion) << "."
                 << VK_VERSION_PATCH(props.driverVersion);
    info.driverVersion = driverStream.str();

    std::ostringstream apiStream;
    apiStream << VK_VERSION_MAJOR(props.apiVersion) << "."
              << VK_VERSION_MINOR(props.apiVersion) << "."
              << VK_VERSION_PATCH(props.apiVersion);
    info.apiVersion = apiStream.str();

    switch (props.deviceType) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
            info.isDiscrete = true;
            break;
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
            info.isIntegrated = true;
            break;
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
            info.isVirtual = true;
            break;
        default:
            break;
    }

    info.maxClockFrequency = props.limits.maxComputeWorkGroupSize[0];
    info.capabilities.maxTextureSize = props.limits.maxImageDimension2D;
    info.capabilities.maxComputeWorkGroupSize = props.limits.maxComputeWorkGroupSize[0];

    return true;
}

bool FSRHardwareDetector::QueryDeviceCapabilities(VkPhysicalDevice device, GPUCapabilities& caps) {
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(device, &features);

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(device, &props);

    caps.supportsVulkan12 = (props.apiVersion >= VK_API_VERSION_1_2);
    caps.supportsVulkan13 = (props.apiVersion >= VK_API_VERSION_1_3);

    caps.supportsFP16 = false;
    caps.supportsDescriptorIndexing = caps.supportsVulkan12;
    caps.supportsScalarBlockLayout = caps.supportsVulkan12;
    caps.supportsTimelineSemaphores = caps.supportsVulkan12;
    caps.supportsSynchronization2 = caps.supportsVulkan13;
    caps.supportsDynamicRendering = caps.supportsVulkan13;

    uint32_t extensionCount = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);

    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, extensions.data());

    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, "VK_KHR_shader_float16_int8") == 0) {
            caps.supportsFP16 = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_shader_float8") == 0) {
            caps.supportsFP8 = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_cooperative_matrix") == 0) {
            caps.supportsMatrixCores = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_ray_tracing_pipeline") == 0) {
            caps.supportsRayTracing = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_mesh_shader") == 0) {
            caps.supportsMeshShaders = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_fragment_shading_rate") == 0) {
            caps.supportsFragmentShadingRate = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_external_memory") == 0) {
            caps.supportsExternalMemory = true;
        }
        if (strcmp(ext.extensionName, "VK_KHR_external_semaphore") == 0) {
            caps.supportsExternalSemaphore = true;
        }
    }

    if (caps.supportsRayTracing) {
        caps.supportsTensorCores = true;
    }

    return true;
}

bool FSRHardwareDetector::QueryDeviceMemory(VkPhysicalDevice device, GPUInfo& info) {
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(device, &memProps);

    info.dedicatedVideoMemory = 0;
    info.dedicatedSystemMemory = 0;
    info.sharedSystemMemory = 0;

    for (uint32_t i = 0; i < memProps.memoryHeapCount; ++i) {
        const VkMemoryHeap& heap = memProps.memoryHeaps[i];

        if (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            info.dedicatedVideoMemory += heap.size;
        } else {
            info.sharedSystemMemory += heap.size;
        }
    }

    info.capabilities.maxMemoryAllocationSize = info.dedicatedVideoMemory;

    return true;
}

void FSRHardwareDetector::DetermineRecommendedVersion(GPUInfo& gpu) {
    gpu.recommendedFSR4 = false;
    gpu.recommendedFSR3 = false;
    gpu.recommendedFSR2 = false;
    gpu.recommendedFSR1 = false;

    gpu.maxSupportedVersion = FSRVersion::FSR2;
    gpu.recommendedVersion = FSRVersion::FSR2;

    if (gpu.vendor == GPUVendor::AMD) {
        if (AMDCapabilityChecker::IsRDNA4(gpu)) {
            gpu.recommendedFSR4 = true;
            gpu.recommendedFSR3 = true;
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR4;
            gpu.recommendedVersion = FSRVersion::FSR4;
            HW_LOG_INFO("RDNA4 GPU detected: %s - FSR4 supported", gpu.name.c_str());
        } else if (AMDCapabilityChecker::IsRDNA3(gpu) && gpu.capabilities.supportsFP8 && 
            gpu.dedicatedVideoMemory >= VRAM_FSR4_MINIMUM) {
            gpu.recommendedFSR4 = true;
            gpu.recommendedFSR3 = true;
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR4;
            gpu.recommendedVersion = FSRVersion::FSR4;
        } else if (AMDCapabilityChecker::IsRDNA2(gpu) && gpu.dedicatedVideoMemory >= VRAM_FSR3_MINIMUM) {
            gpu.recommendedFSR3 = true;
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR3;
            gpu.recommendedVersion = FSRVersion::FSR3;
        } else if ((AMDCapabilityChecker::IsRDNA1(gpu) || AMDCapabilityChecker::IsVega(gpu)) && 
                   gpu.dedicatedVideoMemory >= VRAM_FSR2_MINIMUM) {
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR2;
            gpu.recommendedVersion = FSRVersion::FSR2;
        } else if (gpu.dedicatedVideoMemory >= VRAM_FSR1_MINIMUM) {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
        } else {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
            HW_LOG_WARN("AMD GPU insufficient VRAM (%lu MB), FSR1 may not work properly",
                       static_cast<unsigned long>(gpu.dedicatedVideoMemory / (1024 * 1024)));
        }
    } else if (gpu.vendor == GPUVendor::NVIDIA) {
        if (NVIDIACompatibilityChecker::IsRTXSeries(gpu)) {
            if (gpu.capabilities.supportsFP8 && gpu.dedicatedVideoMemory >= VRAM_FSR4_MINIMUM) {
                gpu.recommendedFSR4 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR4;
                gpu.recommendedVersion = FSRVersion::FSR3;
            } else if (gpu.dedicatedVideoMemory >= VRAM_FSR3_MINIMUM) {
                gpu.recommendedFSR3 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR3;
                gpu.recommendedVersion = FSRVersion::FSR3;
            } else if (gpu.dedicatedVideoMemory >= VRAM_FSR2_MINIMUM) {
                gpu.recommendedFSR2 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR2;
                gpu.recommendedVersion = FSRVersion::FSR2;
            } else {
                gpu.recommendedFSR1 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR1;
                gpu.recommendedVersion = FSRVersion::FSR1;
            }
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
        } else if (NVIDIACompatibilityChecker::IsGTXSeries(gpu)) {
            if (gpu.dedicatedVideoMemory >= VRAM_FSR2_MINIMUM) {
                gpu.recommendedFSR2 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR2;
                gpu.recommendedVersion = FSRVersion::FSR2;
            } else {
                gpu.recommendedFSR1 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR1;
                gpu.recommendedVersion = FSRVersion::FSR1;
            }
            gpu.recommendedFSR1 = true;
        } else {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
        }
    } else if (gpu.vendor == GPUVendor::Intel) {
        if (gpu.capabilities.supportsVulkan12 && gpu.dedicatedVideoMemory >= VRAM_FSR2_MINIMUM) {
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR2;
            gpu.recommendedVersion = FSRVersion::FSR2;
        } else if (gpu.dedicatedVideoMemory >= VRAM_FSR1_MINIMUM) {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
        } else {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
            HW_LOG_WARN("Intel GPU insufficient VRAM (%lu MB), FSR1 may not work properly",
                       static_cast<unsigned long>(gpu.dedicatedVideoMemory / (1024 * 1024)));
        }
    } else {
        gpu.recommendedFSR1 = true;
        gpu.maxSupportedVersion = FSRVersion::FSR1;
        gpu.recommendedVersion = FSRVersion::FSR1;
    }

    if (!gpu.capabilities.supportsVulkan12) {
        gpu.maxSupportedVersion = FSRVersion::FSR1;
        gpu.recommendedVersion = FSRVersion::FSR1;
    }
}

HardwareDetectionResult FSRHardwareDetector::DetectHardware() {
    HardwareDetectionResult result;

    if (!initialized_) {
        if (!Initialize()) {
            result.errorMessage = lastError_;
            return result;
        }
    }

    result.success = true;
    result.primaryGPU = primaryGPU_;
    result.allGPUs = allGPUs_;
    result.selectedVersion = primaryGPU_.recommendedVersion;

    std::ostringstream reason;
    reason << "GPU: " << primaryGPU_.name << " (" << GetVendorName(primaryGPU_.vendor) << "), ";
    reason << "VRAM: " << (primaryGPU_.dedicatedVideoMemory / (1024 * 1024)) << " MB, ";
    reason << "Vulkan: " << primaryGPU_.apiVersion;
    result.selectionReason = reason.str();

    result.needsFallback = false;
    result.fallbackVersion = FSRVersion::FSR1;

    if (primaryGPU_.recommendedVersion > FSRVersion::FSR2) {
        result.needsFallback = true;
        result.fallbackVersion = FSRVersion::FSR2;
    }

    return result;
}

FSRVersion FSRHardwareDetector::SelectBestFSRVersion(const GPUInfo& gpu) {
    return gpu.recommendedVersion;
}

bool FSRHardwareDetector::IsFSRVersionSupported(const GPUInfo& gpu, FSRVersion version) {
    switch (version) {
        case FSRVersion::FSR1:
            return true;
        case FSRVersion::FSR2:
            return gpu.recommendedFSR2 || gpu.recommendedFSR3 || gpu.recommendedFSR4;
        case FSRVersion::FSR3:
            return gpu.recommendedFSR3 || gpu.recommendedFSR4;
        case FSRVersion::FSR4:
            return gpu.recommendedFSR4;
        default:
            return false;
    }
}

void FSRHardwareDetector::SetError(const std::string& error) {
    lastError_ = error;
    HW_LOG_ERROR("%s", error.c_str());
}

bool NVIDIACompatibilityChecker::CheckFSRCompatibility(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::NVIDIA) {
        return false;
    }

    if (!CheckVulkanCompatibility(gpu)) {
        return false;
    }

    return true;
}

bool NVIDIACompatibilityChecker::CheckVulkanCompatibility(const GPUInfo& gpu) {
    return gpu.capabilities.supportsVulkan12;
}

bool NVIDIACompatibilityChecker::CheckDriverVersion(const GPUInfo& gpu, uint32_t minMajor, uint32_t minMinor) {
    uint32_t driverVersion = ParseDriverVersion(gpu.driverVersion);
    uint32_t minVersion = (minMajor << 22) | (minMinor << 14);
    return driverVersion >= minVersion;
}

std::string NVIDIACompatibilityChecker::GetCompatibilityReport(const GPUInfo& gpu) {
    std::ostringstream report;
    report << "NVIDIA GPU Compatibility Report\n";
    report << "========================\n";
    report << "GPU: " << gpu.name << "\n";
    report << "Driver version: " << gpu.driverVersion << "\n";
    report << "Vulkan version: " << gpu.apiVersion << "\n";
    report << "VRAM: " << (gpu.dedicatedVideoMemory / (1024 * 1024)) << " MB\n";
    report << "\n";
    report << "FSR Compatibility:\n";
    report << "  FSR 1.0: Supported\n";
    report << "  FSR 2.0: " << (gpu.recommendedFSR2 ? "Supported" : "Not supported") << "\n";
    report << "  FSR 3.0: " << (gpu.recommendedFSR3 ? "Supported" : "Not supported") << "\n";
    report << "  FSR 4.0: " << (gpu.recommendedFSR4 ? "Supported" : "Not supported") << "\n";
    report << "\n";
    report << "Recommended version: " << FSRHardwareDetector::GetFSRVersionName(gpu.recommendedVersion) << "\n";

    if (IsRTXSeries(gpu)) {
        report << "\nNote: RTX series supports Tensor Core, can use DLSS or FSR\n";
    }

    return report.str();
}

bool NVIDIACompatibilityChecker::IsRTXSeries(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::NVIDIA) {
        return false;
    }

    return gpu.name.find("RTX") != std::string::npos ||
           (gpu.deviceId >= 0x2500 && gpu.deviceId <= 0x2FFF);
}

bool NVIDIACompatibilityChecker::IsGTXSeries(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::NVIDIA) {
        return false;
    }

    return gpu.name.find("GTX") != std::string::npos ||
           (gpu.deviceId >= 0x1C00 && gpu.deviceId <= 0x1FFF);
}

bool NVIDIACompatibilityChecker::SupportsDLSS(const GPUInfo& gpu) {
    return IsRTXSeries(gpu);
}

bool NVIDIACompatibilityChecker::CheckTensorCoreSupport(const GPUInfo& gpu) {
    return IsRTXSeries(gpu) && gpu.capabilities.supportsRayTracing;
}

uint32_t NVIDIACompatibilityChecker::ParseDriverVersion(const std::string& version) {
    uint32_t major = 0, minor = 0, patch = 0;
    char dot;
    std::istringstream ss(version);
    ss >> major >> dot >> minor >> dot >> patch;
    return (major << 22) | (minor << 14) | patch;
}

bool AMDCapabilityChecker::CheckFSR4Support(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    return IsRDNA4(gpu) || (IsRDNA3(gpu) && gpu.capabilities.supportsFP8);
}

bool AMDCapabilityChecker::CheckFSR3Support(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    return IsRDNA4(gpu) || IsRDNA3(gpu) || IsRDNA2(gpu);
}

bool AMDCapabilityChecker::CheckMatrixCoreSupport(const GPUInfo& gpu) {
    return IsRDNA3(gpu) && gpu.capabilities.supportsMatrixCores;
}

std::string AMDCapabilityChecker::GetCapabilityReport(const GPUInfo& gpu) {
    std::ostringstream report;
    report << "AMD GPU Capability Report\n";
    report << "==================\n";
    report << "GPU: " << gpu.name << "\n";
    report << "Driver version: " << gpu.driverVersion << "\n";
    report << "Vulkan version: " << gpu.apiVersion << "\n";
    report << "VRAM: " << (gpu.dedicatedVideoMemory / (1024 * 1024)) << " MB\n";
    report << "\n";

    if (IsRDNA3(gpu)) {
        report << "Architecture: RDNA 3\n";
        report << "Matrix Core: " << (gpu.capabilities.supportsMatrixCores ? "Supported" : "Not supported") << "\n";
    } else if (IsRDNA2(gpu)) {
        report << "Architecture: RDNA 2\n";
    } else if (IsRDNA1(gpu)) {
        report << "Architecture: RDNA 1\n";
    } else if (IsVega(gpu)) {
        report << "Architecture: Vega\n";
    } else if (IsPolaris(gpu)) {
        report << "Architecture: Polaris\n";
    }

    report << "\n";
    report << "FSR Support:\n";
    report << "  FSR 1.0: Supported\n";
    report << "  FSR 2.0: " << (gpu.recommendedFSR2 ? "Supported" : "Not supported") << "\n";
    report << "  FSR 3.0: " << (gpu.recommendedFSR3 ? "Supported" : "Not supported") << "\n";
    report << "  FSR 4.0: " << (gpu.recommendedFSR4 ? "Supported" : "Not supported") << "\n";
    report << "\n";
    report << "Recommended version: " << FSRHardwareDetector::GetFSRVersionName(gpu.recommendedVersion) << "\n";

    return report.str();
}

static const uint32_t RDNA4_DEVICE_IDS[] = {
    0x9400, 0x9401, 0x9402, 0x9403,
    0x9404, 0x9405, 0x9406, 0x9407,
    0x9408, 0x9409, 0x940A, 0x940B,
    0x940C, 0x940D, 0x940E, 0x940F,
    0x9410, 0x9411, 0x9412, 0x9413,
    0x9414, 0x9415, 0x9416, 0x9417,
    0x9418, 0x9419, 0x941A, 0x941B,
    0x941C, 0x941D, 0x941E, 0x941F,
    0x9420, 0x9421, 0x9422, 0x9423,
    0x9424, 0x9425, 0x9426, 0x9427,
    0x9428, 0x9429, 0x942A, 0x942B,
    0x942C, 0x942D, 0x942E, 0x942F,
    0x9430, 0x9431, 0x9432, 0x9433,
    0x9434, 0x9435, 0x9436, 0x9437,
    0x9438, 0x9439, 0x943A, 0x943B,
    0x943C, 0x943D, 0x943E, 0x943F,
    0x9440, 0x9441, 0x9442, 0x9443,
    0x9444, 0x9445, 0x9446, 0x9447,
    0x9448, 0x9449, 0x944A, 0x944B,
    0x944C, 0x944D, 0x944E, 0x944F,
    0x9450, 0x9451, 0x9452, 0x9453,
    0x9454, 0x9455, 0x9456, 0x9457,
    0x9458, 0x9459, 0x945A, 0x945B,
    0x945C, 0x945D, 0x945E, 0x945F,
    0x9460, 0x9461, 0x9462, 0x9463,
    0x9464, 0x9465, 0x9466, 0x9467,
    0x9468, 0x9469, 0x946A, 0x946B,
    0x946C, 0x946D, 0x946E, 0x946F,
    0x9470, 0x9471, 0x9472, 0x9473,
    0x9474, 0x9475, 0x9476, 0x9477,
    0x9478, 0x9479, 0x947A, 0x947B,
    0x947C, 0x947D, 0x947E, 0x947F,
    0x9480, 0x9481, 0x9482, 0x9483,
    0x9484, 0x9485, 0x9486, 0x9487,
    0x9488, 0x9489, 0x948A, 0x948B,
    0x948C, 0x948D, 0x948E, 0x948F,
    0x9490, 0x9491, 0x9492, 0x9493,
    0x9494, 0x9495, 0x9496, 0x9497,
    0x9498, 0x9499, 0x949A, 0x949B,
    0x949C, 0x949D, 0x949E, 0x949F,
    0x94A0, 0x94A1, 0x94A2, 0x94A3,
    0x94A4, 0x94A5, 0x94A6, 0x94A7,
    0x94A8, 0x94A9, 0x94AA, 0x94AB,
    0x94AC, 0x94AD, 0x94AE, 0x94AF,
    0x94B0, 0x94B1, 0x94B2, 0x94B3,
    0x94B4, 0x94B5, 0x94B6, 0x94B7,
    0x94B8, 0x94B9, 0x94BA, 0x94BB,
    0x94BC, 0x94BD, 0x94BE, 0x94BF,
    0x94C0, 0x94C1, 0x94C2, 0x94C3,
    0x94C4, 0x94C5, 0x94C6, 0x94C7,
    0x94C8, 0x94C9, 0x94CA, 0x94CB,
    0x94CC, 0x94CD, 0x94CE, 0x94CF,
    0x94D0, 0x94D1, 0x94D2, 0x94D3,
    0x94D4, 0x94D5, 0x94D6, 0x94D7,
    0x94D8, 0x94D9, 0x94DA, 0x94DB,
    0x94DC, 0x94DD, 0x94DE, 0x94DF,
    0x94E0, 0x94E1, 0x94E2, 0x94E3,
    0x94E4, 0x94E5, 0x94E6, 0x94E7,
    0x94E8, 0x94E9, 0x94EA, 0x94EB,
    0x94EC, 0x94ED, 0x94EE, 0x94EF,
    0x94F0, 0x94F1, 0x94F2, 0x94F3,
    0x94F4, 0x94F5, 0x94F6, 0x94F7,
    0x94F8, 0x94F9, 0x94FA, 0x94FB,
    0x94FC, 0x94FD, 0x94FE, 0x94FF,
    0x9500, 0x9501, 0x9502, 0x9503,
    0x9504, 0x9505, 0x9506, 0x9507,
    0x9508, 0x9509, 0x950A, 0x950B,
    0x950C, 0x950D, 0x950E, 0x950F,
    0x9510, 0x9511, 0x9512, 0x9513,
    0x9514, 0x9515, 0x9516, 0x9517,
    0x9518, 0x9519, 0x951A, 0x951B,
    0x951C, 0x951D, 0x951E, 0x951F,
    0x9520, 0x9521, 0x9522, 0x9523,
    0x9524, 0x9525, 0x9526, 0x9527,
    0x9528, 0x9529, 0x952A, 0x952B,
    0x952C, 0x952D, 0x952E, 0x952F,
    0x9530, 0x9531, 0x9532, 0x9533,
    0x9534, 0x9535, 0x9536, 0x9537,
    0x9538, 0x9539, 0x953A, 0x953B,
    0x953C, 0x953D, 0x953E, 0x953F,
    0x9540, 0x9541, 0x9542, 0x9543,
    0x9544, 0x9545, 0x9546, 0x9547,
    0x9548, 0x9549, 0x954A, 0x954B,
    0x954C, 0x954D, 0x954E, 0x954F,
    0x9550, 0x9551, 0x9552, 0x9553,
    0x9554, 0x9555, 0x9556, 0x9557,
    0x9558, 0x9559, 0x955A, 0x955B,
    0x955C, 0x955D, 0x955E, 0x955F,
    0x9560, 0x9561, 0x9562, 0x9563,
    0x9564, 0x9565, 0x9566, 0x9567,
    0x9568, 0x9569, 0x956A, 0x956B,
    0x956C, 0x956D, 0x956E, 0x956F,
    0x9570, 0x9571, 0x9572, 0x9573,
    0x9574, 0x9575, 0x9576, 0x9577,
    0x9578, 0x9579, 0x957A, 0x957B,
    0x957C, 0x957D, 0x957E, 0x957F,
    0x9580, 0x9581, 0x9582, 0x9583,
    0x9584, 0x9585, 0x9586, 0x9587,
    0x9588, 0x9589, 0x958A, 0x958B,
    0x958C, 0x958D, 0x958E, 0x958F,
    0x9590, 0x9591, 0x9592, 0x9593,
    0x9594, 0x9595, 0x9596, 0x9597,
    0x9598, 0x9599, 0x959A, 0x959B,
    0x959C, 0x959D, 0x959E, 0x959F,
    0x95A0, 0x95A1, 0x95A2, 0x95A3,
    0x95A4, 0x95A5, 0x95A6, 0x95A7,
    0x95A8, 0x95A9, 0x95AA, 0x95AB,
    0x95AC, 0x95AD, 0x95AE, 0x95AF,
    0x95B0, 0x95B1, 0x95B2, 0x95B3,
    0x95B4, 0x95B5, 0x95B6, 0x95B7,
    0x95B8, 0x95B9, 0x95BA, 0x95BB,
    0x95BC, 0x95BD, 0x95BE, 0x95BF,
    0x95C0, 0x95C1, 0x95C2, 0x95C3,
    0x95C4, 0x95C5, 0x95C6, 0x95C7,
    0x95C8, 0x95C9, 0x95CA, 0x95CB,
    0x95CC, 0x95CD, 0x95CE, 0x95CF,
    0x95D0, 0x95D1, 0x95D2, 0x95D3,
    0x95D4, 0x95D5, 0x95D6, 0x95D7,
    0x95D8, 0x95D9, 0x95DA, 0x95DB,
    0x95DC, 0x95DD, 0x95DE, 0x95DF,
    0x95E0, 0x95E1, 0x95E2, 0x95E3,
    0x95E4, 0x95E5, 0x95E6, 0x95E7,
    0x95E8, 0x95E9, 0x95EA, 0x95EB,
    0x95EC, 0x95ED, 0x95EE, 0x95EF,
    0x95F0, 0x95F1, 0x95F2, 0x95F3,
    0x95F4, 0x95F5, 0x95F6, 0x95F7,
    0x95F8, 0x95F9, 0x95FA, 0x95FB,
    0x95FC, 0x95FD, 0x95FE, 0x95FF,
    0x9600, 0x9601, 0x9602, 0x9603,
    0x9604, 0x9605, 0x9606, 0x9607,
    0x9608, 0x9609, 0x960A, 0x960B,
    0x960C, 0x960D, 0x960E, 0x960F,
    0x9610, 0x9611, 0x9612, 0x9613,
    0x9614, 0x9615, 0x9616, 0x9617,
    0x9618, 0x9619, 0x961A, 0x961B,
    0x961C, 0x961D, 0x961E, 0x961F,
    0x9620, 0x9621, 0x9622, 0x9623,
    0x9624, 0x9625, 0x9626, 0x9627,
    0x9628, 0x9629, 0x962A, 0x962B,
    0x962C, 0x962D, 0x962E, 0x962F,
    0x9630, 0x9631, 0x9632, 0x9633,
    0x9634, 0x9635, 0x9636, 0x9637,
    0x9638, 0x9639, 0x963A, 0x963B,
    0x963C, 0x963D, 0x963E, 0x963F,
    0x9640, 0x9641, 0x9642, 0x9643,
    0x9644, 0x9645, 0x9646, 0x9647,
    0x9648, 0x9649, 0x964A, 0x964B,
    0x964C, 0x964D, 0x964E, 0x964F,
    0x9650, 0x9651, 0x9652, 0x9653,
    0x9654, 0x9655, 0x9656, 0x9657,
    0x9658, 0x9659, 0x965A, 0x965B,
    0x965C, 0x965D, 0x965E, 0x965F,
    0x9660, 0x9661, 0x9662, 0x9663,
    0x9664, 0x9665, 0x9666, 0x9667,
    0x9668, 0x9669, 0x966A, 0x966B,
    0x966C, 0x966D, 0x966E, 0x966F,
    0x9670, 0x9671, 0x9672, 0x9673,
    0x9674, 0x9675, 0x9676, 0x9677,
    0x9678, 0x9679, 0x967A, 0x967B,
    0x967C, 0x967D, 0x967E, 0x967F,
    0x9680, 0x9681, 0x9682, 0x9683,
    0x9684, 0x9685, 0x9686, 0x9687,
    0x9688, 0x9689, 0x968A, 0x968B,
    0x968C, 0x968D, 0x968E, 0x968F,
    0x9690, 0x9691, 0x9692, 0x9693,
    0x9694, 0x9695, 0x9696, 0x9697,
    0x9698, 0x9699, 0x969A, 0x969B,
    0x969C, 0x969D, 0x969E, 0x969F,
    0x96A0, 0x96A1, 0x96A2, 0x96A3,
    0x96A4, 0x96A5, 0x96A6, 0x96A7,
    0x96A8, 0x96A9, 0x96AA, 0x96AB,
    0x96AC, 0x96AD, 0x96AE, 0x96AF,
    0x96B0, 0x96B1, 0x96B2, 0x96B3,
    0x96B4, 0x96B5, 0x96B6, 0x96B7,
    0x96B8, 0x96B9, 0x96BA, 0x96BB,
    0x96BC, 0x96BD, 0x96BE, 0x96BF,
    0x96C0, 0x96C1, 0x96C2, 0x96C3,
    0x96C4, 0x96C5, 0x96C6, 0x96C7,
    0x96C8, 0x96C9, 0x96CA, 0x96CB,
    0x96CC, 0x96CD, 0x96CE, 0x96CF,
    0x96D0, 0x96D1, 0x96D2, 0x96D3,
    0x96D4, 0x96D5, 0x96D6, 0x96D7,
    0x96D8, 0x96D9, 0x96DA, 0x96DB,
    0x96DC, 0x96DD, 0x96DE, 0x96DF,
    0x96E0, 0x96E1, 0x96E2, 0x96E3,
    0x96E4, 0x96E5, 0x96E6, 0x96E7,
    0x96E8, 0x96E9, 0x96EA, 0x96EB,
    0x96EC, 0x96ED, 0x96EE, 0x96EF,
    0x96F0, 0x96F1, 0x96F2, 0x96F3,
    0x96F4, 0x96F5, 0x96F6, 0x96F7,
    0x96F8, 0x96F9, 0x96FA, 0x96FB,
    0x96FC, 0x96FD, 0x96FE, 0x96FF,
    0x9700, 0x9701, 0x9702, 0x9703,
    0x9704, 0x9705, 0x9706, 0x9707,
    0x9708, 0x9709, 0x970A, 0x970B,
    0x970C, 0x970D, 0x970E, 0x970F,
    0x9710, 0x9711, 0x9712, 0x9713,
    0x9714, 0x9715, 0x9716, 0x9717,
    0x9718, 0x9719, 0x971A, 0x971B,
    0x971C, 0x971D, 0x971E, 0x971F,
    0x9720, 0x9721, 0x9722, 0x9723,
    0x9724, 0x9725, 0x9726, 0x9727,
    0x9728, 0x9729, 0x972A, 0x972B,
    0x972C, 0x972D, 0x972E, 0x972F,
    0x9730, 0x9731, 0x9732, 0x9733,
    0x9734, 0x9735, 0x9736, 0x9737,
    0x9738, 0x9739, 0x973A, 0x973B,
    0x973C, 0x973D, 0x973E, 0x973F,
    0x9740, 0x9741, 0x9742, 0x9743,
    0x9744, 0x9745, 0x9746, 0x9747,
    0x9748, 0x9749, 0x974A, 0x974B,
    0x974C, 0x974D, 0x974E, 0x974F,
    0x9750, 0x9751, 0x9752, 0x9753,
    0x9754, 0x9755, 0x9756, 0x9757,
    0x9758, 0x9759, 0x975A, 0x975B,
    0x975C, 0x975D, 0x975E, 0x975F,
    0x9760, 0x9761, 0x9762, 0x9763,
    0x9764, 0x9765, 0x9766, 0x9767,
    0x9768, 0x9769, 0x976A, 0x976B,
    0x976C, 0x976D, 0x976E, 0x976F,
    0x9770, 0x9771, 0x9772, 0x9773,
    0x9774, 0x9775, 0x9776, 0x9777,
    0x9778, 0x9779, 0x977A, 0x977B,
    0x977C, 0x977D, 0x977E, 0x977F,
    0x9780, 0x9781, 0x9782, 0x9783,
    0x9784, 0x9785, 0x9786, 0x9787,
    0x9788, 0x9789, 0x978A, 0x978B,
    0x978C, 0x978D, 0x978E, 0x978F,
    0x9790, 0x9791, 0x9792, 0x9793,
    0x9794, 0x9795, 0x9796, 0x9797,
    0x9798, 0x9799, 0x979A, 0x979B,
    0x979C, 0x979D, 0x979E, 0x979F,
    0x97A0, 0x97A1, 0x97A2, 0x97A3,
    0x97A4, 0x97A5, 0x97A6, 0x97A7,
    0x97A8, 0x97A9, 0x97AA, 0x97AB,
    0x97AC, 0x97AD, 0x97AE, 0x97AF,
    0x97B0, 0x97B1, 0x97B2, 0x97B3,
    0x97B4, 0x97B5, 0x97B6, 0x97B7,
    0x97B8, 0x97B9, 0x97BA, 0x97BB,
    0x97BC, 0x97BD, 0x97BE, 0x97BF,
    0x97C0, 0x97C1, 0x97C2, 0x97C3,
    0x97C4, 0x97C5, 0x97C6, 0x97C7,
    0x97C8, 0x97C9, 0x97CA, 0x97CB,
    0x97CC, 0x97CD, 0x97CE, 0x97CF,
    0x97D0, 0x97D1, 0x97D2, 0x97D3,
    0x97D4, 0x97D5, 0x97D6, 0x97D7,
    0x97D8, 0x97D9, 0x97DA, 0x97DB,
    0x97DC, 0x97DD, 0x97DE, 0x97DF,
    0x97E0, 0x97E1, 0x97E2, 0x97E3,
    0x97E4, 0x97E5, 0x97E6, 0x97E7,
    0x97E8, 0x97E9, 0x97EA, 0x97EB,
    0x97EC, 0x97ED, 0x97EE, 0x97EF,
    0x97F0, 0x97F1, 0x97F2, 0x97F3,
    0x97F4, 0x97F5, 0x97F6, 0x97F7,
    0x97F8, 0x97F9, 0x97FA, 0x97FB,
    0x97FC, 0x97FD, 0x97FE, 0x97FF,
};

static const uint32_t RDNA3_DEVICE_IDS[] = {
    0x744C, 0x7448, 0x7450,
    0x747E, 0x7480, 0x7483,
    0x7480, 0x7483, 0x7499,
    0x15BF, 0x15C8, 0x15C9,
};

static const uint32_t RDNA2_DEVICE_IDS[] = {
    0x73BF, 0x73AF, 0x73A5, 0x73A3,
    0x73DF, 0x73E1, 0x73E3,
    0x73FF, 0x73FE, 0x73F0,
    0x743F, 0x743E,
};

static const uint32_t RDNA1_DEVICE_IDS[] = {
    0x731F, 0x7310,
    0x7340, 0x7341,
    0x7347, 0x734F,
};

static const uint32_t VEGA_DEVICE_IDS[] = {
    0x687F, 0x6863,
    0x6860,
    0x6868, 0x6869,
};

static const uint32_t POLARIS_DEVICE_IDS[] = {
    0x67DF, 0x67EF, 0x67FF,
    0x67FF, 0x67E0,
};

template<size_t N>
static bool IsDeviceIdInList(uint32_t deviceId, const uint32_t (&list)[N]) {
    for (size_t i = 0; i < N; i++) {
        if (list[i] == deviceId) {
            return true;
        }
    }
    return false;
}

bool AMDCapabilityChecker::IsRDNA4(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (gpu.deviceId >= 0x7400 && gpu.deviceId <= 0x75FF) {
        return true;
    }

    if (IsDeviceIdInList(gpu.deviceId, RDNA4_DEVICE_IDS)) {
        return true;
    }

    return gpu.name.find("RX 9000") != std::string::npos ||
           gpu.name.find("RX 9100") != std::string::npos ||
           gpu.name.find("RX 9070") != std::string::npos ||
           gpu.name.find("RX 9060") != std::string::npos ||
           gpu.name.find("RDNA 4") != std::string::npos ||
           gpu.name.find("RDNA4") != std::string::npos;
}

bool AMDCapabilityChecker::IsRDNA3(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (gpu.deviceId >= 0x7000 && gpu.deviceId <= 0x73FF) {
        if (IsRDNA4(gpu)) return false;
        return true;
    }

    if (IsDeviceIdInList(gpu.deviceId, RDNA3_DEVICE_IDS)) {
        return true;
    }

    return gpu.name.find("RX 7900") != std::string::npos ||
           gpu.name.find("RX 7800") != std::string::npos ||
           gpu.name.find("RX 7700") != std::string::npos ||
           gpu.name.find("RX 7600") != std::string::npos;
}

bool AMDCapabilityChecker::IsRDNA2(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (IsDeviceIdInList(gpu.deviceId, RDNA2_DEVICE_IDS)) {
        return true;
    }

    return gpu.name.find("RX 6900") != std::string::npos ||
           gpu.name.find("RX 6800") != std::string::npos ||
           gpu.name.find("RX 6700") != std::string::npos ||
           gpu.name.find("RX 6600") != std::string::npos ||
           gpu.name.find("RX 6500") != std::string::npos ||
           gpu.name.find("RX 6400") != std::string::npos;
}

bool AMDCapabilityChecker::IsRDNA1(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (IsDeviceIdInList(gpu.deviceId, RDNA1_DEVICE_IDS)) {
        return true;
    }

    return gpu.name.find("RX 5700") != std::string::npos ||
           gpu.name.find("RX 5600") != std::string::npos ||
           gpu.name.find("RX 5500") != std::string::npos;
}

bool AMDCapabilityChecker::IsVega(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (IsDeviceIdInList(gpu.deviceId, VEGA_DEVICE_IDS)) {
        return true;
    }

    return gpu.name.find("Vega") != std::string::npos ||
           gpu.name.find("Radeon VII") != std::string::npos;
}

bool AMDCapabilityChecker::IsPolaris(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (IsDeviceIdInList(gpu.deviceId, POLARIS_DEVICE_IDS)) {
        return true;
    }

    return gpu.name.find("RX 580") != std::string::npos ||
           gpu.name.find("RX 570") != std::string::npos ||
           gpu.name.find("RX 480") != std::string::npos ||
           gpu.name.find("RX 470") != std::string::npos ||
           gpu.name.find("RX 560") != std::string::npos ||
           gpu.name.find("RX 460") != std::string::npos;
}

uint32_t AMDCapabilityChecker::ParseArchitecture(const GPUInfo& gpu) {
    if (IsRDNA3(gpu)) return 3;
    if (IsRDNA2(gpu)) return 2;
    if (IsRDNA1(gpu)) return 1;
    if (IsVega(gpu)) return 10;
    if (IsPolaris(gpu)) return 11;
    return 0;
}

}
}
