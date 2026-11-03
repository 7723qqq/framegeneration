// fsr_jni_depth_test.cpp
// Unit tests for depth buffer configuration.
// Tests depth precision validation, near/far plane range checking,
// and depth inverted flag handling — all pure-logic paths with
// no JNI/Vulkan/GL runtime deps.
//
// Forward-declares the helper functions to avoid pulling in fsr_jni_base.h
// (which would bring JNI, Vulkan, and GL headers). The actual implementation
// is provided by fsr_jni_depth_test_impl.cpp — a lightweight standalone copy
// of the production depth utility functions.

#include <gtest/gtest.h>
#include <cmath>
#include <cstring>
#include <limits>
#include <cstdint>

// Forward-declare functions under test
namespace fsr3 {
namespace depth_test {

// Depth precision validation
bool isValidDepthPrecision(int depthBufferWidth, int depthBufferHeight);
bool isValidDepthFormat(int vkFormat);

// Near/far plane range checking
bool isValidDepthPlanes(float nearPlane, float farPlane);
bool isNearPlaneTooClose(float nearPlane);
bool isFarPlaneReasonable(float farPlane);

// Depth inverted flag handling
bool shouldInvertDepth(float nearPlane, float farPlane);
bool isReverseZDepth(float nearPlane, float farPlane);

// Depth configuration validation
struct DepthConfig {
    int width;
    int height;
    float nearPlane;
    float farPlane;
    bool depthInverted;
    bool depthInfinite;
    bool useReverseZ;
};

bool validateDepthConfig(const DepthConfig& config);

}  // namespace depth_test
}  // namespace fsr3

namespace {

// ============================================================================
// Depth Precision Validation
// ============================================================================

TEST(DepthPrecisionTest, ValidDimensions) {
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPrecision(1920, 1080));
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPrecision(1280, 720));
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPrecision(2560, 1440));
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPrecision(3840, 2160));
}

TEST(DepthPrecisionTest, InvalidZeroDimensions) {
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPrecision(0, 1080));
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPrecision(1920, 0));
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPrecision(0, 0));
}

TEST(DepthPrecisionTest, InvalidNegativeDimensions) {
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPrecision(-1, 1080));
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPrecision(1920, -1));
}

TEST(DepthPrecisionTest, MinimumValidDimensions) {
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPrecision(1, 1));
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPrecision(64, 64));
}

TEST(DepthPrecisionTest, MaximumValidDimensions) {
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPrecision(16384, 16384));
}

TEST(DepthPrecisionTest, ValidDepthFormat24) {
    const int VK_FORMAT_D24_UNORM_S8_UINT = 45;
    EXPECT_TRUE(fsr3::depth_test::isValidDepthFormat(VK_FORMAT_D24_UNORM_S8_UINT));
}

TEST(DepthPrecisionTest, InvalidDepthFormat) {
    EXPECT_FALSE(fsr3::depth_test::isValidDepthFormat(0));
    EXPECT_FALSE(fsr3::depth_test::isValidDepthFormat(-1));
    EXPECT_FALSE(fsr3::depth_test::isValidDepthFormat(37)); // RGBA8 is not a depth format
}

// ============================================================================
// Near/Far Plane Range Checking
// ============================================================================

TEST(DepthPlanesTest, ValidPlanes) {
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPlanes(0.1f, 1000.0f));
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPlanes(0.01f, 100.0f));
    EXPECT_TRUE(fsr3::depth_test::isValidDepthPlanes(1.0f, 10000.0f));
}

TEST(DepthPlanesTest, InvalidNearGreaterThanFar) {
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPlanes(1000.0f, 0.1f));
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPlanes(10.0f, 1.0f));
}

TEST(DepthPlanesTest, InvalidNearEqualsFar) {
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPlanes(100.0f, 100.0f));
}

TEST(DepthPlanesTest, InvalidNearZero) {
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPlanes(0.0f, 1000.0f));
}

TEST(DepthPlanesTest, InvalidFarZero) {
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPlanes(0.1f, 0.0f));
}

TEST(DepthPlanesTest, InvalidNegativePlanes) {
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPlanes(-0.1f, 1000.0f));
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPlanes(0.1f, -1000.0f));
    EXPECT_FALSE(fsr3::depth_test::isValidDepthPlanes(-1.0f, -0.1f));
}

TEST(DepthPlanesTest, NearPlaneTooClose) {
    EXPECT_TRUE(fsr3::depth_test::isNearPlaneTooClose(0.001f));
    EXPECT_TRUE(fsr3::depth_test::isNearPlaneTooClose(0.0001f));
    EXPECT_FALSE(fsr3::depth_test::isNearPlaneTooClose(0.1f));
    EXPECT_FALSE(fsr3::depth_test::isNearPlaneTooClose(1.0f));
}

