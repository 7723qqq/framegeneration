// fsr4_hardware_detection_test.cpp
// Unit tests for GPU vendor detection, FSR4 capability flag checks, and device
// name parsing.
//
// Tests cover:
//   - GPUVendor enum parsing from PCI vendor IDs
//   - Vendor name and FSR version name formatting
//   - AMD architecture detection (RDNA1-4, Vega, Polaris) by device ID + name
//   - NVIDIA series detection (RTX, GTX) by device ID + name
//   - FSR4 hardware tier detection from vendor/device ID
//   - FSR4 config generation from hardware tier
//   - NVIDIA driver version parsing/comparison
//   - AMD FSR4/FSR3 support checks
//   - Recommended FSR version determination
//   - Fallback logic for Vulkan 1.2 / Int8 / Float16
//
// Pure-logic: no JNI, no Vulkan, no GL runtime deps.
// Forward-declares the functions under test to avoid pulling in Vulkan, JNI,
// FidelityFX, or GL headers. The actual implementation is provided by
// fsr4_hardware_detection_test_impl.cpp -- a lightweight standalone copy of
// the production hardware detection functions.

#include <gtest/gtest.h>
#include <cstdint>
#include <string>

// ============================================================================
// Forward declarations -- framegen::hardware namespace (fsr_hardware_detector)
// ============================================================================
namespace framegen {
namespace hardware {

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

// Vendor / version helpers
std::string getVendorName(GPUVendor vendor);
std::string getFSRVersionName(FSRVersion version);
GPUVendor parseVendor(uint32_t vendorId);

// NVIDIA series detection
bool isRTXSeries(const GPUInfo& gpu);
bool isGTXSeries(const GPUInfo& gpu);
bool supportsDLSS(const GPUInfo& gpu);
bool checkTensorCoreSupport(const GPUInfo& gpu);
bool checkNvidiaFSRCompatibility(const GPUInfo& gpu);
bool checkNvidiaDriverVersion(const GPUInfo& gpu, uint32_t minMajor, uint32_t minMinor);

// AMD architecture detection
bool isRDNA4(const GPUInfo& gpu);
bool isRDNA3(const GPUInfo& gpu);
bool isRDNA2(const GPUInfo& gpu);
bool isRDNA1(const GPUInfo& gpu);
bool isVega(const GPUInfo& gpu);
bool isPolaris(const GPUInfo& gpu);
uint32_t parseArchitecture(const GPUInfo& gpu);

// AMD FSR support checks
bool checkAMD_FSR4Support(const GPUInfo& gpu);
bool checkAMD_FSR3Support(const GPUInfo& gpu);
bool checkAMD_MatrixCoreSupport(const GPUInfo& gpu);

// FSR version recommendation
void determineRecommendedVersion(GPUInfo& gpu);
bool isFSRVersionSupported(const GPUInfo& gpu, FSRVersion version);

}  // namespace hardware
}  // namespace framegen

// ============================================================================
// Forward declarations -- fsr4::vulkan namespace (fsr4_hardware_detection)
// ============================================================================
namespace fsr4 {
namespace vulkan {

enum class FSRHardwareTier {
    RDNA4_NATIVE,
    RDNA3_SIMULATED,
    GENERIC_COMPUTE,
    FALLBACK
};

enum class QualityMode : uint32_t {
    NATIVE_AA = 0,
    QUALITY = 1,
    BALANCED = 2,
    PERFORMANCE = 3,
    ULTRA_PERFORMANCE = 4
};

enum class FSRVersion {
    FSR_3_1 = 0,
    FSR_4_0 = 1
};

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

struct FSR4Config {
    FSRVersion version = FSRVersion::FSR_3_1;
    QualityMode qualityMode = QualityMode::QUALITY;
    float maxInferenceTimeMs = 6.0f;
    bool useFP8Model = false;
    uint32_t maxRenderWidth = 0;
    uint32_t maxRenderHeight = 0;
};

// FSR4 hardware detection (parameterized, no Vulkan)
FSRHardwareInfo detectFSR4Support(uint32_t vendorID, uint32_t deviceID,
                                   const char* deviceName, uint32_t apiVersion,
                                   bool supportsFloat16, bool supportsInt8,
                                   bool supportsCooperativeMatrix);

// Config and tier helpers
FSR4Config configureFSRBasedOnHardware(const FSRHardwareInfo& info);
const char* getTierName(FSRHardwareTier tier);
QualityMode getRecommendedQuality(FSRHardwareTier tier);
bool shouldFallbackToFSR31(const FSRHardwareInfo& info);

}  // namespace vulkan
}  // namespace fsr4

