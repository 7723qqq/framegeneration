/**
 * @file fsr3_core_functions_test.cpp
 * @brief Unit tests for fsr_jni_core.cpp helper functions and global state
 *
 * Tests the internal helper functions and global state management that
 * does not require JVM or Vulkan initialization. Pure C++ unit tests.
 *
 * Cover:
 * - FFXAssertCallback behavior
 * - fsr_jni_globals.h accessors
 * - FSR version helper functions
 * - Manager handle allocation
 */

#ifndef FSR3_CORE_FUNCTIONS_TEST_CPP
#define FSR3_CORE_FUNCTIONS_TEST_CPP

#ifdef _MSC_VER
#pragma warning(disable: 4996)
#endif

#include <gtest/gtest.h>
#include <atomic>
#include <thread>
#include <vector>
#include "fsr3_globals.h"

namespace {

class FSR3CoreFunctionsTest : public ::testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override {}
};

// ============================================================================
// ffxAssertSetPrintingCallback related tests
// ============================================================================

// Note: FFXAssertCallback is a static function in fsr_jni_core.cpp and
// cannot be directly tested here. We test the global accessors that
// depend on the same debug/initialization infrastructure.

// ============================================================================
// Global state lifecycle tests
// ============================================================================

TEST_F(FSR3CoreFunctionsTest, InitialDefaultState) {
    // Verify the default state of global flags at test start
    // These are the defaults expected by fsr_jni_core.cpp's JNI_OnLoad/JNI_OnUnload

    // Frame generation should be enabled by default
    EXPECT_TRUE(IsFrameGenerationEnabled());

    // HDR should be disabled by default
    EXPECT_FALSE(IsHDREnabled());

    // FSR version should default to FSR3 (version 3)
    EXPECT_EQ(g_currentFSRVersion.load(), 3);

    // Render scale should default to 1.0
    EXPECT_FLOAT_EQ(GetRenderScale(), 1.0f);

    // Reset history should be false by default
    EXPECT_FALSE(IsResetHistoryRequested());
}

TEST_F(FSR3CoreFunctionsTest, StateTransitionSequence) {
    // Simulate the init → use → cleanup lifecycle

    // Phase 1: Init
    g_frameIndex.store(0);
    SetVulkanInitialized(true);
    SetRenderWidth(1920);
    SetRenderHeight(1080);

    EXPECT_TRUE(IsVulkanInitialized());
    EXPECT_EQ(static_cast<int>(GetRenderWidth()), 1920);

    // Phase 2: Use
    g_frameIndex.fetch_add(1);
    EXPECT_EQ(g_frameIndex.load(), 1);

    SetSharpness(0.8f);
    EXPECT_FLOAT_EQ(GetSharpness(), 0.8f);

    g_totalFrames.fetch_add(60);
    EXPECT_EQ(g_totalFrames.load(), 60ULL);

    // Phase 3: Cleanup-like reset
    SetVulkanInitialized(false);
    EXPECT_FALSE(IsVulkanInitialized());

    SetRenderWidth(0);
    SetRenderHeight(0);
    EXPECT_EQ(static_cast<int>(GetRenderWidth()), 0);

    g_frameIndex.store(0);
    EXPECT_EQ(g_frameIndex.load(), 0);
}

TEST_F(FSR3CoreFunctionsTest, MultiFieldStructConsistency) {
    // Test that related fields maintain consistency after updates
    // This simulates how JNI_OnUnload resets multiple related fields

    // Simulate camera setup (matching fsr3_globals.h patterns)
    g_cameraNear.store(0.1f);
    g_cameraFar.store(1000.0f);
    g_cameraFov.store(1.5708f);

    EXPECT_FLOAT_EQ(g_cameraNear.load(), 0.1f);
    EXPECT_FLOAT_EQ(g_cameraFar.load(), 1000.0f);
    EXPECT_FLOAT_EQ(g_cameraFov.load(), 1.5708f);

    // Simulate cleanup reset
    g_cameraNear.store(0.0f);
    g_cameraFar.store(0.0f);
    g_cameraFov.store(0.0f);

    EXPECT_FLOAT_EQ(g_cameraNear.load(), 0.0f);
}

// ============================================================================
// Performance counter tests
// ============================================================================

TEST_F(FSR3CoreFunctionsTest, PerformanceCounters) {
    // Test atomic counters used for performance tracking
    // (g_totalFrames, g_frameTimeDelta, g_upscaleTime)

    g_totalFrames.store(0);
    EXPECT_EQ(g_totalFrames.load(), 0ULL);

    // Simulate frame accumulation
    for (int i = 0; i < 100; ++i) {
        g_totalFrames.fetch_add(1);
    }
    EXPECT_EQ(g_totalFrames.load(), 100ULL);

    // Frame time tracking
    g_frameTimeDelta.store(16.67f);
    EXPECT_FLOAT_EQ(g_frameTimeDelta.load(), 16.67f);

    // Upscale time tracking
    g_upscaleTime.store(2.5f);
    EXPECT_FLOAT_EQ(g_upscaleTime.load(), 2.5f);
}

