#pragma once

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <string>

namespace fsr4 {
namespace vulkan {

/**
 * FSR4 Hardware Tier
 *
 * Represents different levels of FSR4 hardware support.
 */
enum class FSRHardwareTier {
    RDNA4_NATIVE,      // RX 9000 series - FP8, AI accelerator native
    RDNA3_SIMULATED,   // RX 6000/7000 series - INT8, WMMA simulated
    GENERIC_COMPUTE,   // Other Vulkan 1.2+ GPUs - INT8, generic compute
    FALLBACK           // No Vulkan 1.2 - recommend FSR 3.1
};

/**
 * FSR4 Hardware Info
 *
 * Information about the detected hardware and its FSR4 capabilities.
 */
struct FSRHardwareInfo {
    FSRHardwareTier tier = FSRHardwareTier::FALLBACK;
    uint32_t vendorID = 0;
    uint32_t deviceID = 0;
    std::string vendorName;
    std::string deviceName;
    bool supportsFP8 = false;
    bool supportsInt8 = false;
    bool supportsFloat16 = false;
    bool supportsCooperativeMatrix = false;
    bool supportsVulkan12 = false;
    uint32_t vulkanVersion = 0;
    uint32_t maxComputeWorkGroupInvocations = 0;
};

/**
 * Quality Mode for FSR4
 */
enum class QualityMode : uint32_t {
    NATIVE_AA = 0,
    QUALITY = 1,
    BALANCED = 2,
    PERFORMANCE = 3,
    ULTRA_PERFORMANCE = 4
};

/**
 * FSR Version
 */
enum class FSRVersion {
    FSR_3_1 = 0,
    FSR_4_0 = 1
};

/**
 * FSR4 Config
 *
 * Configuration parameters based on hardware capabilities.
 */
struct FSR4Config {
    FSRVersion version = FSRVersion::FSR_3_1;
    QualityMode qualityMode = QualityMode::QUALITY;
    float maxInferenceTimeMs = 6.0f;
    bool useFP8Model = false;
    uint32_t maxRenderWidth = 0;
    uint32_t maxRenderHeight = 0;
};

/**
 * Detect FSR4 hardware support and capabilities
 *
 * @param physicalDevice Vulkan physical device
 * @return FSRHardwareInfo with detected capabilities
 */
FSRHardwareInfo detectFSR4Support(VkPhysicalDevice physicalDevice);

/**
 * Configure FSR based on detected hardware
 *
 * @param info Hardware information
 * @return FSR4Config with recommended settings
 */
FSR4Config configureFSRBasedOnHardware(const FSRHardwareInfo& info);

/**
 * Get tier name as string
 *
 * @param tier Hardware tier
 * @return Human-readable tier name
 */
const char* getTierName(FSRHardwareTier tier);

/**
 * Check if device supports required FSR4 features
 *
 * @param physicalDevice Vulkan physical device
 * @return true if basic FSR4 requirements are met
 */
bool hasRequiredFeatures(VkPhysicalDevice physicalDevice);

/**
 * Get recommended quality preset for hardware tier
 *
 * @param tier Hardware tier
 * @return Recommended quality mode
 */
QualityMode getRecommendedQuality(FSRHardwareTier tier);

/**
 * Check if should use FSR 3.1 fallback instead of FSR 4
 *
 * @param info Hardware information
 * @return true if should fallback to FSR 3.1
 */
bool shouldFallbackToFSR31(const FSRHardwareInfo& info);

} // namespace vulkan
} // namespace fsr4
