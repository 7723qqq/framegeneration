// fsr3_hardware_detection_test.cpp
// Unit tests for GPU architecture detection functions.
// Tests device ID mapping to capability support for NVIDIA, AMD, and Intel GPUs,
// vendor name resolution, and version fallback logic.
//
// Pure-logic: no JNI, no Vulkan, no GL runtime deps.
// Forward-declares the helper functions to avoid pulling in fsr3_hardware_detection.h
// (which would bring Vulkan headers). The actual implementation is provided by
// fsr3_hardware_detection_test_impl.cpp -- a lightweight standalone copy
// of the production architecture detection functions.

#include <gtest/gtest.h>
#include <cstdint>
#include <cstring>

// ============================================================================
// Forward declarations -- functions under test
// ============================================================================
namespace fsr3 {
namespace hardware_test {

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

void DetectNVIDIAArchitecture(uint32_t deviceId, HardwareCapabilities* caps);
void DetectAMDArchitecture(uint32_t deviceId, HardwareCapabilities* caps);
void DetectIntelGPU(uint32_t deviceId, HardwareCapabilities* caps);
const char* GetVendorName(uint32_t vendorId);
int GetFallbackVersion(int requestedVersion,
                       bool supportsFSR1, bool supportsFSR2,
                       bool supportsFSR3, bool supportsFSR4);

}  // namespace hardware_test
}  // namespace fsr3

namespace {

using Caps = fsr3::hardware_test::HardwareCapabilities;

// ============================================================================
// Helper: default caps for each test
// ============================================================================

static Caps makeDefaultCaps() {
    Caps caps = {};
    caps.vendorId = 0;
    caps.deviceId = 0;
    caps.vramMB = 0;
    caps.isDiscreteGPU = false;
    caps.supportsFP8 = false;
    caps.supportsFSR4 = false;
    caps.supportsFSR3 = false;
    caps.supportsFSR2 = false;
    caps.supportsFSR1 = false;
    caps.recommendedVersion = 0;
    caps.gpuName[0] = '\0';
    caps.detectionFailed = false;
    return caps;
}

// ============================================================================
// GetVendorName
// ============================================================================

TEST(GetVendorNameTest, AMDReturnsAMD) {
    EXPECT_STREQ(fsr3::hardware_test::GetVendorName(0x1002), "AMD");
}

TEST(GetVendorNameTest, NVIDIAReturnsNVIDIA) {
    EXPECT_STREQ(fsr3::hardware_test::GetVendorName(0x10DE), "NVIDIA");
}

TEST(GetVendorNameTest, IntelReturnsIntel) {
    EXPECT_STREQ(fsr3::hardware_test::GetVendorName(0x8086), "Intel");
}

TEST(GetVendorNameTest, UnknownVendorReturnsUnknown) {
    EXPECT_STREQ(fsr3::hardware_test::GetVendorName(0x0000), "Unknown");
    EXPECT_STREQ(fsr3::hardware_test::GetVendorName(0x1234), "Unknown");
    EXPECT_STREQ(fsr3::hardware_test::GetVendorName(0xFFFF), "Unknown");
}

// ============================================================================
// DetectNVIDIAArchitecture - Ada Lovelace (RTX 4000 series)
// ============================================================================

TEST(NvidiaArchitectureTest, AdaLowerBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x2680, &caps);
    EXPECT_TRUE(caps.supportsFP8);
    EXPECT_TRUE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 4);
}

TEST(NvidiaArchitectureTest, AdaUpperBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x27FF, &caps);
    EXPECT_TRUE(caps.supportsFP8);
    EXPECT_TRUE(caps.supportsFSR4);
    EXPECT_EQ(caps.recommendedVersion, 4);
}

TEST(NvidiaArchitectureTest, AdaMidRange) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x2700, &caps);
    EXPECT_TRUE(caps.supportsFP8);
    EXPECT_TRUE(caps.supportsFSR4);
    EXPECT_EQ(caps.recommendedVersion, 4);
}