namespace {

// ============================================================================
// GPU Vendor Detection -- ParseVendor from PCI Vendor ID
// ============================================================================

TEST(ParseVendorTest, AMDVendorId) {
    EXPECT_EQ(framegen::hardware::parseVendor(0x1002),
              framegen::hardware::GPUVendor::AMD);
}

TEST(ParseVendorTest, NvidiaVendorId) {
    EXPECT_EQ(framegen::hardware::parseVendor(0x10DE),
              framegen::hardware::GPUVendor::NVIDIA);
}

TEST(ParseVendorTest, IntelVendorId) {
    EXPECT_EQ(framegen::hardware::parseVendor(0x8086),
              framegen::hardware::GPUVendor::Intel);
}

TEST(ParseVendorTest, AppleVendorId) {
    EXPECT_EQ(framegen::hardware::parseVendor(0x106B),
              framegen::hardware::GPUVendor::Apple);
}

TEST(ParseVendorTest, ARMVendorId) {
    EXPECT_EQ(framegen::hardware::parseVendor(0x13B5),
              framegen::hardware::GPUVendor::ARM);
}

TEST(ParseVendorTest, QualcommVendorId) {
    EXPECT_EQ(framegen::hardware::parseVendor(0x5143),
              framegen::hardware::GPUVendor::Qualcomm);
}

TEST(ParseVendorTest, UnknownVendorId) {
    EXPECT_EQ(framegen::hardware::parseVendor(0x1234),
              framegen::hardware::GPUVendor::Unknown);
}

TEST(ParseVendorTest, ZeroVendorId) {
    EXPECT_EQ(framegen::hardware::parseVendor(0x0000),
              framegen::hardware::GPUVendor::Unknown);
}

// ============================================================================
// Vendor Name Formatting
// ============================================================================

TEST(GetVendorNameTest, AMDName) {
    EXPECT_EQ(framegen::hardware::getVendorName(
        framegen::hardware::GPUVendor::AMD), "AMD");
}

TEST(GetVendorNameTest, NvidiaName) {
    EXPECT_EQ(framegen::hardware::getVendorName(
        framegen::hardware::GPUVendor::NVIDIA), "NVIDIA");
}

TEST(GetVendorNameTest, IntelName) {
    EXPECT_EQ(framegen::hardware::getVendorName(
        framegen::hardware::GPUVendor::Intel), "Intel");
}

TEST(GetVendorNameTest, AppleName) {
    EXPECT_EQ(framegen::hardware::getVendorName(
        framegen::hardware::GPUVendor::Apple), "Apple");
}

TEST(GetVendorNameTest, ARMName) {
    EXPECT_EQ(framegen::hardware::getVendorName(
        framegen::hardware::GPUVendor::ARM), "ARM");
}

TEST(GetVendorNameTest, QualcommName) {
    EXPECT_EQ(framegen::hardware::getVendorName(
        framegen::hardware::GPUVendor::Qualcomm), "Qualcomm");
}

TEST(GetVendorNameTest, UnknownName) {
    EXPECT_EQ(framegen::hardware::getVendorName(
        framegen::hardware::GPUVendor::Unknown), "Unknown");
}

// ============================================================================
// FSR Version Name Formatting
// ============================================================================

TEST(GetFSRVersionNameTest, FSR1Name) {
    EXPECT_EQ(framegen::hardware::getFSRVersionName(
        framegen::hardware::FSRVersion::FSR1), "FSR 1.0");
}

TEST(GetFSRVersionNameTest, FSR2Name) {
    EXPECT_EQ(framegen::hardware::getFSRVersionName(
        framegen::hardware::FSRVersion::FSR2), "FSR 2.0");
}

TEST(GetFSRVersionNameTest, FSR3Name) {
    EXPECT_EQ(framegen::hardware::getFSRVersionName(
        framegen::hardware::FSRVersion::FSR3), "FSR 3.0");
}

TEST(GetFSRVersionNameTest, FSR4Name) {
    EXPECT_EQ(framegen::hardware::getFSRVersionName(
        framegen::hardware::FSRVersion::FSR4), "FSR 4.0");
}

// ============================================================================
// NVIDIA Series Detection by Device Name
// ============================================================================

class NvidiaSeriesDetectionTest : public ::testing::Test {
protected:
    framegen::hardware::GPUInfo makeNvidiaGpu(const std::string& name, uint32_t deviceId = 0) {
        framegen::hardware::GPUInfo gpu;
        gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
        gpu.name = name;
        gpu.deviceId = deviceId;
        return gpu;
    }
};

TEST_F(NvidiaSeriesDetectionTest, RTXByName) {
    auto gpu = makeNvidiaGpu("NVIDIA GeForce RTX 3080");
    EXPECT_TRUE(framegen::hardware::isRTXSeries(gpu));
    EXPECT_FALSE(framegen::hardware::isGTXSeries(gpu));
    EXPECT_TRUE(framegen::hardware::supportsDLSS(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, RTX40SeriesByName) {
    auto gpu = makeNvidiaGpu("NVIDIA GeForce RTX 4090");
    EXPECT_TRUE(framegen::hardware::isRTXSeries(gpu));
    EXPECT_TRUE(framegen::hardware::supportsDLSS(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, RTXByDeviceId) {
    auto gpu = makeNvidiaGpu("NVIDIA Device", 0x2500);
    EXPECT_TRUE(framegen::hardware::isRTXSeries(gpu));

    gpu.deviceId = 0x2FFF;
    EXPECT_TRUE(framegen::hardware::isRTXSeries(gpu));

    gpu.deviceId = 0x2A00;
    EXPECT_TRUE(framegen::hardware::isRTXSeries(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, RTXDeviceIdBoundaryExclusive) {
    auto gpu = makeNvidiaGpu("NVIDIA Device", 0x24FF);
    EXPECT_FALSE(framegen::hardware::isRTXSeries(gpu));

    gpu.deviceId = 0x3000;
    EXPECT_FALSE(framegen::hardware::isRTXSeries(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, GTXByName) {
    auto gpu = makeNvidiaGpu("NVIDIA GeForce GTX 1080 Ti");
    EXPECT_TRUE(framegen::hardware::isGTXSeries(gpu));
    EXPECT_FALSE(framegen::hardware::isRTXSeries(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, GTX16SeriesByName) {
    auto gpu = makeNvidiaGpu("NVIDIA GeForce GTX 1660 Super");
    EXPECT_TRUE(framegen::hardware::isGTXSeries(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, GTXByDeviceId) {
    auto gpu = makeNvidiaGpu("NVIDIA Device", 0x1C00);
    EXPECT_TRUE(framegen::hardware::isGTXSeries(gpu));

    gpu.deviceId = 0x1FFF;
    EXPECT_TRUE(framegen::hardware::isGTXSeries(gpu));

    gpu.deviceId = 0x1D00;
    EXPECT_TRUE(framegen::hardware::isGTXSeries(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, GTXDeviceIdBoundaryExclusive) {
    auto gpu = makeNvidiaGpu("NVIDIA Device", 0x1BFF);
    EXPECT_FALSE(framegen::hardware::isGTXSeries(gpu));

    gpu.deviceId = 0x2000;
    EXPECT_FALSE(framegen::hardware::isGTXSeries(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, NonNvidiaReturnsFalse) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::AMD;
    gpu.name = "AMD Radeon RX 7900 XTX";
    EXPECT_FALSE(framegen::hardware::isRTXSeries(gpu));
    EXPECT_FALSE(framegen::hardware::isGTXSeries(gpu));
    EXPECT_FALSE(framegen::hardware::supportsDLSS(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, TensorCoreWithRayTracing) {
    auto gpu = makeNvidiaGpu("NVIDIA GeForce RTX 3080", 0x2500);
    gpu.capabilities.supportsRayTracing = true;
    EXPECT_TRUE(framegen::hardware::checkTensorCoreSupport(gpu));
}

TEST_F(NvidiaSeriesDetectionTest, TensorCoreWithoutRayTracing) {
    auto gpu = makeNvidiaGpu("NVIDIA GeForce RTX 3080");
    gpu.capabilities.supportsRayTracing = false;
    EXPECT_FALSE(framegen::hardware::checkTensorCoreSupport(gpu));
}

// ============================================================================
// NVIDIA FSR Compatibility Check
// ============================================================================

TEST(NvidiaFSRCompatibilityTest, CompatibleWithVulkan12) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
    gpu.capabilities.supportsVulkan12 = true;
    EXPECT_TRUE(framegen::hardware::checkNvidiaFSRCompatibility(gpu));
}

TEST(NvidiaFSRCompatibilityTest, NotCompatibleWithoutVulkan12) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
    gpu.capabilities.supportsVulkan12 = false;
    EXPECT_FALSE(framegen::hardware::checkNvidiaFSRCompatibility(gpu));
}

TEST(NvidiaFSRCompatibilityTest, NonNvidiaReturnsFalse) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::AMD;
    gpu.capabilities.supportsVulkan12 = true;
    EXPECT_FALSE(framegen::hardware::checkNvidiaFSRCompatibility(gpu));
}

// ============================================================================
// NVIDIA Driver Version Parsing
// ============================================================================

class NvidiaDriverVersionTest : public ::testing::Test {
protected:
    framegen::hardware::GPUInfo makeGpu(const std::string& driverVer) {
        framegen::hardware::GPUInfo gpu;
        gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
        gpu.driverVersion = driverVer;
        return gpu;
    }
};

TEST_F(NvidiaDriverVersionTest, RecentDriverPassesCheck) {
    // 536.67 >= 525.0
    auto gpu = makeGpu("536.67.0");
    EXPECT_TRUE(framegen::hardware::checkNvidiaDriverVersion(gpu, 525, 0));
}

TEST_F(NvidiaDriverVersionTest, OlderDriverFailsCheck) {
    // 472.12 < 525.0
    auto gpu = makeGpu("472.12.0");
    EXPECT_FALSE(framegen::hardware::checkNvidiaDriverVersion(gpu, 525, 0));
}

TEST_F(NvidiaDriverVersionTest, ExactMatch) {
    auto gpu = makeGpu("525.14.0");
    EXPECT_TRUE(framegen::hardware::checkNvidiaDriverVersion(gpu, 525, 14));
}

TEST_F(NvidiaDriverVersionTest, NewerPatchPasses) {
    auto gpu = makeGpu("525.14.7");
    EXPECT_TRUE(framegen::hardware::checkNvidiaDriverVersion(gpu, 525, 14));
}

// ============================================================================
// AMD Architecture Detection -- by Device ID
// ============================================================================

class AMDArchByNameTest : public ::testing::Test {
protected:
    framegen::hardware::GPUInfo makeAMD(const std::string& name, uint32_t deviceId = 0) {
        framegen::hardware::GPUInfo gpu;
        gpu.vendor = framegen::hardware::GPUVendor::AMD;
        gpu.name = name;
        gpu.deviceId = deviceId;
        return gpu;
    }
};

TEST_F(AMDArchByNameTest, RDNA4ByRange) {
    auto gpu = makeAMD("AMD Radeon RX 9000 Series", 0x7400);
    EXPECT_TRUE(framegen::hardware::isRDNA4(gpu));

    gpu.deviceId = 0x75FF;
    EXPECT_TRUE(framegen::hardware::isRDNA4(gpu));

    gpu.deviceId = 0x744C;
    EXPECT_TRUE(framegen::hardware::isRDNA4(gpu));
}

TEST_F(AMDArchByNameTest, RDNA4ByNameKeywords) {
    EXPECT_TRUE(framegen::hardware::isRDNA4(
        makeAMD("AMD Radeon RX 9070 XT")));
    EXPECT_TRUE(framegen::hardware::isRDNA4(
        makeAMD("AMD Radeon RX 9060")));
    EXPECT_TRUE(framegen::hardware::isRDNA4(
        makeAMD("AMD Radeon RX 9000 Series")));
    EXPECT_TRUE(framegen::hardware::isRDNA4(
        makeAMD("AMD Radeon RX 9100")));
    EXPECT_TRUE(framegen::hardware::isRDNA4(
        makeAMD("RDNA 4 GPU")));
    EXPECT_TRUE(framegen::hardware::isRDNA4(
        makeAMD("GPU RDNA4")));
}

TEST_F(AMDArchByNameTest, RDNA3ByRange) {
    auto gpu = makeAMD("AMD Radeon RX 7000 Series", 0x7000);
    EXPECT_TRUE(framegen::hardware::isRDNA3(gpu));

    gpu.deviceId = 0x73FF;
    EXPECT_TRUE(framegen::hardware::isRDNA3(gpu));

    gpu.deviceId = 0x7100;
    EXPECT_TRUE(framegen::hardware::isRDNA3(gpu));
}

TEST_F(AMDArchByNameTest, RDNA3ByNameKeywords) {
    EXPECT_TRUE(framegen::hardware::isRDNA3(
        makeAMD("AMD Radeon RX 7900 XTX")));
    EXPECT_TRUE(framegen::hardware::isRDNA3(
        makeAMD("AMD Radeon RX 7800 XT")));
    EXPECT_TRUE(framegen::hardware::isRDNA3(
        makeAMD("AMD Radeon RX 7700 XT")));
    EXPECT_TRUE(framegen::hardware::isRDNA3(
        makeAMD("AMD Radeon RX 7600")));
}

TEST_F(AMDArchByNameTest, RDNA2ByNameKeywords) {
    EXPECT_TRUE(framegen::hardware::isRDNA2(
        makeAMD("AMD Radeon RX 6900 XT")));
    EXPECT_TRUE(framegen::hardware::isRDNA2(
        makeAMD("AMD Radeon RX 6800")));
    EXPECT_TRUE(framegen::hardware::isRDNA2(
        makeAMD("AMD Radeon RX 6700 XT")));
    EXPECT_TRUE(framegen::hardware::isRDNA2(
        makeAMD("AMD Radeon RX 6600")));
    EXPECT_TRUE(framegen::hardware::isRDNA2(
        makeAMD("AMD Radeon RX 6500 XT")));
    EXPECT_TRUE(framegen::hardware::isRDNA2(
        makeAMD("AMD Radeon RX 6400")));
}

TEST_F(AMDArchByNameTest, RDNA1ByNameKeywords) {
    EXPECT_TRUE(framegen::hardware::isRDNA1(
        makeAMD("AMD Radeon RX 5700 XT")));
    EXPECT_TRUE(framegen::hardware::isRDNA1(
        makeAMD("AMD Radeon RX 5600 XT")));
    EXPECT_TRUE(framegen::hardware::isRDNA1(
        makeAMD("AMD Radeon RX 5500 XT")));
}

TEST_F(AMDArchByNameTest, VegaByNameKeywords) {
    EXPECT_TRUE(framegen::hardware::isVega(
        makeAMD("AMD Radeon RX Vega 64")));
    EXPECT_TRUE(framegen::hardware::isVega(
        makeAMD("AMD Radeon VII")));
    EXPECT_TRUE(framegen::hardware::isVega(
        makeAMD("AMD Radeon Vega Frontier Edition")));
}

TEST_F(AMDArchByNameTest, PolarisByNameKeywords) {
    EXPECT_TRUE(framegen::hardware::isPolaris(
        makeAMD("AMD Radeon RX 580")));
    EXPECT_TRUE(framegen::hardware::isPolaris(
        makeAMD("AMD Radeon RX 570")));
    EXPECT_TRUE(framegen::hardware::isPolaris(
        makeAMD("AMD Radeon RX 480")));
    EXPECT_TRUE(framegen::hardware::isPolaris(
        makeAMD("AMD Radeon RX 560")));
}

TEST_F(AMDArchByNameTest, NonAMDReturnsFalse) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
    gpu.name = "NVIDIA GeForce RTX 3080";
    EXPECT_FALSE(framegen::hardware::isRDNA4(gpu));
    EXPECT_FALSE(framegen::hardware::isRDNA3(gpu));
    EXPECT_FALSE(framegen::hardware::isRDNA2(gpu));
    EXPECT_FALSE(framegen::hardware::isRDNA1(gpu));
    EXPECT_FALSE(framegen::hardware::isVega(gpu));
    EXPECT_FALSE(framegen::hardware::isPolaris(gpu));
}

TEST_F(AMDArchByNameTest, RDNA4RangeDominatesRDNA3) {
    // 0x7400 is in RDNA4 range, must not be detected as RDNA3 even though
    // it also falls in a potential RDNA3 check
    auto gpu = makeAMD("AMD GPU", 0x7400);
    EXPECT_TRUE(framegen::hardware::isRDNA4(gpu));
    EXPECT_FALSE(framegen::hardware::isRDNA3(gpu));
}

TEST_F(AMDArchByNameTest, ParseArchitectureValues) {
    EXPECT_EQ(framegen::hardware::parseArchitecture(
        makeAMD("AMD Radeon RX 7900 XTX", 0x73BF)), 3u);  // RDNA3
    EXPECT_EQ(framegen::hardware::parseArchitecture(
        makeAMD("AMD Radeon RX 6800", 0x73BF)), 2u);  // RDNA2
    EXPECT_EQ(framegen::hardware::parseArchitecture(
        makeAMD("AMD Radeon RX 5700", 0x7310)), 1u);  // RDNA1
    EXPECT_EQ(framegen::hardware::parseArchitecture(
        makeAMD("AMD Radeon RX Vega", 0x687F)), 10u); // Vega
    EXPECT_EQ(framegen::hardware::parseArchitecture(
        makeAMD("AMD Radeon RX 580", 0x67DF)), 11u);  // Polaris
    EXPECT_EQ(framegen::hardware::parseArchitecture(
        makeAMD("Unknown GPU", 0xFFFF)), 0u);          // Unknown
}

// ============================================================================
// AMD FSR4 / FSR3 Support Checks
// ============================================================================

class AMDFSRSupportTest : public ::testing::Test {
protected:
    framegen::hardware::GPUInfo makeAMD(const std::string& name, uint32_t deviceId = 0) {
        framegen::hardware::GPUInfo gpu;
        gpu.vendor = framegen::hardware::GPUVendor::AMD;
        gpu.name = name;
        gpu.deviceId = deviceId;
        return gpu;
    }
};

TEST_F(AMDFSRSupportTest, RDNA4SupportsFSR4) {
    auto gpu = makeAMD("AMD Radeon RX 9070", 0x7400);
    EXPECT_TRUE(framegen::hardware::checkAMD_FSR4Support(gpu));
    EXPECT_TRUE(framegen::hardware::checkAMD_FSR3Support(gpu));
}

TEST_F(AMDFSRSupportTest, RDNA3WithFP8SupportsFSR4) {
    auto gpu = makeAMD("AMD Radeon RX 7900 XTX", 0x73BF);
    gpu.capabilities.supportsFP8 = true;
    EXPECT_TRUE(framegen::hardware::checkAMD_FSR4Support(gpu));
    EXPECT_TRUE(framegen::hardware::checkAMD_FSR3Support(gpu));
}

TEST_F(AMDFSRSupportTest, RDNA3WithoutFP8DoesNotSupportFSR4) {
    auto gpu = makeAMD("AMD Radeon RX 7900 XTX", 0x73BF);
    gpu.capabilities.supportsFP8 = false;
    EXPECT_FALSE(framegen::hardware::checkAMD_FSR4Support(gpu));
    EXPECT_TRUE(framegen::hardware::checkAMD_FSR3Support(gpu));
}

TEST_F(AMDFSRSupportTest, RDNA2SupportsFSR3NotFSR4) {
    auto gpu = makeAMD("AMD Radeon RX 6800", 0x73BF);
    EXPECT_FALSE(framegen::hardware::checkAMD_FSR4Support(gpu));
    EXPECT_TRUE(framegen::hardware::checkAMD_FSR3Support(gpu));
}

TEST_F(AMDFSRSupportTest, NonAMDReturnsFalseForFSR4) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
    EXPECT_FALSE(framegen::hardware::checkAMD_FSR4Support(gpu));
    EXPECT_FALSE(framegen::hardware::checkAMD_FSR3Support(gpu));
}

TEST_F(AMDFSRSupportTest, MatrixCoreOnlyOnRDNA3WithExtension) {
    auto gpu = makeAMD("AMD Radeon RX 7900 XTX", 0x73BF);
    gpu.capabilities.supportsMatrixCores = true;
    EXPECT_TRUE(framegen::hardware::checkAMD_MatrixCoreSupport(gpu));

    gpu.capabilities.supportsMatrixCores = false;
    EXPECT_FALSE(framegen::hardware::checkAMD_MatrixCoreSupport(gpu));
}

TEST_F(AMDFSRSupportTest, NoMatrixCoreOnRDNA2) {
    auto gpu = makeAMD("AMD Radeon RX 6800", 0x73BF);
    EXPECT_FALSE(framegen::hardware::checkAMD_MatrixCoreSupport(gpu));
}

// ============================================================================
// FSR Version Recommendation -- AMD GPUs
// ============================================================================

class FSRRecommendationAMDTest : public ::testing::Test {
protected:
    framegen::hardware::GPUInfo makeAMD(const std::string& name, uint32_t deviceId,
                                          uint64_t vram, bool vulkan12 = true) {
        framegen::hardware::GPUInfo gpu;
        gpu.vendor = framegen::hardware::GPUVendor::AMD;
        gpu.name = name;
        gpu.deviceId = deviceId;
        gpu.dedicatedVideoMemory = vram;
        gpu.capabilities.supportsVulkan12 = vulkan12;
        return gpu;
    }
};

TEST_F(FSRRecommendationAMDTest, RDNA4RecommendsFSR4) {
    auto gpu = makeAMD("AMD Radeon RX 9070", 0x7400, 16ULL * 1024 * 1024 * 1024);
    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_TRUE(gpu.recommendedFSR4);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR4);
    EXPECT_EQ(gpu.maxSupportedVersion, framegen::hardware::FSRVersion::FSR4);
}

TEST_F(FSRRecommendationAMDTest, RDNA3WithFP8AndVRAMRecommendsFSR4) {
    auto gpu = makeAMD("AMD Radeon RX 7900 XTX", 0x73BF, 16ULL * 1024 * 1024 * 1024);
    gpu.capabilities.supportsFP8 = true;
    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_TRUE(gpu.recommendedFSR4);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR4);
}

TEST_F(FSRRecommendationAMDTest, RDNA3WithoutFP8DoesNotGetFSR4) {
    auto gpu = makeAMD("AMD Radeon RX 7900 XTX", 0x73BF, 16ULL * 1024 * 1024 * 1024);
    gpu.capabilities.supportsFP8 = false;
    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_FALSE(gpu.recommendedFSR4);
    EXPECT_TRUE(gpu.recommendedFSR3);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR3);
    EXPECT_EQ(gpu.maxSupportedVersion, framegen::hardware::FSRVersion::FSR3);
}

TEST_F(FSRRecommendationAMDTest, RDNA2WithVRAMRecommendsFSR3) {
    auto gpu = makeAMD("AMD Radeon RX 6800", 0x73BF, 8ULL * 1024 * 1024 * 1024);
    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_FALSE(gpu.recommendedFSR4);
    EXPECT_TRUE(gpu.recommendedFSR3);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR3);
}

TEST_F(FSRRecommendationAMDTest, RDNA2WithoutEnoughVRAMFallsBackToFSR2) {
    auto gpu = makeAMD("AMD Radeon RX 6800", 0x73BF, 2ULL * 1024 * 1024 * 1024);
    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_FALSE(gpu.recommendedFSR3);
    EXPECT_TRUE(gpu.recommendedFSR2);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR2);
}

TEST_F(FSRRecommendationAMDTest, RDNA1RecommendsFSR2) {
    auto gpu = makeAMD("AMD Radeon RX 5700 XT", 0x7310, 8ULL * 1024 * 1024 * 1024);
    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_TRUE(gpu.recommendedFSR2);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR2);
}

TEST_F(FSRRecommendationAMDTest, InsufficientVRAMFallsToFSR1) {
    auto gpu = makeAMD("AMD Radeon RX 580", 0x67DF, 1ULL * 1024 * 1024 * 1024);
    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_TRUE(gpu.recommendedFSR1);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR1);
    EXPECT_EQ(gpu.maxSupportedVersion, framegen::hardware::FSRVersion::FSR1);
}

TEST_F(FSRRecommendationAMDTest, NoVulkan12CapsToFSR1) {
    auto gpu = makeAMD("AMD Radeon RX 9070", 0x7400, 16ULL * 1024 * 1024 * 1024, false);
    gpu.capabilities.supportsVulkan12 = false;
    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR1);
    EXPECT_EQ(gpu.maxSupportedVersion, framegen::hardware::FSRVersion::FSR1);
}

// ============================================================================
// FSR Version Recommendation -- NVIDIA GPUs
// ============================================================================

TEST(FSRRecommendationNvidiaTest, RTXWithFP8AndVRAMSupportsFSR4) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
    gpu.name = "NVIDIA GeForce RTX 4090";
    gpu.deviceId = 0x2500;
    gpu.dedicatedVideoMemory = 16ULL * 1024 * 1024 * 1024;
    gpu.capabilities.supportsFP8 = true;
    gpu.capabilities.supportsVulkan12 = true;

    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_TRUE(gpu.recommendedFSR4);
    // RTX recommends FSR3 even when FSR4 is supported
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR3);
    EXPECT_EQ(gpu.maxSupportedVersion, framegen::hardware::FSRVersion::FSR4);
}

TEST(FSRRecommendationNvidiaTest, RTXWithSufficientVRAMRecommendsFSR3) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
    gpu.name = "NVIDIA GeForce RTX 3080";
    gpu.deviceId = 0x2500;
    gpu.dedicatedVideoMemory = 10ULL * 1024 * 1024 * 1024;
    gpu.capabilities.supportsVulkan12 = true;

    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_TRUE(gpu.recommendedFSR3);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR3);
}

TEST(FSRRecommendationNvidiaTest, RTXWithLowVRAMFallsBack) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
    gpu.name = "NVIDIA GeForce RTX 2060";
    gpu.deviceId = 0x2500;
    gpu.dedicatedVideoMemory = 3ULL * 1024 * 1024 * 1024;
    gpu.capabilities.supportsVulkan12 = true;

    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_FALSE(gpu.recommendedFSR3);
    EXPECT_TRUE(gpu.recommendedFSR2);
}

