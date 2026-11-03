// fsr3_state_manager_test.cpp
// Unit tests for FSR3 state manager validation functions.
// Tests validateRenderResolution, validateDisplayResolution, validateSharpness,
// validateRenderScale, validateCameraParameters, and validateFrameTimeDelta
// boundary conditions — all pure-logic paths with no JNI/Vulkan/GL runtime deps.
//
// Forward-declares the helper functions to avoid pulling in fsr3_state_manager.h
// (which would bring Vulkan, JNI, and platform headers). The actual implementation
// is provided by fsr3_state_manager_test_impl.cpp — a lightweight standalone copy
// of the production validation functions from fsr3_state_manager.cpp.

#include <gtest/gtest.h>
#include <cstdint>
#include <limits>

// ============================================================================
// Forward declarations — functions under test
// ============================================================================
namespace fsr3 {
namespace state_manager_test {

// Render resolution validation
bool validateRenderResolution(uint32_t width, uint32_t height);

// Display resolution validation
bool validateDisplayResolution(uint32_t width, uint32_t height);

// Sharpness validation
bool validateSharpness(float sharpness);

// Render scale validation
bool validateRenderScale(float scale);

// Camera parameters validation
bool validateCameraParameters(float nearVal, float farVal, float fov);

// Frame time delta validation
bool validateFrameTimeDelta(float delta);

}  // namespace state_manager_test
}  // namespace fsr3

namespace {

// ============================================================================
// Render Resolution Validation
// ============================================================================

TEST(RenderResolutionTest, ValidCommonResolutions) {
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(1920, 1080));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(1280, 720));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(2560, 1440));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(3840, 2160));
}

TEST(RenderResolutionTest, InvalidZeroWidth) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderResolution(0, 1080));
}

TEST(RenderResolutionTest, InvalidZeroHeight) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderResolution(1920, 0));
}

TEST(RenderResolutionTest, InvalidBothZero) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderResolution(0, 0));
}

TEST(RenderResolutionTest, MaximumBoundary) {
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(16384, 16384));
}

TEST(RenderResolutionTest, ExceedsMaximumWidth) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderResolution(16385, 1080));
}

TEST(RenderResolutionTest, ExceedsMaximumHeight) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderResolution(1920, 16385));
}

TEST(RenderResolutionTest, BothExceedMaximum) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderResolution(16385, 16385));
}

TEST(RenderResolutionTest, MinValidDimensions) {
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(1, 1));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(2, 2));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(64, 64));
}

TEST(RenderResolutionTest, OddDimensionsAreAccepted) {
    // Odd dimensions trigger a warning in production but return true
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(1921, 1080));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(1920, 1081));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderResolution(1, 1));
}

// ============================================================================
// Display Resolution Validation
// ============================================================================

TEST(DisplayResolutionTest, ValidCommonResolutions) {
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(1920, 1080));
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(2560, 1440));
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(3840, 2160));
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(1280, 720));
}

TEST(DisplayResolutionTest, InvalidZeroWidth) {
    EXPECT_FALSE(fsr3::state_manager_test::validateDisplayResolution(0, 1080));
}

TEST(DisplayResolutionTest, InvalidZeroHeight) {
    EXPECT_FALSE(fsr3::state_manager_test::validateDisplayResolution(1920, 0));
}

TEST(DisplayResolutionTest, InvalidBothZero) {
    EXPECT_FALSE(fsr3::state_manager_test::validateDisplayResolution(0, 0));
}

TEST(DisplayResolutionTest, Max8kWidthBoundary) {
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(7680, 2160));
}

TEST(DisplayResolutionTest, ExceedsMax8kWidth) {
    EXPECT_FALSE(fsr3::state_manager_test::validateDisplayResolution(7681, 2160));
}

TEST(DisplayResolutionTest, Max4320pHeightBoundary) {
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(3840, 4320));
}

TEST(DisplayResolutionTest, ExceedsMax4320pHeight) {
    EXPECT_FALSE(fsr3::state_manager_test::validateDisplayResolution(3840, 4321));
}

TEST(DisplayResolutionTest, BothDimensionsExceedMax) {
    EXPECT_FALSE(fsr3::state_manager_test::validateDisplayResolution(7681, 4321));
}

TEST(DisplayResolutionTest, MinValidDimensions) {
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(1, 1));
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(64, 64));
}

TEST(DisplayResolutionTest, OddDimensionsAreAccepted) {
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(1921, 1080));
    EXPECT_TRUE(fsr3::state_manager_test::validateDisplayResolution(1920, 1081));
}

// ============================================================================
// Sharpness Validation
// ============================================================================

TEST(SharpnessTest, ValidCommonValues) {
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(0.0f));
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(0.3f));
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(0.5f));
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(1.0f));
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(2.0f));
}

TEST(SharpnessTest, InvalidNegative) {
    EXPECT_FALSE(fsr3::state_manager_test::validateSharpness(-0.001f));
    EXPECT_FALSE(fsr3::state_manager_test::validateSharpness(-1.0f));
    EXPECT_FALSE(fsr3::state_manager_test::validateSharpness(-100.0f));
}

TEST(SharpnessTest, InvalidExceedsMax) {
    EXPECT_FALSE(fsr3::state_manager_test::validateSharpness(2.001f));
    EXPECT_FALSE(fsr3::state_manager_test::validateSharpness(3.0f));
    EXPECT_FALSE(fsr3::state_manager_test::validateSharpness(100.0f));
}

TEST(SharpnessTest, ZeroBoundary) {
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(0.0f));
}

TEST(SharpnessTest, MaxBoundary) {
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(2.0f));
}

