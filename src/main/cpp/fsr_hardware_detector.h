#ifndef FSR_HARDWARE_DETECTOR_H
#define FSR_HARDWARE_DETECTOR_H

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <vector>
#include <functional>

namespace framegen {
namespace hardware {

#define HW_LOG_INFO(fmt, ...)  printf("[Hardware] " fmt "\n", ##__VA_ARGS__)
#define HW_LOG_ERROR(fmt, ...) printf("[Hardware Error] " fmt "\n", ##__VA_ARGS__)
#define HW_LOG_WARN(fmt, ...)  printf("[Hardware Warn] " fmt "\n", ##__VA_ARGS__)
#define HW_LOG_DEBUG(fmt, ...) printf("[Hardware Debug] " fmt "\n", ##__VA_ARGS__)

#define HW_LOG_INFO64(fmt, ...)  printf("[Hardware] " fmt "\n", ##__VA_ARGS__)
#define HW_LOG_WARN64(fmt, ...)  printf("[Hardware Warn] " fmt "\n", ##__VA_ARGS__)

enum class GPUVendor : uint32_t {
    Unknown = 0,
    AMD = 1,
    NVIDIA = 2,
    Intel = 3,
    Apple = 4,
    ARM = 5,
    Qualcomm = 6
};

enum class FSRVersion : uint32_t {
    FSR1 = 1,
    FSR2 = 2,
    FSR3 = 3,
    FSR4 = 4
};

struct GPUCapabilities {
    bool supportsVulkan12 = false;
    bool supportsVulkan13 = false;
    bool supportsDescriptorIndexing = false;
    bool supportsScalarBlockLayout = false;
    bool supportsTimelineSemaphores = false;
    bool supportsSynchronization2 = false;
    bool supportsDynamicRendering = false;
    bool supportsFP16 = false;
    bool supportsFP8 = false;
    bool supportsINT8 = false;
    bool supportsTensorCores = false;
    bool supportsMatrixCores = false;
    bool supportsMeshShaders = false;
    bool supportsRayTracing = false;
    bool supportsVariableRateShading = false;
    bool supportsFragmentShadingRate = false;
    bool supportsExternalMemory = false;
    bool supportsExternalSemaphore = false;
    uint32_t maxTextureSize = 0;
    uint32_t maxComputeWorkGroupSize = 0;
    uint64_t maxMemoryAllocationSize = 0;
    uint32_t memoryTypeBits = 0;
    float maxSamplerAnisotropy = 0.0f;
};

struct GPUInfo {
    GPUVendor vendor = GPUVendor::Unknown;
    std::string name;
    std::string driverVersion;
    std::string apiVersion;
    uint32_t vendorId = 0;
    uint32_t deviceId = 0;
    uint32_t driverVersionNum = 0;
    GPUCapabilities capabilities;
    bool isDiscrete = false;
    bool isIntegrated = false;
    bool isVirtual = false;
    uint64_t dedicatedVideoMemory = 0;
    uint64_t dedicatedSystemMemory = 0;
    uint64_t sharedSystemMemory = 0;
    uint32_t computeUnits = 0;
    uint32_t maxClockFrequency = 0;
    bool recommendedFSR4 = false;
    bool recommendedFSR3 = false;
    bool recommendedFSR2 = false;
    bool recommendedFSR1 = false;
    FSRVersion recommendedVersion = FSRVersion::FSR2;
    FSRVersion maxSupportedVersion = FSRVersion::FSR2;
};

struct HardwareDetectionResult {
    bool success = false;
    std::string errorMessage;
    GPUInfo primaryGPU;
    std::vector<GPUInfo> allGPUs;
    FSRVersion selectedVersion = FSRVersion::FSR2;
    std::string selectionReason;
    bool needsFallback = false;
    FSRVersion fallbackVersion = FSRVersion::FSR1;
};

class FSRHardwareDetector {
public:
    static FSRHardwareDetector& GetInstance();
    FSRHardwareDetector(const FSRHardwareDetector&) = delete;
    FSRHardwareDetector& operator=(const FSRHardwareDetector&) = delete;

    bool Initialize();

    void Cleanup();

    HardwareDetectionResult DetectHardware();

    const GPUInfo& GetPrimaryGPU() const { return primaryGPU_; }

    const std::vector<GPUInfo>& GetAllGPUs() const { return allGPUs_; }

    FSRVersion SelectBestFSRVersion(const GPUInfo& gpu);

    bool IsFSRVersionSupported(const GPUInfo& gpu, FSRVersion version);

    static std::string GetVendorName(GPUVendor vendor);

    static std::string GetFSRVersionName(FSRVersion version);

    static GPUVendor ParseVendor(uint32_t vendorId);