TEST(NvidiaArchitectureTest, AdaJustBelowBoundaryNotAda) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x267F, &caps);
    // 0x267F is Ampere or older, not Ada
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
}

// ============================================================================
// DetectNVIDIAArchitecture - Ampere (RTX 3000 series)
// ============================================================================

TEST(NvidiaArchitectureTest, AmpereLowest) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x2200, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(NvidiaArchitectureTest, AmpereHighest) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x267F, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(NvidiaArchitectureTest, AmpereMidRange) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x2400, &caps);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

// ============================================================================
// DetectNVIDIAArchitecture - Turing (RTX 2000 series)
// ============================================================================

TEST(NvidiaArchitectureTest, TuringLowest) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x1E00, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(NvidiaArchitectureTest, TuringHighest) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x21FF, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(NvidiaArchitectureTest, TuringMidRange) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x1F00, &caps);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

// ============================================================================
// DetectNVIDIAArchitecture - Older NVIDIA (pre-Turing)
// ============================================================================

TEST(NvidiaArchitectureTest, OlderNvidiaNoFSR3) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x1D00, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 1);
}

TEST(NvidiaArchitectureTest, MaxwellNoFSR3) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x1300, &caps);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 1);
}

TEST(NvidiaArchitectureTest, ZeroDeviceId) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x0000, &caps);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 1);
}

// ============================================================================
// DetectAMDArchitecture - RDNA4 (RX 9000 series)
// ============================================================================

TEST(AmdArchitectureTest, RDNA4LowerBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x9400, &caps);
    EXPECT_TRUE(caps.supportsFP8);
    EXPECT_TRUE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 4);
}

TEST(AmdArchitectureTest, RDNA4UpperBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x97FF, &caps);
    EXPECT_TRUE(caps.supportsFP8);
    EXPECT_TRUE(caps.supportsFSR4);
    EXPECT_EQ(caps.recommendedVersion, 4);
}

TEST(AmdArchitectureTest, RDNA4MidRange) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x9600, &caps);
    EXPECT_TRUE(caps.supportsFP8);
    EXPECT_TRUE(caps.supportsFSR4);
    EXPECT_EQ(caps.recommendedVersion, 4);
}

// ============================================================================
// DetectAMDArchitecture - RDNA3 (RX 7000 series)
// ============================================================================

TEST(AmdArchitectureTest, RDNA3LowerBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x7400, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(AmdArchitectureTest, RDNA3UpperBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x7FFF, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(AmdArchitectureTest, RDNA3MidRange) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x7800, &caps);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

// ============================================================================
// DetectAMDArchitecture - RDNA1 (RX 5000 series) - checked before RDNA2
// ============================================================================

TEST(AmdArchitectureTest, RDNA1LowerBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x6700, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 2);
}

TEST(AmdArchitectureTest, RDNA1UpperBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x68FF, &caps);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_EQ(caps.recommendedVersion, 2);
}

// ============================================================================
// DetectAMDArchitecture - RDNA2 (RX 6000 series) - multiple ranges
// ============================================================================

TEST(AmdArchitectureTest, RDNA2PrimaryRange) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x6600, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(AmdArchitectureTest, RDNA2PrimaryUpper) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x66FF, &caps);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(AmdArchitectureTest, RDNA2AltRangeLow) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x6900, &caps);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(AmdArchitectureTest, RDNA2AltRangeHigh) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x72FF, &caps);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

// RDNA1 range (0x6700-0x68FF) must be checked before RDNA2 alt range (0x6900-0x72FF)
// to avoid misclassification. Verify that 0x6700 is RDNA1, not RDNA2.
TEST(AmdArchitectureTest, RDNA1TakesPriorityOverRDNA2) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x6700, &caps);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_EQ(caps.recommendedVersion, 2);
}

// ============================================================================
// DetectAMDArchitecture - Older AMD
// ============================================================================

