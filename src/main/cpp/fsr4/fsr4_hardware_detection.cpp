#include "fsr4_hardware_detection.h"
#include "fsr4_log.h"

#include <algorithm>

namespace fsr4 {
namespace vulkan {

// ============================================================================
// Vendor IDs
// ============================================================================
static constexpr uint32_t VENDOR_ID_AMD = 0x1002;
static constexpr uint32_t VENDOR_ID_NVIDIA = 0x10DE;
static constexpr uint32_t VENDOR_ID_INTEL = 0x8086;

// ============================================================================
// AMD Device ID Ranges
// ============================================================================
static constexpr uint32_t RDNA4_MIN_DEVICE_ID = 0x7400;
static constexpr uint32_t RDNA4_MAX_DEVICE_ID = 0x77FF;
static constexpr uint32_t RDNA3_MIN_DEVICE_ID = 0x7000;
static constexpr uint32_t RDNA3_MAX_DEVICE_ID = 0x73FF;

// ============================================================================
// Helper Functions
// ============================================================================

static const char* getVendorName(uint32_t vendorID) {
    switch (vendorID) {
        case VENDOR_ID_AMD: return "AMD";
        case VENDOR_ID_NVIDIA: return "NVIDIA";
        case VENDOR_ID_INTEL: return "Intel";
        default: return "Unknown";
    }
}

static bool isAMDDevice(uint32_t vendorID) {
    return vendorID == VENDOR_ID_AMD;
}

static bool isRDNA4Device(uint32_t vendorID, uint32_t deviceID) {
    if (!isAMDDevice(vendorID)) return false;
    return deviceID >= RDNA4_MIN_DEVICE_ID && deviceID <= RDNA4_MAX_DEVICE_ID;
}

static bool isRDNA3Device(uint32_t vendorID, uint32_t deviceID) {
    if (!isAMDDevice(vendorID)) return false;
    return deviceID >= RDNA3_MIN_DEVICE_ID && deviceID <= RDNA3_MAX_DEVICE_ID;
}

// ============================================================================
// FSRHardwareInfo Detection Implementation
// ============================================================================

FSRHardwareInfo detectFSR4Support(VkPhysicalDevice physicalDevice) {
    FSRHardwareInfo info = {};

    // Get basic device properties
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);

    info.vendorID = props.vendorID;
    info.deviceID = props.deviceID;
    info.deviceName = props.deviceName;
    info.vendorName = getVendorName(props.vendorID);
    info.vulkanVersion = props.apiVersion;

    // Get API version
    uint32_t versionMajor = VK_VERSION_MAJOR(props.apiVersion);
    uint32_t versionMinor = VK_VERSION_MINOR(props.apiVersion);

    info.supportsVulkan12 = (versionMajor > 1) || (versionMajor == 1 && versionMinor >= 2);

    // Get device features
    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

    VkPhysicalDeviceFloat16Int8FeaturesKHR float16Int8Features = {};
    float16Int8Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT16_INT8_FEATURES_KHR;

    VkPhysicalDeviceCooperativeMatrixFeaturesNV coopMatrixFeatures = {};
    coopMatrixFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_NV;

    VkPhysicalDeviceVulkan12Features vulkan12Features = {};
    vulkan12Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features2.pNext = &vulkan12Features;

    // Query extension features if available
    float16Int8Features.pNext = &coopMatrixFeatures;
    vulkan12Features.pNext = &float16Int8Features;

    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);

    // Check Float16/Int8 support
    info.supportsFloat16 = float16Int8Features.shaderFloat16 != 0;
    info.supportsInt8 = float16Int8Features.shaderInt8 != 0;

    // Check cooperative matrix support
    info.supportsCooperativeMatrix = coopMatrixFeatures.cooperativeMatrix != 0;