TEST(DepthPlanesTest, FarPlaneReasonable) {
    EXPECT_TRUE(fsr3::depth_test::isFarPlaneReasonable(1000.0f));
    EXPECT_TRUE(fsr3::depth_test::isFarPlaneReasonable(10000.0f));
    EXPECT_FALSE(fsr3::depth_test::isFarPlaneReasonable(0.0f));
    EXPECT_FALSE(fsr3::depth_test::isFarPlaneReasonable(-1.0f));
}

// ============================================================================
// Depth Inverted Flag Handling
// ============================================================================

TEST(DepthInvertedTest, ShouldInvertDepth) {
    // When near > far in the depth buffer, depth is inverted
    EXPECT_TRUE(fsr3::depth_test::shouldInvertDepth(1000.0f, 0.1f));
    EXPECT_TRUE(fsr3::depth_test::shouldInvertDepth(10.0f, 1.0f));
    EXPECT_FALSE(fsr3::depth_test::shouldInvertDepth(0.1f, 1000.0f));
    EXPECT_FALSE(fsr3::depth_test::shouldInvertDepth(1.0f, 10.0f));
}

TEST(DepthInvertedTest, IsReverseZDepth) {
    // Reverse-Z: near > far (inverted range)
    EXPECT_TRUE(fsr3::depth_test::isReverseZDepth(1000.0f, 0.1f));
    EXPECT_TRUE(fsr3::depth_test::isReverseZDepth(10.0f, 1.0f));
    EXPECT_FALSE(fsr3::depth_test::isReverseZDepth(0.1f, 1000.0f));
    EXPECT_FALSE(fsr3::depth_test::isReverseZDepth(1.0f, 10.0f));
}

TEST(DepthInvertedTest, StandardDepthIsNotInverted) {
    EXPECT_FALSE(fsr3::depth_test::shouldInvertDepth(0.1f, 1000.0f));
    EXPECT_FALSE(fsr3::depth_test::isReverseZDepth(0.1f, 1000.0f));
}

TEST(DepthInvertedTest, EqualPlanesNotInverted) {
    EXPECT_FALSE(fsr3::depth_test::shouldInvertDepth(100.0f, 100.0f));
    EXPECT_FALSE(fsr3::depth_test::isReverseZDepth(100.0f, 100.0f));
}

// ============================================================================
// Full Depth Configuration Validation
// ============================================================================

TEST(DepthConfigValidationTest, ValidStandardConfig) {
    fsr3::depth_test::DepthConfig config;
    config.width = 1920;
    config.height = 1080;
    config.nearPlane = 0.1f;
    config.farPlane = 1000.0f;
    config.depthInverted = false;
    config.depthInfinite = false;
    config.useReverseZ = false;
    EXPECT_TRUE(fsr3::depth_test::validateDepthConfig(config));
}

TEST(DepthConfigValidationTest, ValidReverseZConfig) {
    fsr3::depth_test::DepthConfig config;
    config.width = 1920;
    config.height = 1080;
    config.nearPlane = 0.1f;
    config.farPlane = 1000.0f;
    config.depthInverted = true;
    config.depthInfinite = false;
    config.useReverseZ = true;
    EXPECT_TRUE(fsr3::depth_test::validateDepthConfig(config));
}

TEST(DepthConfigValidationTest, InvalidDimensions) {
    fsr3::depth_test::DepthConfig config;
    config.width = 0;
    config.height = 1080;
    config.nearPlane = 0.1f;
    config.farPlane = 1000.0f;
    config.depthInverted = false;
    config.depthInfinite = false;
    config.useReverseZ = false;
    EXPECT_FALSE(fsr3::depth_test::validateDepthConfig(config));
}

TEST(DepthConfigValidationTest, InvalidPlanes) {
    fsr3::depth_test::DepthConfig config;
    config.width = 1920;
    config.height = 1080;
    config.nearPlane = 1000.0f;
    config.farPlane = 0.1f;
    config.depthInverted = false;
    config.depthInfinite = false;
    config.useReverseZ = false;
    // If depth is not inverted but near > far, this is invalid
    EXPECT_FALSE(fsr3::depth_test::validateDepthConfig(config));
}

TEST(DepthConfigValidationTest, InfiniteDepthConfig) {
    fsr3::depth_test::DepthConfig config;
    config.width = 1920;
    config.height = 1080;
    config.nearPlane = 0.1f;
    config.farPlane = 1000000.0f;
    config.depthInverted = false;
    config.depthInfinite = true;
    config.useReverseZ = false;
    EXPECT_TRUE(fsr3::depth_test::validateDepthConfig(config));
}

}  // namespace