TEST(AmdArchitectureTest, OlderAMDNoFSR3) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x6500, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 1);
}

TEST(AmdArchitectureTest, OlderAMDZeroDeviceId) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x0000, &caps);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 1);
}

// ============================================================================
// DetectIntelGPU - Arc (Xe-HPG)
// ============================================================================

TEST(IntelArchitectureTest, ArcLowerBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectIntelGPU(0x5600, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(IntelArchitectureTest, ArcUpperBoundary) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectIntelGPU(0x56FF, &caps);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

TEST(IntelArchitectureTest, ArcMidRange) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectIntelGPU(0x5680, &caps);
    EXPECT_TRUE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 3);
}

// ============================================================================
// DetectIntelGPU - Non-Arc (older Intel)
// ============================================================================

TEST(IntelArchitectureTest, OlderIntelNoFSR3) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectIntelGPU(0x5500, &caps);
    EXPECT_FALSE(caps.supportsFP8);
    EXPECT_FALSE(caps.supportsFSR4);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_EQ(caps.recommendedVersion, 2);
}

TEST(IntelArchitectureTest, OlderIntelZeroDeviceId) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectIntelGPU(0x0000, &caps);
    EXPECT_FALSE(caps.supportsFSR3);
    EXPECT_EQ(caps.recommendedVersion, 2);
}

TEST(IntelArchitectureTest, IntelAlwaysSupportsFSR1AndFSR2) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectIntelGPU(0x9999, &caps);
    EXPECT_TRUE(caps.supportsFSR1);
    EXPECT_TRUE(caps.supportsFSR2);
    EXPECT_FALSE(caps.supportsFSR3);
}

// ============================================================================
// GetFallbackVersion
// ============================================================================

TEST(GetFallbackVersionTest, RequestFSR4SupportedReturns4) {
    int result = fsr3::hardware_test::GetFallbackVersion(4, true, true, true, true);
    EXPECT_EQ(result, 4);
}

TEST(GetFallbackVersionTest, RequestFSR4NotSupportedFallsBackTo3) {
    int result = fsr3::hardware_test::GetFallbackVersion(4, true, true, true, false);
    EXPECT_EQ(result, 3);
}

TEST(GetFallbackVersionTest, CascadeDownToFSR2) {
    int result = fsr3::hardware_test::GetFallbackVersion(4, true, true, false, false);
    EXPECT_EQ(result, 2);
}

TEST(GetFallbackVersionTest, OnlyFSR1Supported) {
    int result = fsr3::hardware_test::GetFallbackVersion(4, true, false, false, false);
    EXPECT_EQ(result, 1);
}

TEST(GetFallbackVersionTest, NothingSupportedReturns1) {
    int result = fsr3::hardware_test::GetFallbackVersion(4, false, false, false, false);
    EXPECT_EQ(result, 1);
}

TEST(GetFallbackVersionTest, RequestFSR3SupportedReturns3) {
    int result = fsr3::hardware_test::GetFallbackVersion(3, true, true, true, false);
    EXPECT_EQ(result, 3);
}

TEST(GetFallbackVersionTest, RequestFSR3DownTo2) {
    int result = fsr3::hardware_test::GetFallbackVersion(3, true, true, false, false);
    EXPECT_EQ(result, 2);
}

TEST(GetFallbackVersionTest, RequestFSR2DownTo1) {
    int result = fsr3::hardware_test::GetFallbackVersion(2, true, true, false, false);
    EXPECT_EQ(result, 2);
}

TEST(GetFallbackVersionTest, RequestFSR2NotSupported) {
    int result = fsr3::hardware_test::GetFallbackVersion(2, true, false, false, false);
    EXPECT_EQ(result, 1);
}

TEST(GetFallbackVersionTest, RequestFSR1Returns1) {
    int result = fsr3::hardware_test::GetFallbackVersion(1, true, false, false, false);
    EXPECT_EQ(result, 1);
}