    // Get device properties (includes compute limits in properties.limits)
    VkPhysicalDeviceProperties2 props2 = {};
    props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    vkGetPhysicalDeviceProperties2(physicalDevice, &props2);
    info.maxComputeWorkGroupInvocations = props2.properties.limits.maxComputeWorkGroupInvocations;

    // Determine hardware tier
    if (isRDNA4Device(info.vendorID, info.deviceID)) {
        // RDNA4 - Full FP8 support
        info.tier = FSRHardwareTier::RDNA4_NATIVE;
        info.supportsFP8 = true;
        info.supportsInt8 = true;  // RDNA4 also supports INT8
        FSR4_LOG_INFO("[FSR4 Hardware] Detected RDNA4 (RX 9000 series): %s", info.deviceName.c_str());
    } else if (isRDNA3Device(info.vendorID, info.deviceID)) {
        // RDNA3 - INT8 support (WMMA simulated)
        info.tier = FSRHardwareTier::RDNA3_SIMULATED;
        info.supportsFP8 = false;
        info.supportsInt8 = info.supportsFloat16;  // Requires Float16 for WMMA
        FSR4_LOG_INFO("[FSR4 Hardware] Detected RDNA3 (RX 6000/7000 series): %s", info.deviceName.c_str());
    } else if (isAMDDevice(info.vendorID)) {
        // Other AMD GPUs
        info.tier = FSRHardwareTier::GENERIC_COMPUTE;
        info.supportsFP8 = false;
        info.supportsInt8 = info.supportsFloat16;
        FSR4_LOG_INFO("[FSR4 Hardware] Detected AMD GPU: %s", info.deviceName.c_str());
    } else {
        // Non-AMD GPUs
        info.tier = FSRHardwareTier::GENERIC_COMPUTE;
        info.supportsFP8 = false;
        info.supportsInt8 = info.supportsFloat16;
        FSR4_LOG_INFO("[FSR4 Hardware] Detected %s GPU: %s", info.vendorName.c_str(), info.deviceName.c_str());
    }

    // Check Vulkan 1.2 support
    if (!info.supportsVulkan12) {
        info.tier = FSRHardwareTier::FALLBACK;
        FSR4_LOG_WARN("[FSR4 Hardware] Device does not support Vulkan 1.2, falling back to FSR 3.1");
    }

    // Log capabilities
    FSR4_LOG_INFO("[FSR4 Hardware] Tier: %s, FP8: %d, Int8: %d, Float16: %d",
                  getTierName(info.tier),
                  info.supportsFP8 ? 1 : 0,
                  info.supportsInt8 ? 1 : 0,
                  info.supportsFloat16 ? 1 : 0);

    return info;
}

// ============================================================================
// Configuration Implementation
// ============================================================================

FSR4Config configureFSRBasedOnHardware(const FSRHardwareInfo& info) {
    FSR4Config config = {};

    switch (info.tier) {
        case FSRHardwareTier::RDNA4_NATIVE:
            config.version = FSRVersion::FSR_4_0;
            config.qualityMode = QualityMode::QUALITY;
            config.maxInferenceTimeMs = 4.0f;
            config.useFP8Model = true;
            FSR4_LOG_INFO("[FSR4 Config] RDNA4 Native: FSR 4.0 Quality, FP8, 4ms budget");
            break;

        case FSRHardwareTier::RDNA3_SIMULATED:
            config.version = FSRVersion::FSR_4_0;
            config.qualityMode = QualityMode::BALANCED;
            config.maxInferenceTimeMs = 8.0f;
            config.useFP8Model = false;
            FSR4_LOG_INFO("[FSR4 Config] RDNA3 Simulated: FSR 4.0 Balanced, INT8, 8ms budget");
            break;

        case FSRHardwareTier::GENERIC_COMPUTE:
            config.version = FSRVersion::FSR_3_1;
            config.qualityMode = QualityMode::QUALITY;
            config.maxInferenceTimeMs = 6.0f;
            config.useFP8Model = false;
            FSR4_LOG_INFO("[FSR4 Config] Generic Compute: FSR 3.1 Quality, INT8, 6ms budget");
            break;

        case FSRHardwareTier::FALLBACK:
        default:
            config.version = FSRVersion::FSR_3_1;
            config.qualityMode = QualityMode::PERFORMANCE;
            config.maxInferenceTimeMs = 5.0f;
            config.useFP8Model = false;
            FSR4_LOG_WARN("[FSR4 Config] Fallback: FSR 3.1 Performance, 5ms budget");
            break;
    }

    return config;
}