TEST(FSRRecommendationNvidiaTest, GTXWithVRAMRecommendsFSR2) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::NVIDIA;
    gpu.name = "NVIDIA GeForce GTX 1080 Ti";
    gpu.deviceId = 0x1C00;
    gpu.dedicatedVideoMemory = 11ULL * 1024 * 1024 * 1024;
    gpu.capabilities.supportsVulkan12 = true;

    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR2);
    EXPECT_EQ(gpu.maxSupportedVersion, framegen::hardware::FSRVersion::FSR2);
}

// ============================================================================
// FSR Version Recommendation -- Intel GPUs
// ============================================================================

TEST(FSRRecommendationIntelTest, Vulkan12WithVRAMRecommendsFSR2) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::Intel;
    gpu.name = "Intel(R) Arc A770";
    gpu.dedicatedVideoMemory = 8ULL * 1024 * 1024 * 1024;
    gpu.capabilities.supportsVulkan12 = true;

    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_TRUE(gpu.recommendedFSR2);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR2);
}

TEST(FSRRecommendationIntelTest, WithoutVulkan12FallsToFSR1) {
    framegen::hardware::GPUInfo gpu;
    gpu.vendor = framegen::hardware::GPUVendor::Intel;
    gpu.name = "Intel(R) UHD Graphics 630";
    gpu.dedicatedVideoMemory = 2ULL * 1024 * 1024 * 1024;
    gpu.capabilities.supportsVulkan12 = false;

    framegen::hardware::determineRecommendedVersion(gpu);
    EXPECT_EQ(gpu.recommendedVersion, framegen::hardware::FSRVersion::FSR1);
}

