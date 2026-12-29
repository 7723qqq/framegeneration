// fsr4_flags_test.cpp
// Unit tests for FSR4 Flags enum operations.
// Tests individual flag values, operator| and operator& combinations,
// default flag values in structs, and QualityMode enum semantics.
//
// Pure-logic: no JNI, no Vulkan, no GL runtime deps.
// Forward-declares the helper functions to avoid pulling in Vulkan headers.
// The actual implementation is provided by fsr4_flags_test_impl.cpp --
// a lightweight standalone copy of the production Flags enum and operators.

#include <gtest/gtest.h>
#include <cstdint>
#include "fsr4/fsr4_dispatch.h"

// ============================================================================
// Forward declarations -- functions under test
// ============================================================================
namespace fsr4 {
namespace flags_test {

// Flags enum values (mirroring fsr4::Flags from fsr4_context.h)
enum class Flags : uint32_t {
    None = 0,
    HighDynamicRange = 1 << 0,
    DisplayResolutionMotionVectors = 1 << 1,
    MotionVectorsJitterCancellation = 1 << 2,
    DepthInverted = 1 << 3,
    DepthInfinite = 1 << 4,
    AutoExposure = 1 << 5,
    DynamicResolution = 1 << 6,
    DebugChecking = 1 << 7,
    NonLinearColorspace = 1 << 8,
    DebugVisualization = 1 << 9,
    EdgeEnhancement = 1 << 10,
    ColorCorrection = 1 << 11
};

Flags operator|(Flags a, Flags b);
Flags operator&(Flags a, Flags b);

// Helper to check if a specific flag is set
bool hasFlag(Flags value, Flags flag);

// QualityMode enum values
enum class QualityMode {
    NativeAA = 0,
    Quality = 1,
    Balanced = 2,
    Performance = 3,
    UltraPerformance = 4
};

// Quality mode to upscale ratio
float getUpscaleRatio(QualityMode mode);

// Upscale ratio table entry count
int getUpscaleRatioCount();

}  // namespace flags_test
}  // namespace fsr4

namespace {

// ============================================================================
// Flags -- None
// ============================================================================

TEST(FlagsTest, NoneIsZero) {
    uint32_t val = static_cast<uint32_t>(fsr4::flags_test::Flags::None);
    EXPECT_EQ(val, 0U);
}

// ============================================================================
// Flags -- Individual flag values
// ============================================================================

TEST(FlagsTest, HighDynamicRangeValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::HighDynamicRange);
    EXPECT_EQ(val, 1U << 0);
}

TEST(FlagsTest, DisplayResolutionMotionVectorsValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::DisplayResolutionMotionVectors);
    EXPECT_EQ(val, 1U << 1);
}

TEST(FlagsTest, MotionVectorsJitterCancellationValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::MotionVectorsJitterCancellation);
    EXPECT_EQ(val, 1U << 2);
}

TEST(FlagsTest, DepthInvertedValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::DepthInverted);
    EXPECT_EQ(val, 1U << 3);
}

TEST(FlagsTest, DepthInfiniteValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::DepthInfinite);
    EXPECT_EQ(val, 1U << 4);
}

TEST(FlagsTest, AutoExposureValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::AutoExposure);
    EXPECT_EQ(val, 1U << 5);
}

TEST(FlagsTest, DynamicResolutionValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::DynamicResolution);
    EXPECT_EQ(val, 1U << 6);
}

TEST(FlagsTest, DebugCheckingValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::DebugChecking);
    EXPECT_EQ(val, 1U << 7);
}

TEST(FlagsTest, NonLinearColorspaceValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::NonLinearColorspace);
    EXPECT_EQ(val, 1U << 8);
}

TEST(FlagsTest, DebugVisualizationValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::DebugVisualization);
    EXPECT_EQ(val, 1U << 9);
}

TEST(FlagsTest, EdgeEnhancementValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::EdgeEnhancement);
    EXPECT_EQ(val, 1U << 10);
}

TEST(FlagsTest, ColorCorrectionValue) {
    auto val = static_cast<uint32_t>(fsr4::flags_test::Flags::ColorCorrection);
    EXPECT_EQ(val, 1U << 11);
}

// ============================================================================
// Flags -- operator| (combination)
// ============================================================================

TEST(FlagsTest, OrWithNoneIsIdentity) {
    using F = fsr4::flags_test::Flags;
    auto result = F::HighDynamicRange | F::None;
    EXPECT_EQ(result, F::HighDynamicRange);
}