// ============================================================================
// Utility Functions Implementation
// ============================================================================

const char* getTierName(FSRHardwareTier tier) {
    switch (tier) {
        case FSRHardwareTier::RDNA4_NATIVE: return "RDNA4 Native";
        case FSRHardwareTier::RDNA3_SIMULATED: return "RDNA3 Simulated";
        case FSRHardwareTier::GENERIC_COMPUTE: return "Generic Compute";
        case FSRHardwareTier::FALLBACK: return "Fallback (FSR 3.1)";
        default: return "Unknown";
    }
}

bool hasRequiredFeatures(VkPhysicalDevice physicalDevice) {
    if (physicalDevice == VK_NULL_HANDLE) {
        return false;
    }

    VkPhysicalDeviceVulkan12Features vulkan12Features = {};
    vulkan12Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    vulkan12Features.pNext = nullptr;

    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &vulkan12Features;

    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);

    if (!vulkan12Features.timelineSemaphore) {
        FSR4_LOG_ERROR("[FSR4 Hardware] timelineSemaphore not supported");
        return false;
    }

    if (!vulkan12Features.bufferDeviceAddress) {
        FSR4_LOG_ERROR("[FSR4 Hardware] bufferDeviceAddress not supported");
        return false;
    }

    if (!vulkan12Features.shaderInt8) {
        FSR4_LOG_WARN("[FSR4 Hardware] shaderInt8 not supported, inference may be limited");
    }

    if (!vulkan12Features.shaderFloat16) {
        FSR4_LOG_WARN("[FSR4 Hardware] shaderFloat16 not supported, inference may be limited");
    }

    VkPhysicalDeviceVulkan11Features vulkan11Features = {};
    vulkan11Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    vulkan11Features.pNext = nullptr;

    VkPhysicalDeviceFeatures2 features2_v11 = {};
    features2_v11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2_v11.pNext = &vulkan11Features;

    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2_v11);

    if (!vulkan11Features.storageBuffer16BitAccess) {
        FSR4_LOG_WARN("[FSR4 Hardware] storageBuffer16BitAccess not supported");
    }

    return vulkan12Features.timelineSemaphore && vulkan12Features.bufferDeviceAddress;
}

QualityMode getRecommendedQuality(FSRHardwareTier tier) {
    switch (tier) {
        case FSRHardwareTier::RDNA4_NATIVE: return QualityMode::QUALITY;
        case FSRHardwareTier::RDNA3_SIMULATED: return QualityMode::BALANCED;
        case FSRHardwareTier::GENERIC_COMPUTE: return QualityMode::QUALITY;
        case FSRHardwareTier::FALLBACK: return QualityMode::PERFORMANCE;
        default: return QualityMode::BALANCED;
    }
}

bool shouldFallbackToFSR31(const FSRHardwareInfo& info) {
    // Fallback conditions
    if (info.tier == FSRHardwareTier::FALLBACK) {
        return true;
    }

    if (!info.supportsVulkan12) {
        return true;
    }

    // If no Int8 or Float16 support, use FSR 3.1
    if (!info.supportsInt8 && !info.supportsFloat16) {
        FSR4_LOG_WARN("[FSR4 Hardware] No Int8/Float16 support, falling back to FSR 3.1");
        return true;
    }

    return false;
}

} // namespace vulkan
} // namespace fsr4