// ============================================================================
// FSR Version Support Query
// ============================================================================

TEST(IsFSRVersionSupportedTest, FSR1AlwaysSupported) {
    framegen::hardware::GPUInfo gpu;
    EXPECT_TRUE(framegen::hardware::isFSRVersionSupported(
        gpu, framegen::hardware::FSRVersion::FSR1));
}

TEST(IsFSRVersionSupportedTest, FSR2WhenRecommended) {
    framegen::hardware::GPUInfo gpu;
    gpu.recommendedFSR2 = true;
    EXPECT_TRUE(framegen::hardware::isFSRVersionSupported(
        gpu, framegen::hardware::FSRVersion::FSR2));
}

TEST(IsFSRVersionSupportedTest, FSR2NotWhenOnlyFSR1) {
    framegen::hardware::GPUInfo gpu;
    gpu.recommendedFSR1 = true;
    EXPECT_FALSE(framegen::hardware::isFSRVersionSupported(
        gpu, framegen::hardware::FSRVersion::FSR2));
}

TEST(IsFSRVersionSupportedTest, FSR3RequiresRecommendedFSR3or4) {
    framegen::hardware::GPUInfo gpu;
    gpu.recommendedFSR3 = true;
    EXPECT_TRUE(framegen::hardware::isFSRVersionSupported(
        gpu, framegen::hardware::FSRVersion::FSR3));

    gpu.recommendedFSR3 = false;
    gpu.recommendedFSR4 = true;
    EXPECT_TRUE(framegen::hardware::isFSRVersionSupported(
        gpu, framegen::hardware::FSRVersion::FSR3));

    gpu.recommendedFSR4 = false;
    EXPECT_FALSE(framegen::hardware::isFSRVersionSupported(
        gpu, framegen::hardware::FSRVersion::FSR3));
}