TEST(FlagsTest, OrCombinesTwoFlags) {
    using F = fsr4::flags_test::Flags;
    auto result = F::HighDynamicRange | F::DepthInverted;
    EXPECT_TRUE(fsr4::flags_test::hasFlag(result, F::HighDynamicRange));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(result, F::DepthInverted));
    EXPECT_FALSE(fsr4::flags_test::hasFlag(result, F::AutoExposure));
}

TEST(FlagsTest, OrCombinesMultipleFlags) {
    using F = fsr4::flags_test::Flags;
    auto result = F::HighDynamicRange | F::DepthInverted | F::AutoExposure;
    EXPECT_TRUE(fsr4::flags_test::hasFlag(result, F::HighDynamicRange));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(result, F::DepthInverted));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(result, F::AutoExposure));
    EXPECT_FALSE(fsr4::flags_test::hasFlag(result, F::EdgeEnhancement));
}

TEST(FlagsTest, OrIsIdempotent) {
    using F = fsr4::flags_test::Flags;
    auto result = F::HighDynamicRange | F::HighDynamicRange;
    EXPECT_EQ(result, F::HighDynamicRange);
}

TEST(FlagsTest, OrAccumulatesAllBits) {
    using F = fsr4::flags_test::Flags;
    auto result = F::None;
    result = result | F::HighDynamicRange;
    result = result | F::DepthInverted;
    result = result | F::AutoExposure;
    EXPECT_TRUE(fsr4::flags_test::hasFlag(result, F::HighDynamicRange));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(result, F::DepthInverted));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(result, F::AutoExposure));
}

// ============================================================================
// Flags -- operator& (intersection)
// ============================================================================

TEST(FlagsTest, AndWithNoneIsZero) {
    using F = fsr4::flags_test::Flags;
    auto combined = F::HighDynamicRange | F::DepthInverted;
    auto result = combined & F::None;
    EXPECT_EQ(result, F::None);
}

TEST(FlagsTest, AndWithSelfIsSelf) {
    using F = fsr4::flags_test::Flags;
    auto combined = F::HighDynamicRange | F::DepthInverted;
    auto result = combined & combined;
    EXPECT_EQ(result, combined);
}

TEST(FlagsTest, AndExtractsSingleFlag) {
    using F = fsr4::flags_test::Flags;
    auto combined = F::HighDynamicRange | F::DepthInverted | F::AutoExposure;
    auto result = combined & F::DepthInverted;
    EXPECT_EQ(result, F::DepthInverted);
}

TEST(FlagsTest, AndNonMemberIsNone) {
    using F = fsr4::flags_test::Flags;
    auto combined = F::HighDynamicRange | F::DepthInverted;
    auto result = combined & F::AutoExposure;
    EXPECT_EQ(result, F::None);
}

TEST(FlagsTest, AndAllFlagsWithAllFlags) {
    using F = fsr4::flags_test::Flags;
    auto all = F::None;
    all = all | F::HighDynamicRange | F::DisplayResolutionMotionVectors
              | F::MotionVectorsJitterCancellation | F::DepthInverted
              | F::DepthInfinite | F::AutoExposure | F::DynamicResolution
              | F::DebugChecking | F::NonLinearColorspace | F::DebugVisualization
              | F::EdgeEnhancement | F::ColorCorrection;
    EXPECT_EQ(all & all, all);
}

// ============================================================================
// Flags -- hasFlag helper
// ============================================================================

TEST(FlagsTest, HasFlagNoneAlwaysFalse) {
    using F = fsr4::flags_test::Flags;
    EXPECT_FALSE(fsr4::flags_test::hasFlag(F::None, F::HighDynamicRange));
    EXPECT_FALSE(fsr4::flags_test::hasFlag(F::None, F::DepthInverted));
}

TEST(FlagsTest, HasFlagSingleFlag) {
    using F = fsr4::flags_test::Flags;
    EXPECT_TRUE(fsr4::flags_test::hasFlag(F::HighDynamicRange, F::HighDynamicRange));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(F::DepthInverted, F::DepthInverted));
}

TEST(FlagsTest, HasFlagIsExclusive) {
    using F = fsr4::flags_test::Flags;
    EXPECT_FALSE(fsr4::flags_test::hasFlag(F::HighDynamicRange, F::DepthInverted));
    EXPECT_FALSE(fsr4::flags_test::hasFlag(F::DepthInverted, F::HighDynamicRange));
}

// ============================================================================
// QualityMode -- Enum values
// ============================================================================

TEST(QualityModeTest, NativeAAIsZero) {
    EXPECT_EQ(static_cast<int>(fsr4::flags_test::QualityMode::NativeAA), 0);
}

TEST(QualityModeTest, QualityIsOne) {
    EXPECT_EQ(static_cast<int>(fsr4::flags_test::QualityMode::Quality), 1);
}

