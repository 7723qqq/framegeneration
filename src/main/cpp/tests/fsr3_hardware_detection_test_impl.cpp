// fsr3_hardware_detection_test_impl.cpp
// Lightweight standalone reimplementation of GPU architecture detection functions
// for unit testing. Pure logic: no JNI, no Vulkan, no GL runtime deps.
// Must be kept in sync with the production functions in fsr3_hardware_detection.cpp.
//
// These functions map GPU vendor/device IDs to capability support levels
// (FSR version, FP8 support, etc.) using pure device ID range comparisons.

#include <cstdint>
#include <cstring>

namespace fsr3 {
namespace hardware_test {

// ============================================================================
// Vendor constants (mirroring fsr3_hardware_detection.cpp)
// ============================================================================
constexpr uint32_t VENDOR_AMD = 0x1002;
constexpr uint32_t VENDOR_NVIDIA = 0x10DE;
constexpr uint32_t VENDOR_INTEL = 0x8086;

// NVIDIA device ID ranges
constexpr uint32_t NVIDIA_ADA_MIN = 0x2680;
constexpr uint32_t NVIDIA_ADA_MAX = 0x27FF;
constexpr uint32_t NVIDIA_AMPERE_MIN = 0x2200;
constexpr uint32_t NVIDIA_AMPERE_MAX = 0x267F;
constexpr uint32_t NVIDIA_TURING_MIN = 0x1E00;
constexpr uint32_t NVIDIA_TURING_MAX = 0x21FF;

// AMD device ID ranges
constexpr uint32_t AMD_RDNA4_MIN = 0x9400;
constexpr uint32_t AMD_RDNA4_MAX = 0x97FF;
constexpr uint32_t AMD_RDNA3_MIN = 0x7400;
constexpr uint32_t AMD_RDNA3_MAX = 0x7FFF;
constexpr uint32_t AMD_RDNA2_MIN = 0x6600;
constexpr uint32_t AMD_RDNA2_MAX = 0x66FF;
constexpr uint32_t AMD_RDNA2_ALT_MIN = 0x6900;
constexpr uint32_t AMD_RDNA2_ALT_MAX = 0x72FF;
constexpr uint32_t AMD_RDNA1_MIN = 0x6700;
constexpr uint32_t AMD_RDNA1_MAX = 0x68FF;

// Intel Arc (Xe-HPG) range
constexpr uint32_t INTEL_ARC_MIN = 0x5600;
constexpr uint32_t INTEL_ARC_MAX = 0x56FF;

// ============================================================================
// HardwareCapabilities struct (mirroring fsr3_hardware_detection.cpp)
// ============================================================================
struct HardwareCapabilities {
    uint32_t vendorId;
    uint32_t deviceId;
    uint32_t vramMB;
    bool isDiscreteGPU;
    bool supportsFP8;
    bool supportsFSR4;
    bool supportsFSR3;
    bool supportsFSR2;
    bool supportsFSR1;
    int recommendedVersion;
    char gpuName[256];
    bool detectionFailed;
};

// ============================================================================
// DetectNVIDIAArchitecture - Pure device ID to capability mapping
// ============================================================================
void DetectNVIDIAArchitecture(uint32_t deviceId, HardwareCapabilities* caps) {
    if (deviceId >= NVIDIA_ADA_MIN && deviceId <= NVIDIA_ADA_MAX) {
        caps->supportsFP8 = true;
        caps->supportsFSR4 = true;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 4;
    } else if (deviceId >= NVIDIA_AMPERE_MIN && deviceId <= NVIDIA_AMPERE_MAX) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
    } else if (deviceId >= NVIDIA_TURING_MIN && deviceId <= NVIDIA_TURING_MAX) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
    } else {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = false;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 1;
    }
}

// ============================================================================
// DetectAMDArchitecture - Pure device ID to capability mapping
// ============================================================================
void DetectAMDArchitecture(uint32_t deviceId, HardwareCapabilities* caps) {
    if (deviceId >= AMD_RDNA4_MIN && deviceId <= AMD_RDNA4_MAX) {
        caps->supportsFP8 = true;
        caps->supportsFSR4 = true;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 4;
    } else if (deviceId >= AMD_RDNA3_MIN && deviceId <= AMD_RDNA3_MAX) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
    } else if (deviceId >= AMD_RDNA1_MIN && deviceId <= AMD_RDNA1_MAX) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = false;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 2;
    } else if ((deviceId >= AMD_RDNA2_MIN && deviceId <= AMD_RDNA2_MAX) ||
               (deviceId >= AMD_RDNA2_ALT_MIN && deviceId <= AMD_RDNA2_ALT_MAX)) {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = true;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 3;
    } else {
        caps->supportsFP8 = false;
        caps->supportsFSR4 = false;
        caps->supportsFSR3 = false;
        caps->supportsFSR2 = true;
        caps->supportsFSR1 = true;
        caps->recommendedVersion = 1;
    }
}

// ============================================================================
// DetectIntelGPU - Pure device ID to capability mapping
// ============================================================================
void DetectIntelGPU(uint32_t deviceId, HardwareCapabilities* caps) {
    caps->supportsFP8 = false;
    caps->supportsFSR4 = false;
    if (deviceId >= INTEL_ARC_MIN && deviceId <= INTEL_ARC_MAX) {
        caps->supportsFSR3 = true;
        caps->recommendedVersion = 3;
    } else {
        caps->supportsFSR3 = false;
        caps->recommendedVersion = 2;
    }
    caps->supportsFSR2 = true;
    caps->supportsFSR1 = true;
}

// ============================================================================
// GetVendorName - Vendor ID to string mapping
// ============================================================================
const char* GetVendorName(uint32_t vendorId) {
    switch (vendorId) {
        case VENDOR_AMD: return "AMD";
        case VENDOR_NVIDIA: return "NVIDIA";
        case VENDOR_INTEL: return "Intel";
        default: return "Unknown";
    }
}

// ============================================================================
// GetFallbackVersion - Version fallback algorithm
// Given a requested version and capabilities, returns the highest supported
// version at or below the requested version.
// ============================================================================
int GetFallbackVersion(int requestedVersion,
                       bool supportsFSR1, bool supportsFSR2,
                       bool supportsFSR3, bool supportsFSR4) {
    for (int v = requestedVersion; v >= 1; v--) {
        bool supported = false;
        switch (v) {
            case 4: supported = supportsFSR4; break;
            case 3: supported = supportsFSR3; break;
            case 2: supported = supportsFSR2; break;
            case 1: supported = supportsFSR1; break;
        }
        if (supported) {
            return v;
        }
    }
    return 1;
}

}  // namespace hardware_test
}  // namespace fsr3