TEST(IsFSRVersionSupportedTest, FSR4OnlyWhenRecommended) {
    framegen::hardware::GPUInfo gpu;
    gpu.recommendedFSR4 = true;
    EXPECT_TRUE(framegen::hardware::isFSRVersionSupported(
        gpu, framegen::hardware::FSRVersion::FSR4));

    gpu.recommendedFSR4 = false;
    EXPECT_FALSE(framegen::hardware::isFSRVersionSupported(
        gpu, framegen::hardware::FSRVersion::FSR4));
}

// ============================================================================
// FSR4 Hardware Tier Detection (fsr4::vulkan::detectFSR4Support)
// ============================================================================

class FSR4TierDetectionTest : public ::testing::Test {
protected:
    // Vulkan 1.2 = (1 << 22) | (2 << 12) = 0x419000
    static constexpr uint32_t VK_1_2 = 0x419000;
    // Standard Vulkan version encoding: major(7) << 22 | minor(10) << 12.
    // The previous values 0x418000/0x410000 encoded minor=24/16, which the
    // detector read as Vulkan 1.24/1.16 (>= 1.2) and skipped the FALLBACK tier.
    static constexpr uint32_t VK_1_1 = 0x401000;
    static constexpr uint32_t VK_1_0 = 0x400000;
};