TEST(QualityModeTest, BalancedIsTwo) {
    EXPECT_EQ(static_cast<int>(fsr4::flags_test::QualityMode::Balanced), 2);
}

TEST(QualityModeTest, PerformanceIsThree) {
    EXPECT_EQ(static_cast<int>(fsr4::flags_test::QualityMode::Performance), 3);
}

TEST(QualityModeTest, UltraPerformanceIsFour) {
    EXPECT_EQ(static_cast<int>(fsr4::flags_test::QualityMode::UltraPerformance), 4);
}

TEST(QualityModeTest, EnumCount) {
    EXPECT_EQ(static_cast<int>(fsr4::flags_test::QualityMode::UltraPerformance) + 1, 5);
}

// ============================================================================
// QualityMode -- Upscale ratio mapping
// ============================================================================

TEST(QualityModeTest, NativeAAUpscaleRatio) {
    EXPECT_FLOAT_EQ(fsr4::flags_test::getUpscaleRatio(
        fsr4::flags_test::QualityMode::NativeAA), 1.0f);
}

TEST(QualityModeTest, QualityUpscaleRatio) {
    EXPECT_FLOAT_EQ(fsr4::flags_test::getUpscaleRatio(
        fsr4::flags_test::QualityMode::Quality), 1.5f);
}

TEST(QualityModeTest, BalancedUpscaleRatio) {
    EXPECT_FLOAT_EQ(fsr4::flags_test::getUpscaleRatio(
        fsr4::flags_test::QualityMode::Balanced), 1.7f);
}

TEST(QualityModeTest, PerformanceUpscaleRatio) {
    EXPECT_FLOAT_EQ(fsr4::flags_test::getUpscaleRatio(
        fsr4::flags_test::QualityMode::Performance), 2.0f);
}

TEST(QualityModeTest, UltraPerformanceUpscaleRatio) {
    EXPECT_FLOAT_EQ(fsr4::flags_test::getUpscaleRatio(
        fsr4::flags_test::QualityMode::UltraPerformance), 3.0f);
}

// ============================================================================
// UpscaleRatio -- Table count
// ============================================================================

TEST(UpscaleRatioTableTest, EntryCount) {
    EXPECT_EQ(fsr4::flags_test::getUpscaleRatioCount(), 5);
}

// ============================================================================
// Combined flags -- set all flags and verify
// ============================================================================

TEST(CombinedFlagsTest, AllFlagsTogether) {
    using F = fsr4::flags_test::Flags;
    auto all = F::None;
    all = all | F::HighDynamicRange | F::DisplayResolutionMotionVectors
              | F::MotionVectorsJitterCancellation | F::DepthInverted
              | F::DepthInfinite | F::AutoExposure | F::DynamicResolution
              | F::DebugChecking | F::NonLinearColorspace | F::DebugVisualization
              | F::EdgeEnhancement | F::ColorCorrection;

    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::HighDynamicRange));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::DisplayResolutionMotionVectors));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::MotionVectorsJitterCancellation));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::DepthInverted));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::DepthInfinite));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::AutoExposure));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::DynamicResolution));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::DebugChecking));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::NonLinearColorspace));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::DebugVisualization));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::EdgeEnhancement));
    EXPECT_TRUE(fsr4::flags_test::hasFlag(all, F::ColorCorrection));
}

TEST(CombinedFlagsTest, AllFlagsUint32Representation) {
    using F = fsr4::flags_test::Flags;
    auto all = F::None;
    all = all | F::HighDynamicRange | F::DisplayResolutionMotionVectors
              | F::MotionVectorsJitterCancellation | F::DepthInverted
              | F::DepthInfinite | F::AutoExposure | F::DynamicResolution
              | F::DebugChecking | F::NonLinearColorspace | F::DebugVisualization
              | F::EdgeEnhancement | F::ColorCorrection;

    // All flags occupy bits 0-11 inclusive
    uint32_t expected = (1U << 12) - 1;  // 0xFFF
    EXPECT_EQ(static_cast<uint32_t>(all), expected);
}

TEST(FSR4DispatchContract, CompleteTemporalInputsHaveExplicitDefaults) {
    fsr4::vulkan::DispatchParams params = {};
    EXPECT_EQ(params.exposureImage, VK_NULL_HANDLE);
    EXPECT_EQ(params.reactiveMaskImage, VK_NULL_HANDLE);
    EXPECT_EQ(params.transparencyMaskImage, VK_NULL_HANDLE);
    EXPECT_FLOAT_EQ(params.preExposure, 1.0f);
    EXPECT_EQ(params.frameIndex, 0u);
}

}  // namespace