TEST(GetFallbackVersionTest, RequestVersion0Returns1) {
    // Even version 0 should fall back to 1
    int result = fsr3::hardware_test::GetFallbackVersion(0, true, false, false, false);
    EXPECT_EQ(result, 1);
}

TEST(GetFallbackVersionTest, RequestVersionNegativeReturns1) {
    int result = fsr3::hardware_test::GetFallbackVersion(-1, true, false, false, false);
    EXPECT_EQ(result, 1);
}

// ============================================================================
// End-to-end: NVIDIA Ada detection -> GetFallbackVersion consistency
// ============================================================================

TEST(HardwareIntegrationTest, AdaDetectThenFallback) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x2700, &caps);
    EXPECT_EQ(caps.recommendedVersion, 4);

    int fallback = fsr3::hardware_test::GetFallbackVersion(
        4, caps.supportsFSR1, caps.supportsFSR2, caps.supportsFSR3, caps.supportsFSR4);
    EXPECT_EQ(fallback, 4);
}

TEST(HardwareIntegrationTest, AmpereDetectThenFallbackTo3) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x2400, &caps);
    EXPECT_EQ(caps.recommendedVersion, 3);

    int fallback = fsr3::hardware_test::GetFallbackVersion(
        4, caps.supportsFSR1, caps.supportsFSR2, caps.supportsFSR3, caps.supportsFSR4);
    EXPECT_EQ(fallback, 3);
}

TEST(HardwareIntegrationTest, OlderNvidiaDetectThenFallbackTo2) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectNVIDIAArchitecture(0x1D00, &caps);
    EXPECT_EQ(caps.recommendedVersion, 1);

    // Production nativeGetFallbackVersion walks down from the requested
    // version and returns the highest supported one. Pascal reports FSR2
    // support, so requesting 4 falls back to 2 (recommendedVersion is only
    // the initial suggestion, not a cap on the fallback walk).
    int fallback = fsr3::hardware_test::GetFallbackVersion(
        4, caps.supportsFSR1, caps.supportsFSR2, caps.supportsFSR3, caps.supportsFSR4);
    EXPECT_EQ(fallback, 2);
}

TEST(HardwareIntegrationTest, RDNA4DetectThenFallback) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x9600, &caps);
    EXPECT_EQ(caps.recommendedVersion, 4);

    int fallback = fsr3::hardware_test::GetFallbackVersion(
        4, caps.supportsFSR1, caps.supportsFSR2, caps.supportsFSR3, caps.supportsFSR4);
    EXPECT_EQ(fallback, 4);
}

TEST(HardwareIntegrationTest, RDNA1DetectThenFallbackTo2) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectAMDArchitecture(0x6700, &caps);
    EXPECT_EQ(caps.recommendedVersion, 2);

    int fallback = fsr3::hardware_test::GetFallbackVersion(
        4, caps.supportsFSR1, caps.supportsFSR2, caps.supportsFSR3, caps.supportsFSR4);
    EXPECT_EQ(fallback, 2);
}

TEST(HardwareIntegrationTest, IntelArcDetectThenFallback) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectIntelGPU(0x5680, &caps);
    EXPECT_EQ(caps.recommendedVersion, 3);

    int fallback = fsr3::hardware_test::GetFallbackVersion(
        4, caps.supportsFSR1, caps.supportsFSR2, caps.supportsFSR3, caps.supportsFSR4);
    EXPECT_EQ(fallback, 3);
}

TEST(HardwareIntegrationTest, OlderIntelDetectThenFallbackTo2) {
    Caps caps = makeDefaultCaps();
    fsr3::hardware_test::DetectIntelGPU(0x5500, &caps);
    EXPECT_EQ(caps.recommendedVersion, 2);

    int fallback = fsr3::hardware_test::GetFallbackVersion(
        4, caps.supportsFSR1, caps.supportsFSR2, caps.supportsFSR3, caps.supportsFSR4);
    EXPECT_EQ(fallback, 2);
}

}  // namespace