TEST_F(FSR4TierDetectionTest, RDNA4NativeTier) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x1002, 0x7400, "AMD Radeon RX 9070", VK_1_2,
        true, true, true);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::RDNA4_NATIVE);
    EXPECT_TRUE(info.supportsFP8);
    EXPECT_TRUE(info.supportsInt8);
    EXPECT_EQ(info.vendorName, "AMD");
}

TEST_F(FSR4TierDetectionTest, RDNA4MaxDeviceId) {
    // Max device ID for RDNA4 range (0x77FF)
    auto info = fsr4::vulkan::detectFSR4Support(
        0x1002, 0x77FF, "AMD Radeon RX 9000", VK_1_2,
        true, true, false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::RDNA4_NATIVE);
    EXPECT_TRUE(info.supportsFP8);
}

TEST_F(FSR4TierDetectionTest, RDNA4MidRangeDeviceId) {
    // Mid-range within RDNA4 range 0x7400-0x77FF
    auto info = fsr4::vulkan::detectFSR4Support(
        0x1002, 0x75A0, "AMD Radeon RX 9060", VK_1_2,
        true, true, false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::RDNA4_NATIVE);
}

TEST_F(FSR4TierDetectionTest, RDNA3SimulatedTier) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x1002, 0x73BF, "AMD Radeon RX 7900 XTX", VK_1_2,
        true,  // Float16 supported
        false, // Int8 detected through Float16 path
        false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::RDNA3_SIMULATED);
    EXPECT_FALSE(info.supportsFP8);
    // RDNA3: Int8 = supportsFloat16 (which is true)
    EXPECT_TRUE(info.supportsInt8);
}