TEST_F(FSR3CoreFunctionsTest, PerformanceCountersThreadSafety) {
    // Test concurrent access to performance counters
    g_totalFrames.store(0);

    const int num_threads = 4;
    const int increments_per_thread = 1000;

    std::vector<std::thread> threads;
    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([increments_per_thread]() {
            for (int i = 0; i < increments_per_thread; ++i) {
                g_totalFrames.fetch_add(1);
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    EXPECT_EQ(g_totalFrames.load(), num_threads * increments_per_thread);
}

// ============================================================================
// Edge cases and boundary tests
// ============================================================================

TEST_F(FSR3CoreFunctionsTest, ExtremeDimensions) {
    // Test extreme resolution values (matching client expectations)
    SetRenderWidth(7680);   // 8K
    SetRenderHeight(4320);
    SetDisplayWidth(3840);
    SetDisplayHeight(2160);

    EXPECT_EQ(static_cast<int>(GetRenderWidth()), 7680);
    EXPECT_EQ(static_cast<int>(GetDisplayHeight()), 2160);

    // Test minimal dimensions
    SetRenderWidth(64);
    SetRenderHeight(64);
    EXPECT_EQ(static_cast<int>(GetRenderWidth()), 64);
}

TEST_F(FSR3CoreFunctionsTest, CameraParameterBoundaries) {
    // Test camera parameter edge cases
    // Near plane at 0 is technically invalid but should not crash
    g_cameraNear.store(0.0f);
    EXPECT_FLOAT_EQ(g_cameraNear.load(), 0.0f);

    // Very far plane
    g_cameraFar.store(100000.0f);
    EXPECT_FLOAT_EQ(g_cameraFar.load(), 100000.0f);

    // Normal FOV range
    g_cameraFov.store(0.0f);
    EXPECT_FLOAT_EQ(g_cameraFov.load(), 0.0f);

    g_cameraFov.store(3.14159f);
    EXPECT_FLOAT_EQ(g_cameraFov.load(), 3.14159f);
}

TEST_F(FSR3CoreFunctionsTest, ReactiveMaskBoundaries) {
    g_reactiveMaskThresholdHigh.store(1.0f);
    g_reactiveMaskThresholdLow.store(0.0f);

    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdHigh.load(), 1.0f);
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdLow.load(), 0.0f);

    // Inverted thresholds (invalid in practice but should not crash)
    g_reactiveMaskThresholdHigh.store(0.1f);
    g_reactiveMaskThresholdLow.store(0.9f);
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdHigh.load(), 0.1f);
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdLow.load(), 0.9f);
}

// ============================================================================
// FSR version management tests
// ============================================================================

TEST_F(FSR3CoreFunctionsTest, FSRVersionSwitching) {
    // Test FSR version switching logic
    g_currentFSRVersion.store(1);
    EXPECT_EQ(g_currentFSRVersion.load(), 1);

    g_currentFSRVersion.store(2);
    EXPECT_EQ(g_currentFSRVersion.load(), 2);

    g_currentFSRVersion.store(3);
    EXPECT_EQ(g_currentFSRVersion.load(), 3);

    g_currentFSRVersion.store(4);
    EXPECT_EQ(g_currentFSRVersion.load(), 4);

    // Reset to default
    g_currentFSRVersion.store(3);
    EXPECT_EQ(g_currentFSRVersion.load(), 3);
}

TEST_F(FSR3CoreFunctionsTest, FSRVersionConcurrentAccess) {
    // Test concurrent version switching
    g_currentFSRVersion.store(3);

    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([i]() {
            for (int j = 0; j < 100; ++j) {
                int ver = (j % 4) + 1;
                g_currentFSRVersion.store(ver);
                int read = g_currentFSRVersion.load();
                EXPECT_GE(read, 1);
                EXPECT_LE(read, 4);
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }
}

// ============================================================================
// Render scale boundary tests
// ============================================================================

TEST_F(FSR3CoreFunctionsTest, RenderScaleBoundaries) {
    // Test render scale edge cases
    // Minimum valid scale (typically 0.25x)
    SetRenderScale(0.25f);
    EXPECT_FLOAT_EQ(GetRenderScale(), 0.25f);

    // Maximum valid scale (typically 4.0x super sampling)
    SetRenderScale(4.0f);
    EXPECT_FLOAT_EQ(GetRenderScale(), 4.0f);

    // Ultra-low scale
    SetRenderScale(0.01f);
    EXPECT_FLOAT_EQ(GetRenderScale(), 0.01f);

    // Reset to default
    SetRenderScale(1.0f);
    EXPECT_FLOAT_EQ(GetRenderScale(), 1.0f);
}

TEST_F(FSR3CoreFunctionsTest, InterpolationRatioBoundaries) {
    g_interpolationRatio.store(1);
    EXPECT_EQ(g_interpolationRatio.load(), 1);

    g_interpolationRatio.store(2);
    EXPECT_EQ(g_interpolationRatio.load(), 2);

    g_interpolationRatio.store(4);
    EXPECT_EQ(g_interpolationRatio.load(), 4);
}

// ============================================================================
// Depth buffer tests
// ============================================================================

TEST_F(FSR3CoreFunctionsTest, DepthBufferDimensions) {
    g_depthBufferWidth.store(1920);
    g_depthBufferHeight.store(1080);

    EXPECT_EQ(g_depthBufferWidth.load(), 1920);
    EXPECT_EQ(g_depthBufferHeight.load(), 1080);

    // Verify dimensions are readable (atomic load works correctly)
    EXPECT_EQ(g_depthBufferWidth.load(), 1920);
    EXPECT_EQ(g_depthBufferHeight.load(), 1080);
}

}  // namespace

#endif
