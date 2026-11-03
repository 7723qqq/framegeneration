// missing_impl_validation_test.cpp
// Unit tests for resolution validation and scaling ratio functions
// from fsr_missing_impl.cpp.
// Tests resolution boundary validation (64-8192), scaling ratio checks,
// and edge cases — all pure-logic paths with no Vulkan/GL/JNI runtime deps.
//
// Forward-declares the helper functions to avoid pulling in fsr3_logging.h
// (which would bring platform headers). The actual implementation is
// provided by missing_impl_validation_test_impl.cpp — a lightweight
// standalone copy of the production validation functions.

#include <gtest/gtest.h>
#include <cstdint>

// ============================================================================
// Forward declarations — functions under test
// ============================================================================
namespace fsr {
namespace validation_test {

bool validateResolution(int32_t value);
bool validateScalingRatio(int32_t renderW, int32_t renderH,
                          int32_t displayW, int32_t displayH);

}  // namespace validation_test
}  // namespace fsr

namespace {

// ============================================================================
// Resolution Validation
// ============================================================================

TEST(ResolutionValidationTest, ValidResolutions) {
    EXPECT_TRUE(fsr::validation_test::validateResolution(64));
    EXPECT_TRUE(fsr::validation_test::validateResolution(1280));
    EXPECT_TRUE(fsr::validation_test::validateResolution(1920));
    EXPECT_TRUE(fsr::validation_test::validateResolution(2560));
    EXPECT_TRUE(fsr::validation_test::validateResolution(3840));
    EXPECT_TRUE(fsr::validation_test::validateResolution(7680));
    EXPECT_TRUE(fsr::validation_test::validateResolution(8192));
}

TEST(ResolutionValidationTest, InvalidZero) {
    EXPECT_FALSE(fsr::validation_test::validateResolution(0));
}

TEST(ResolutionValidationTest, InvalidNegative) {
    EXPECT_FALSE(fsr::validation_test::validateResolution(-1));
    EXPECT_FALSE(fsr::validation_test::validateResolution(-100));
}

TEST(ResolutionValidationTest, BelowMinimum) {
    EXPECT_FALSE(fsr::validation_test::validateResolution(63));
    EXPECT_FALSE(fsr::validation_test::validateResolution(1));
}

TEST(ResolutionValidationTest, AboveMaximum) {
    EXPECT_FALSE(fsr::validation_test::validateResolution(8193));
    EXPECT_FALSE(fsr::validation_test::validateResolution(16384));
}

TEST(ResolutionValidationTest, BoundaryAtMinimum) {
    EXPECT_TRUE(fsr::validation_test::validateResolution(64));
    EXPECT_FALSE(fsr::validation_test::validateResolution(63));
}

TEST(ResolutionValidationTest, BoundaryAtMaximum) {
    EXPECT_TRUE(fsr::validation_test::validateResolution(8192));
    EXPECT_FALSE(fsr::validation_test::validateResolution(8193));
}

// ============================================================================
// Scaling Ratio Validation
// ============================================================================

TEST(ScalingRatioTest, ValidFullScale) {
    // 1:1 render:display
    EXPECT_TRUE(fsr::validation_test::validateScalingRatio(1920, 1080, 1920, 1080));
}

TEST(ScalingRatioTest, ValidHalfScale) {
    // 50% scale
    EXPECT_TRUE(fsr::validation_test::validateScalingRatio(960, 540, 1920, 1080));
}

TEST(ScalingRatioTest, ValidQuarterScale) {
    // 50/1920*100 = 25% (at boundary)
    EXPECT_TRUE(fsr::validation_test::validateScalingRatio(480, 270, 1920, 1080));
}

TEST(ScalingRatioTest, InvalidRenderLargerThanDisplay) {
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(2560, 1080, 1920, 1080));
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(1920, 1440, 1920, 1080));
}

TEST(ScalingRatioTest, BelowMinimumScale) {
    // 23.8% scale — below 25% minimum
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(458, 258, 1920, 1080));
}

TEST(ScalingRatioTest, AboveMaximumScale) {
    // Actually impossible since render > display is caught first,
    // but 1:1 is the max
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(2000, 1080, 1920, 1080));
}

TEST(ScalingRatioTest, ExtremeWideAspectRatio) {
    // Valid render scale but unusual aspect ratio
    EXPECT_TRUE(fsr::validation_test::validateScalingRatio(1280, 720, 2560, 1440));
}

TEST(ScalingRatioTest, ZeroDisplayDimensions) {
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(1920, 1080, 0, 1080));
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(1920, 1080, 1920, 0));
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(1920, 1080, 0, 0));
}

TEST(ScalingRatioTest, ZeroRenderDimensions) {
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(0, 1080, 1920, 1080));
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(1920, 0, 1920, 1080));
}

TEST(ScalingRatioTest, NegativeDimensions) {
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(-1, 1080, 1920, 1080));
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(1920, -1, 1920, 1080));
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(1920, 1080, -1, 1080));
    EXPECT_FALSE(fsr::validation_test::validateScalingRatio(1920, 1080, 1920, -1));
}

TEST(ScalingRatioTest, UnusualScalingStillValid) {
    // Aspect ratio mismatch but scale within bounds: 720/1920 = 37.5% ≈ 0.375
    EXPECT_TRUE(fsr::validation_test::validateScalingRatio(720, 480, 1920, 1080));
}

TEST(ScalingRatioTest, CommonQualityPresets) {
    // FSR Quality: 67% → 1280×720 scaled to 1920×1080
    EXPECT_TRUE(fsr::validation_test::validateScalingRatio(1280, 720, 1920, 1080));
    // FSR Performance: 50% → 960×540 scaled to 1920×1080
    EXPECT_TRUE(fsr::validation_test::validateScalingRatio(960, 540, 1920, 1080));
    // FSR Ultra Quality: 77% → 1478×831 scaled to 1920×1080
    EXPECT_TRUE(fsr::validation_test::validateScalingRatio(1478, 831, 1920, 1080));
}

}  // namespace