TEST_F(FSR4TierDetectionTest, RDNA3NoFloat16MeansNoInt8) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x1002, 0x73BF, "AMD Radeon RX 7900 XTX", VK_1_2,
        false, // Float16 NOT supported
        false,
        false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::RDNA3_SIMULATED);
    EXPECT_FALSE(info.supportsFP8);
    // RDNA3: Int8 = supportsFloat16 (which is false)
    EXPECT_FALSE(info.supportsInt8);
}

TEST_F(FSR4TierDetectionTest, AMDGenericComputeTier) {
    // AMD GPU but not RDNA3 or RDNA4
    auto info = fsr4::vulkan::detectFSR4Support(
        0x1002, 0x67DF, "AMD Radeon RX 580", VK_1_2,
        false, false, false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::GENERIC_COMPUTE);
    EXPECT_FALSE(info.supportsFP8);
}

TEST_F(FSR4TierDetectionTest, NonAMDGenericComputeTier) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x10DE, 0x2500, "NVIDIA GeForce RTX 3080", VK_1_2,
        true, true, false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::GENERIC_COMPUTE);
    EXPECT_EQ(info.vendorName, "NVIDIA");
}

TEST_F(FSR4TierDetectionTest, IntelGenericComputeTier) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x8086, 0x56A0, "Intel(R) Arc A770", VK_1_2,
        true, true, false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::GENERIC_COMPUTE);
    EXPECT_EQ(info.vendorName, "Intel");
}

TEST_F(FSR4TierDetectionTest, FallbackWhenNoVulkan12) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x1002, 0x73BF, "AMD Radeon RX 7900 XTX", VK_1_1,
        true, true, false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::FALLBACK);
    EXPECT_FALSE(info.supportsVulkan12);
}

TEST_F(FSR4TierDetectionTest, FallbackWithVulkan10) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x10DE, 0x1000, "NVIDIA GeForce GTX 750 Ti", VK_1_0,
        false, false, false);
    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::FALLBACK);
}

// ============================================================================
// FSR4 Config Generation
// ============================================================================

class FSR4ConfigTest : public ::testing::Test {
protected:
    fsr4::vulkan::FSRHardwareInfo makeInfo(fsr4::vulkan::FSRHardwareTier tier) {
        fsr4::vulkan::FSRHardwareInfo info;
        info.tier = tier;
        return info;
    }
};

TEST_F(FSR4ConfigTest, RDNA4NativeConfig) {
    auto config = fsr4::vulkan::configureFSRBasedOnHardware(
        makeInfo(fsr4::vulkan::FSRHardwareTier::RDNA4_NATIVE));
    EXPECT_EQ(config.version, fsr4::vulkan::FSRVersion::FSR_4_0);
    EXPECT_EQ(config.qualityMode, fsr4::vulkan::QualityMode::QUALITY);
    EXPECT_FLOAT_EQ(config.maxInferenceTimeMs, 4.0f);
    EXPECT_TRUE(config.useFP8Model);
}

TEST_F(FSR4ConfigTest, RDNA3SimulatedConfig) {
    auto config = fsr4::vulkan::configureFSRBasedOnHardware(
        makeInfo(fsr4::vulkan::FSRHardwareTier::RDNA3_SIMULATED));
    EXPECT_EQ(config.version, fsr4::vulkan::FSRVersion::FSR_4_0);
    EXPECT_EQ(config.qualityMode, fsr4::vulkan::QualityMode::BALANCED);
    EXPECT_FLOAT_EQ(config.maxInferenceTimeMs, 8.0f);
    EXPECT_FALSE(config.useFP8Model);
}

TEST_F(FSR4ConfigTest, GenericComputeConfig) {
    auto config = fsr4::vulkan::configureFSRBasedOnHardware(
        makeInfo(fsr4::vulkan::FSRHardwareTier::GENERIC_COMPUTE));
    EXPECT_EQ(config.version, fsr4::vulkan::FSRVersion::FSR_3_1);
    EXPECT_EQ(config.qualityMode, fsr4::vulkan::QualityMode::QUALITY);
    EXPECT_FLOAT_EQ(config.maxInferenceTimeMs, 6.0f);
    EXPECT_FALSE(config.useFP8Model);
}

TEST_F(FSR4ConfigTest, FallbackConfig) {
    auto config = fsr4::vulkan::configureFSRBasedOnHardware(
        makeInfo(fsr4::vulkan::FSRHardwareTier::FALLBACK));
    EXPECT_EQ(config.version, fsr4::vulkan::FSRVersion::FSR_3_1);
    EXPECT_EQ(config.qualityMode, fsr4::vulkan::QualityMode::PERFORMANCE);
    EXPECT_FLOAT_EQ(config.maxInferenceTimeMs, 5.0f);
    EXPECT_FALSE(config.useFP8Model);
}

// ============================================================================
// Tier Names
// ============================================================================

TEST(GetTierNameTest, RDNA4Native) {
    EXPECT_STREQ(fsr4::vulkan::getTierName(
        fsr4::vulkan::FSRHardwareTier::RDNA4_NATIVE), "RDNA4 Native");
}

TEST(GetTierNameTest, RDNA3Simulated) {
    EXPECT_STREQ(fsr4::vulkan::getTierName(
        fsr4::vulkan::FSRHardwareTier::RDNA3_SIMULATED), "RDNA3 Simulated");
}

