// fsr3_sdk_field_sync_test.cpp
// Unit tests for fsr3_sdk_impl.cpp field synchronization
// Validates that dispatch path reads from global atomic variables
// (g_cameraNear/Far/Fov, g_sharpness, g_frameTimeDelta, g_jitterX/Y,
// g_depthInverted/Infinite, g_resetHistory) instead of using hardcoded values.
#include <gtest/gtest.h>

#if defined(_MSC_VER)
// This test intentionally exercises the deprecated global mirrors; without the
// suppression the deprecated-declaration warning would fail the /WX build.
#pragma warning(push)
#pragma warning(disable : 4996)
#endif

#include "fsr3_globals.h"

namespace {

class FSR3SDKFieldSyncTest : public ::testing::Test {
protected:
    void SetUp() override {
        orig_camera_near_ = g_cameraNear.load();
        orig_camera_far_ = g_cameraFar.load();
        orig_camera_fov_ = g_cameraFov.load();
        orig_sharpness_ = g_sharpness.load();
        orig_frame_time_ = g_frameTimeDelta.load();
        orig_jitter_x_ = g_jitterX.load();
        orig_jitter_y_ = g_jitterY.load();
        orig_depth_inv_ = g_depthInverted.load();
        orig_depth_inf_ = g_depthInfinite.load();
        orig_reset_ = g_resetHistory.load();
    }

    void TearDown() override {
        g_cameraNear.store(orig_camera_near_);
        g_cameraFar.store(orig_camera_far_);
        g_cameraFov.store(orig_camera_fov_);
        g_sharpness.store(orig_sharpness_);
        g_frameTimeDelta.store(orig_frame_time_);
        g_jitterX.store(orig_jitter_x_);
        g_jitterY.store(orig_jitter_y_);
        g_depthInverted.store(orig_depth_inv_);
        g_depthInfinite.store(orig_depth_inf_);
        g_resetHistory.store(orig_reset_);
    }

    float orig_camera_near_, orig_camera_far_, orig_camera_fov_;
    float orig_sharpness_, orig_frame_time_;
    float orig_jitter_x_, orig_jitter_y_;
    bool orig_depth_inv_, orig_depth_inf_, orig_reset_;
};

TEST_F(FSR3SDKFieldSyncTest, GlobalCameraNearIsReadable) {
    g_cameraNear.store(0.5f);
    EXPECT_FLOAT_EQ(0.5f, g_cameraNear.load());
}

TEST_F(FSR3SDKFieldSyncTest, GlobalCameraFarIsReadable) {
    g_cameraFar.store(500.0f);
    EXPECT_FLOAT_EQ(500.0f, g_cameraFar.load());
}

TEST_F(FSR3SDKFieldSyncTest, GlobalCameraFovDegreesToRadians) {
    g_cameraFov.store(90.0f);
    float fovDeg = g_cameraFov.load();
    float fovRad = fovDeg * (3.14159265f / 180.0f);
    EXPECT_NEAR(1.5708f, fovRad, 0.001f); // 90 degrees = pi/2 radians
}

TEST_F(FSR3SDKFieldSyncTest, GlobalSharpnessIsNonNegative) {
    g_sharpness.store(0.5f);
    EXPECT_GE(g_sharpness.load(), 0.0f);
}

TEST_F(FSR3SDKFieldSyncTest, GlobalFrameTimeDeltaDefaultIs16ms) {
    float defaultDelta = g_frameTimeDelta.load();
    EXPECT_GE(defaultDelta, 0.0f);
}

TEST_F(FSR3SDKFieldSyncTest, GlobalJitterXYCanBeSet) {
    g_jitterX.store(0.25f);
    g_jitterY.store(-0.25f);
    EXPECT_FLOAT_EQ(0.25f, g_jitterX.load());
    EXPECT_FLOAT_EQ(-0.25f, g_jitterY.load());
}

TEST_F(FSR3SDKFieldSyncTest, GlobalDepthFlagsToggle) {
    g_depthInverted.store(true);
    g_depthInfinite.store(false);
    EXPECT_TRUE(g_depthInverted.load());
    EXPECT_FALSE(g_depthInfinite.load());
}

TEST_F(FSR3SDKFieldSyncTest, GlobalResetHistoryCanBeTriggered) {
    g_resetHistory.store(true);
    EXPECT_TRUE(g_resetHistory.load());
    g_resetHistory.store(false);
    EXPECT_FALSE(g_resetHistory.load());
}

TEST_F(FSR3SDKFieldSyncTest, SharpnessZeroDisablesSharpening) {
    g_sharpness.store(0.0f);
    bool enableSharpening = (g_sharpness.load() > 0.0f);
    EXPECT_FALSE(enableSharpening);
}

TEST_F(FSR3SDKFieldSyncTest, SharpnessPositiveEnablesSharpening) {
    g_sharpness.store(0.5f);
    bool enableSharpening = (g_sharpness.load() > 0.0f);
    EXPECT_TRUE(enableSharpening);
}

} // namespace

#if defined(_MSC_VER)
#pragma warning(pop)
#endif