    bool IsNVIDIA() const { return primaryGPU_.vendor == GPUVendor::NVIDIA; }

    bool IsAMD() const { return primaryGPU_.vendor == GPUVendor::AMD; }

    bool IsIntel() const { return primaryGPU_.vendor == GPUVendor::Intel; }

    FSRVersion GetRecommendedVersion() const { return primaryGPU_.recommendedVersion; }

    FSRVersion GetMaxSupportedVersion() const { return primaryGPU_.maxSupportedVersion; }

    using VersionSelectCallback = std::function<void(FSRVersion, const std::string&)>;
    void SetVersionSelectCallback(VersionSelectCallback callback) { versionSelectCallback_ = callback; }

    const std::string& GetLastError() const { return lastError_; }

    bool IsInitialized() const { return initialized_; }

private:
    FSRHardwareDetector() = default;
    ~FSRHardwareDetector();
    bool CreateVulkanInstance();
    void DestroyVulkanInstance();
    bool EnumeratePhysicalDevices();
    bool QueryDeviceInfo(VkPhysicalDevice device, GPUInfo& info);
    bool QueryDeviceCapabilities(VkPhysicalDevice device, GPUCapabilities& caps);
    bool QueryDeviceMemory(VkPhysicalDevice device, GPUInfo& info);
    void DetermineRecommendedVersion(GPUInfo& gpu);
    void SetError(const std::string& error);
    VkInstance vkInstance_ = VK_NULL_HANDLE;
    bool initialized_ = false;
    GPUInfo primaryGPU_;
    std::vector<GPUInfo> allGPUs_;
    VersionSelectCallback versionSelectCallback_;
    std::string lastError_;
};

class NVIDIACompatibilityChecker {
public:
    static bool CheckFSRCompatibility(const GPUInfo& gpu);
    static bool CheckVulkanCompatibility(const GPUInfo& gpu);
    static bool CheckDriverVersion(const GPUInfo& gpu, uint32_t minMajor, uint32_t minMinor);
    static std::string GetCompatibilityReport(const GPUInfo& gpu);
    static bool IsRTXSeries(const GPUInfo& gpu);
    static bool IsGTXSeries(const GPUInfo& gpu);
    static bool SupportsDLSS(const GPUInfo& gpu);
private:
    NVIDIACompatibilityChecker() = delete;
    static bool CheckTensorCoreSupport(const GPUInfo& gpu);
    static uint32_t ParseDriverVersion(const std::string& version);
};

class AMDCapabilityChecker {
public:
    static bool CheckFSR4Support(const GPUInfo& gpu);
    static bool CheckFSR3Support(const GPUInfo& gpu);
    static bool CheckMatrixCoreSupport(const GPUInfo& gpu);
    static std::string GetCapabilityReport(const GPUInfo& gpu);
    static bool IsRDNA4(const GPUInfo& gpu);
    static bool IsRDNA3(const GPUInfo& gpu);
    static bool IsRDNA2(const GPUInfo& gpu);
    static bool IsRDNA1(const GPUInfo& gpu);
    static bool IsVega(const GPUInfo& gpu);
    static bool IsPolaris(const GPUInfo& gpu);
private:
    AMDCapabilityChecker() = delete;
    static uint32_t ParseArchitecture(const GPUInfo& gpu);
};

inline std::string FSRHardwareDetector::GetVendorName(GPUVendor vendor) {
    switch (vendor) {
        case GPUVendor::AMD: return "AMD";
        case GPUVendor::NVIDIA: return "NVIDIA";
        case GPUVendor::Intel: return "Intel";
        case GPUVendor::Apple: return "Apple";
        case GPUVendor::ARM: return "ARM";
        case GPUVendor::Qualcomm: return "Qualcomm";
        default: return "Unknown";
    }
}

inline std::string FSRHardwareDetector::GetFSRVersionName(FSRVersion version) {
    switch (version) {
        case FSRVersion::FSR1: return "FSR 1.0";
        case FSRVersion::FSR2: return "FSR 2.0";
        case FSRVersion::FSR3: return "FSR 3.0";
        case FSRVersion::FSR4: return "FSR 4.0";
        default: return "Unknown";
    }
}

inline GPUVendor FSRHardwareDetector::ParseVendor(uint32_t vendorId) {
    switch (vendorId) {
        case 0x1002: return GPUVendor::AMD;
        case 0x10DE: return GPUVendor::NVIDIA;
        case 0x8086: return GPUVendor::Intel;
        case 0x106B: return GPUVendor::Apple;
        case 0x13B5: return GPUVendor::ARM;
        case 0x5143: return GPUVendor::Qualcomm;
        default: return GPUVendor::Unknown;
    }
}

}
}

#endif