TEST(GetTierNameTest, GenericCompute) {
    EXPECT_STREQ(fsr4::vulkan::getTierName(
        fsr4::vulkan::FSRHardwareTier::GENERIC_COMPUTE), "Generic Compute");
}

TEST(GetTierNameTest, Fallback) {
    EXPECT_STREQ(fsr4::vulkan::getTierName(
        fsr4::vulkan::FSRHardwareTier::FALLBACK), "Fallback (FSR 3.1)");
}

// ============================================================================
// Recommended Quality per Tier
// ============================================================================

TEST(GetRecommendedQualityTest, RDNA4NativeQuality) {
    EXPECT_EQ(fsr4::vulkan::getRecommendedQuality(
        fsr4::vulkan::FSRHardwareTier::RDNA4_NATIVE),
        fsr4::vulkan::QualityMode::QUALITY);
}

TEST(GetRecommendedQualityTest, RDNA3SimulatedBalanced) {
    EXPECT_EQ(fsr4::vulkan::getRecommendedQuality(
        fsr4::vulkan::FSRHardwareTier::RDNA3_SIMULATED),
        fsr4::vulkan::QualityMode::BALANCED);
}

TEST(GetRecommendedQualityTest, GenericComputeQuality) {
    EXPECT_EQ(fsr4::vulkan::getRecommendedQuality(
        fsr4::vulkan::FSRHardwareTier::GENERIC_COMPUTE),
        fsr4::vulkan::QualityMode::QUALITY);
}

TEST(GetRecommendedQualityTest, FallbackPerformance) {
    EXPECT_EQ(fsr4::vulkan::getRecommendedQuality(
        fsr4::vulkan::FSRHardwareTier::FALLBACK),
        fsr4::vulkan::QualityMode::PERFORMANCE);
}

// ============================================================================
// Fallback Check (shouldFallbackToFSR31)
// ============================================================================

class FallbackToFSR31Test : public ::testing::Test {
protected:
    fsr4::vulkan::FSRHardwareInfo makeInfo(bool vulkan12, bool int8, bool float16,
                                             fsr4::vulkan::FSRHardwareTier tier =
                                                 fsr4::vulkan::FSRHardwareTier::GENERIC_COMPUTE) {
        fsr4::vulkan::FSRHardwareInfo info;
        info.tier = tier;
        info.supportsVulkan12 = vulkan12;
        info.supportsInt8 = int8;
        info.supportsFloat16 = float16;
        return info;
    }
};

TEST_F(FallbackToFSR31Test, FallbackTierReturnsTrue) {
    auto info = makeInfo(true, true, true, fsr4::vulkan::FSRHardwareTier::FALLBACK);
    EXPECT_TRUE(fsr4::vulkan::shouldFallbackToFSR31(info));
}

TEST_F(FallbackToFSR31Test, NoVulkan12ReturnsTrue) {
    auto info = makeInfo(false, true, true);
    EXPECT_TRUE(fsr4::vulkan::shouldFallbackToFSR31(info));
}

TEST_F(FallbackToFSR31Test, NoInt8NoFloat16ReturnsTrue) {
    auto info = makeInfo(true, false, false);
    EXPECT_TRUE(fsr4::vulkan::shouldFallbackToFSR31(info));
}

TEST_F(FallbackToFSR31Test, Int8OnlyNoFallback) {
    auto info = makeInfo(true, true, false);
    EXPECT_FALSE(fsr4::vulkan::shouldFallbackToFSR31(info));
}

TEST_F(FallbackToFSR31Test, Float16OnlyNoFallback) {
    auto info = makeInfo(true, false, true);
    EXPECT_FALSE(fsr4::vulkan::shouldFallbackToFSR31(info));
}

TEST_F(FallbackToFSR31Test, FullSupportNoFallback) {
    auto info = makeInfo(true, true, true);
    EXPECT_FALSE(fsr4::vulkan::shouldFallbackToFSR31(info));
}

TEST_F(FallbackToFSR31Test, RDNA4NativeNoFallback) {
    fsr4::vulkan::FSRHardwareInfo info;
    info.tier = fsr4::vulkan::FSRHardwareTier::RDNA4_NATIVE;
    info.supportsVulkan12 = true;
    info.supportsInt8 = true;
    info.supportsFloat16 = true;
    EXPECT_FALSE(fsr4::vulkan::shouldFallbackToFSR31(info));
}

// ============================================================================
// Integration: Detect hardware -> configure
// ============================================================================

TEST(IntegrationDetectAndConfigureTest, RDNA4FullPipeline) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x1002, 0x7400, "AMD Radeon RX 9070 XT", 0x419000,
        true, true, true);

    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::RDNA4_NATIVE);
    EXPECT_STREQ(fsr4::vulkan::getTierName(info.tier), "RDNA4 Native");
    EXPECT_FALSE(fsr4::vulkan::shouldFallbackToFSR31(info));

    auto config = fsr4::vulkan::configureFSRBasedOnHardware(info);
    EXPECT_EQ(config.version, fsr4::vulkan::FSRVersion::FSR_4_0);
    EXPECT_TRUE(config.useFP8Model);
    EXPECT_FLOAT_EQ(config.maxInferenceTimeMs, 4.0f);
}

TEST(IntegrationDetectAndConfigureTest, FallbackFullPipeline) {
    auto info = fsr4::vulkan::detectFSR4Support(
        0x10DE, 0x1000, "NVIDIA GeForce GT 710", 0x400000,  // Vulkan 1.0
        false, false, false);

    EXPECT_EQ(info.tier, fsr4::vulkan::FSRHardwareTier::FALLBACK);
    EXPECT_STREQ(fsr4::vulkan::getTierName(info.tier), "Fallback (FSR 3.1)");
    EXPECT_TRUE(fsr4::vulkan::shouldFallbackToFSR31(info));

    auto config = fsr4::vulkan::configureFSRBasedOnHardware(info);
    EXPECT_EQ(config.version, fsr4::vulkan::FSRVersion::FSR_3_1);
    EXPECT_FALSE(config.useFP8Model);
    EXPECT_EQ(config.qualityMode, fsr4::vulkan::QualityMode::PERFORMANCE);
}

}  // namespace