TEST(SharpnessTest, TinyPositiveValues) {
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(0.0001f));
    EXPECT_TRUE(fsr3::state_manager_test::validateSharpness(0.00001f));
}

// ============================================================================
// Render Scale Validation
// ============================================================================

TEST(RenderScaleTest, ValidCommonValues) {
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderScale(0.5f));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderScale(0.58f));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderScale(0.67f));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderScale(0.77f));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderScale(1.0f));
}

TEST(RenderScaleTest, InvalidZero) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderScale(0.0f));
}

TEST(RenderScaleTest, InvalidNegative) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderScale(-0.001f));
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderScale(-1.0f));
}

TEST(RenderScaleTest, InvalidExceedsMax) {
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderScale(2.001f));
    EXPECT_FALSE(fsr3::state_manager_test::validateRenderScale(3.0f));
}

TEST(RenderScaleTest, MaxBoundary) {
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderScale(2.0f));
}

TEST(RenderScaleTest, TinyPositiveScale) {
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderScale(0.0001f));
    EXPECT_TRUE(fsr3::state_manager_test::validateRenderScale(0.01f));
}

// ============================================================================
// Camera Parameters Validation
// ============================================================================

TEST(CameraParametersTest, ValidCommonValues) {
    EXPECT_TRUE(fsr3::state_manager_test::validateCameraParameters(0.1f, 1000.0f, 60.0f));
    EXPECT_TRUE(fsr3::state_manager_test::validateCameraParameters(0.01f, 100.0f, 90.0f));
    EXPECT_TRUE(fsr3::state_manager_test::validateCameraParameters(1.0f, 10000.0f, 45.0f));
}

TEST(CameraParametersTest, InvalidNegativeNear) {
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(-0.001f, 1000.0f, 60.0f));
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(-1.0f, 1000.0f, 60.0f));
}

TEST(CameraParametersTest, NearPlaneZeroValid) {
    // near >= 0, so 0 is valid
    EXPECT_TRUE(fsr3::state_manager_test::validateCameraParameters(0.0f, 1000.0f, 60.0f));
}

TEST(CameraParametersTest, InvalidFarLessThanNear) {
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(1000.0f, 0.1f, 60.0f));
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(10.0f, 1.0f, 60.0f));
}

TEST(CameraParametersTest, InvalidFarEqualsNear) {
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(100.0f, 100.0f, 60.0f));
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(0.0f, 0.0f, 60.0f));
}

TEST(CameraParametersTest, FarPlaneJustAboveNear) {
    EXPECT_TRUE(fsr3::state_manager_test::validateCameraParameters(0.1f, 0.101f, 60.0f));
}

TEST(CameraParametersTest, InvalidFovZero) {
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(0.1f, 1000.0f, 0.0f));
}

TEST(CameraParametersTest, InvalidFovNegative) {
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(0.1f, 1000.0f, -1.0f));
}

TEST(CameraParametersTest, InvalidFov180) {
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(0.1f, 1000.0f, 180.0f));
}

TEST(CameraParametersTest, InvalidFovAbove180) {
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(0.1f, 1000.0f, 181.0f));
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(0.1f, 1000.0f, 270.0f));
}

TEST(CameraParametersTest, FovJustBelow180) {
    EXPECT_TRUE(fsr3::state_manager_test::validateCameraParameters(0.1f, 1000.0f, 179.999f));
}

TEST(CameraParametersTest, FovTinyPositive) {
    EXPECT_TRUE(fsr3::state_manager_test::validateCameraParameters(0.1f, 1000.0f, 0.001f));
}

TEST(CameraParametersTest, AllParamsInvalid) {
    EXPECT_FALSE(fsr3::state_manager_test::validateCameraParameters(-1.0f, 0.0f, 0.0f));
}

// ============================================================================
// Frame Time Delta Validation
// ============================================================================

TEST(FrameTimeDeltaTest, ValidCommonValues) {
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(16.67f));
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(8.33f));
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(33.33f));
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(1000.0f));
}

TEST(FrameTimeDeltaTest, InvalidZero) {
    EXPECT_FALSE(fsr3::state_manager_test::validateFrameTimeDelta(0.0f));
}

TEST(FrameTimeDeltaTest, InvalidNegative) {
    EXPECT_FALSE(fsr3::state_manager_test::validateFrameTimeDelta(-0.001f));
    EXPECT_FALSE(fsr3::state_manager_test::validateFrameTimeDelta(-16.67f));
    EXPECT_FALSE(fsr3::state_manager_test::validateFrameTimeDelta(-1000.0f));
}

TEST(FrameTimeDeltaTest, InvalidAboveMax) {
    EXPECT_FALSE(fsr3::state_manager_test::validateFrameTimeDelta(1000.001f));
    EXPECT_FALSE(fsr3::state_manager_test::validateFrameTimeDelta(2000.0f));
    EXPECT_FALSE(fsr3::state_manager_test::validateFrameTimeDelta(10000.0f));
}

TEST(FrameTimeDeltaTest, MaxBoundary) {
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(1000.0f));
}

TEST(FrameTimeDeltaTest, TinyPositiveDelta) {
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(0.001f));
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(0.0001f));
}

TEST(FrameTimeDeltaTest, RealisticGameFramerates) {
    // 60 FPS
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(16.67f));
    // 30 FPS
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(33.33f));
    // 120 FPS
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(8.33f));
    // 144 FPS
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(6.94f));
    // 240 FPS
    EXPECT_TRUE(fsr3::state_manager_test::validateFrameTimeDelta(4.17f));
}

}  // namespace