#ifndef FSR3_GLOBALS_TEST_CPP
#define FSR3_GLOBALS_TEST_CPP

// The whole point of this test file is to exercise the global atomics
// directly. The deprecation messages tell callers to go through
// FSR3ContextManager, which would defeat the purpose of the test (and
// would also require more elaborate setup to instantiate the manager).
// Silence C4996 for the test TU.
#ifdef _MSC_VER
#pragma warning(disable: 4996)
#endif

#include <gtest/gtest.h>
#include <atomic>
#include <thread>
#include <vector>
#include <array>
#include "fsr3_globals.h"

namespace {

class FSR3GlobalsTest : public ::testing::Test {
protected:
    void SetUp() override {
    }

    void TearDown() override {
    }
};

TEST_F(FSR3GlobalsTest, AtomicRenderDimensions) {
    // Test the underlying atomic directly; GetRenderWidth/Height go through
    // FSR3ContextManager which requires complex initialization.
    int width = g_renderWidth.load();
    int height = g_renderHeight.load();
    EXPECT_GE(width, 64);
    EXPECT_GE(height, 64);
    EXPECT_LE(width, 16384);
    EXPECT_LE(height, 16384);
}

TEST_F(FSR3GlobalsTest, AtomicDisplayDimensions) {
    // Test the underlying atomic directly; GetDisplayWidth/Height go through
    // FSR3ContextManager which requires complex initialization.
    int width = g_displayWidth.load();
    int height = g_displayHeight.load();
    EXPECT_GE(width, 64);
    EXPECT_GE(height, 64);
    EXPECT_LE(width, 16384);
    EXPECT_LE(height, 16384);
}

TEST_F(FSR3GlobalsTest, AtomicFrameIndex) {
    g_frameIndex.store(0);
    EXPECT_EQ(g_frameIndex.load(), 0);

    g_frameIndex.fetch_add(1);
    EXPECT_EQ(g_frameIndex.load(), 1);

    g_frameIndex.fetch_sub(1);
    EXPECT_EQ(g_frameIndex.load(), 0);
}

TEST_F(FSR3GlobalsTest, AtomicSharpness) {
    SetSharpness(0.5f);
    EXPECT_FLOAT_EQ(GetSharpness(), 0.5f);

    SetSharpness(1.0f);
    EXPECT_FLOAT_EQ(GetSharpness(), 1.0f);
}

TEST_F(FSR3GlobalsTest, AtomicBoolFlags) {
    SetResetHistory(false);
    EXPECT_FALSE(IsResetHistoryRequested());

    RequestResetHistory();
    EXPECT_TRUE(IsResetHistoryRequested());

    g_depthInverted.store(true);
    EXPECT_TRUE(g_depthInverted.load());
}

TEST_F(FSR3GlobalsTest, AtomicCameraParams) {
    g_cameraNear.store(0.1f);
    g_cameraFar.store(1000.0f);
    g_cameraFov.store(1.5708f);

    EXPECT_FLOAT_EQ(g_cameraNear.load(), 0.1f);
    EXPECT_FLOAT_EQ(g_cameraFar.load(), 1000.0f);
    EXPECT_FLOAT_EQ(g_cameraFov.load(), 1.5708f);
}

TEST_F(FSR3GlobalsTest, AtomicTotalFrames) {
    g_totalFrames.store(0);
    EXPECT_EQ(g_totalFrames.load(), 0ULL);

    g_totalFrames.fetch_add(100);
    EXPECT_EQ(g_totalFrames.load(), 100ULL);

    g_totalFrames.fetch_add(50);
    EXPECT_EQ(g_totalFrames.load(), 150ULL);
}

TEST_F(FSR3GlobalsTest, AtomicJitter) {
    g_jitterX.store(0.5f);
    g_jitterY.store(0.25f);

    EXPECT_FLOAT_EQ(g_jitterX.load(), 0.5f);
    EXPECT_FLOAT_EQ(g_jitterY.load(), 0.25f);
}

TEST_F(FSR3GlobalsTest, AtomicInitializedFlags) {
    SetVulkanInitialized(false);
    g_vkBackendInitialized.store(false);

    EXPECT_FALSE(IsVulkanInitialized());
    EXPECT_FALSE(g_vkBackendInitialized.load());

    SetVulkanInitialized(true);
    EXPECT_TRUE(IsVulkanInitialized());
}

TEST_F(FSR3GlobalsTest, AtomicFSRVersion) {
    g_currentFSRVersion.store(3);
    EXPECT_EQ(g_currentFSRVersion.load(), 3);

    g_currentFSRVersion.store(4);
    EXPECT_EQ(g_currentFSRVersion.load(), 4);
}

TEST_F(FSR3GlobalsTest, ThreadSafeRenderWidth) {
    SetRenderWidth(1920);

    std::atomic<int> max_value{0};
    std::atomic<int> min_value{100000};

    std::vector<std::thread> threads;
    const int num_threads = 4;
    const int iterations = 1000;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&max_value, &min_value, t, iterations]() {
            for (int i = 0; i < iterations; ++i) {
                int val = static_cast<int>(GetRenderWidth());
                max_value.store(std::max(max_value.load(), val));
                min_value.store(std::min(min_value.load(), val));
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    EXPECT_EQ(static_cast<int>(GetRenderWidth()), 1920);
}

TEST_F(FSR3GlobalsTest, ThreadSafeFrameIndex) {
    g_frameIndex.store(0);

    const int num_threads = 4;
    const int increments_per_thread = 1000;

    std::vector<std::thread> threads;
    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([increments_per_thread]() {
            for (int i = 0; i < increments_per_thread; ++i) {
                g_frameIndex.fetch_add(1);
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    EXPECT_EQ(g_frameIndex.load(), num_threads * increments_per_thread);
}

TEST_F(FSR3GlobalsTest, AtomicHDREnabled) {
    SetHDREnabled(false);
    EXPECT_FALSE(IsHDREnabled());

    SetHDREnabled(true);
    EXPECT_TRUE(IsHDREnabled());
}

TEST_F(FSR3GlobalsTest, AtomicFrameGenerationEnabled) {
    SetFrameGenerationEnabled(true);
    EXPECT_TRUE(IsFrameGenerationEnabled());

    SetFrameGenerationEnabled(false);
    EXPECT_FALSE(IsFrameGenerationEnabled());
}

TEST_F(FSR3GlobalsTest, AtomicReactiveMaskDimensions) {
    g_reactiveMaskWidth.store(1920);
    g_reactiveMaskHeight.store(1080);

    EXPECT_EQ(g_reactiveMaskWidth.load(), 1920);
    EXPECT_EQ(g_reactiveMaskHeight.load(), 1080);
}

TEST_F(FSR3GlobalsTest, AtomicReactiveMaskThresholds) {
    g_reactiveMaskThresholdHigh.store(0.8f);
    g_reactiveMaskThresholdLow.store(0.2f);

    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdHigh.load(), 0.8f);
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdLow.load(), 0.2f);

    g_reactiveMaskThresholdHigh.store(1.0f);
    g_reactiveMaskThresholdLow.store(0.0f);

    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdHigh.load(), 1.0f);
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdLow.load(), 0.0f);
}

TEST_F(FSR3GlobalsTest, AtomicUiOpacity) {
    g_uiOpacity.store(1.0f);
    EXPECT_FLOAT_EQ(g_uiOpacity.load(), 1.0f);

    g_uiOpacity.store(0.5f);
    EXPECT_FLOAT_EQ(g_uiOpacity.load(), 0.5f);

    g_uiOpacity.store(0.0f);
    EXPECT_FLOAT_EQ(g_uiOpacity.load(), 0.0f);
}

TEST_F(FSR3GlobalsTest, AtomicInterpolationRatio) {
    g_interpolationRatio.store(2);
    EXPECT_EQ(g_interpolationRatio.load(), 2);

    g_interpolationRatio.store(3);
    EXPECT_EQ(g_interpolationRatio.load(), 3);
}

TEST_F(FSR3GlobalsTest, AtomicFsr4Initialized) {
    SetFSR4Initialized(false);
    EXPECT_FALSE(IsFSR4Initialized());

    SetFSR4Initialized(true);
    EXPECT_TRUE(IsFSR4Initialized());
}

TEST_F(FSR3GlobalsTest, MultipleFlagsConcurrent) {
    SetFrameGenerationEnabled(true);
    SetFSR4Initialized(false);
    SetHDREnabled(false);

    std::vector<std::thread> threads;
    for (int i = 0; i < 10; ++i) {
        threads.emplace_back([]() {
            for (int j = 0; j < 100; ++j) {
                SetFrameGenerationEnabled(true);
                SetFSR4Initialized(j % 2 == 0);
                SetHDREnabled(j % 3 == 0);
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    EXPECT_TRUE(IsFrameGenerationEnabled());
}

TEST_F(FSR3GlobalsTest, AtomicDepthBufferDimensions) {
    g_depthBufferWidth.store(1920);
    g_depthBufferHeight.store(1080);

    EXPECT_EQ(g_depthBufferWidth.load(), 1920);
    EXPECT_EQ(g_depthBufferHeight.load(), 1080);
}

TEST_F(FSR3GlobalsTest, AtomicUseReverseZ) {
    g_useReverseZ.store(true);
    EXPECT_TRUE(g_useReverseZ.load());

    g_useReverseZ.store(false);
    EXPECT_FALSE(g_useReverseZ.load());
}

TEST_F(FSR3GlobalsTest, AtomicAutoDetectTransparency) {
    g_autoDetectTransparency.store(true);
    EXPECT_TRUE(g_autoDetectTransparency.load());

    g_autoDetectTransparency.store(false);
    EXPECT_FALSE(g_autoDetectTransparency.load());
}

TEST_F(FSR3GlobalsTest, AtomicUseAlphaBlend) {
    g_useAlphaBlend.store(false);
    EXPECT_FALSE(g_useAlphaBlend.load());

    g_useAlphaBlend.store(true);
    EXPECT_TRUE(g_useAlphaBlend.load());
}

TEST_F(FSR3GlobalsTest, AtomicFrameTimeDelta) {
    g_frameTimeDelta.store(16.67f);
    EXPECT_FLOAT_EQ(g_frameTimeDelta.load(), 16.67f);

    g_frameTimeDelta.store(33.33f);
    EXPECT_FLOAT_EQ(g_frameTimeDelta.load(), 33.33f);
}

TEST_F(FSR3GlobalsTest, AtomicUpscaleTime) {
    g_upscaleTime.store(0.0f);
    EXPECT_FLOAT_EQ(g_upscaleTime.load(), 0.0f);

    g_upscaleTime.store(2.5f);
    EXPECT_FLOAT_EQ(g_upscaleTime.load(), 2.5f);
}

TEST_F(FSR3GlobalsTest, AtomicRenderScale) {
    SetRenderScale(1.0f);
    EXPECT_FLOAT_EQ(GetRenderScale(), 1.0f);

    SetRenderScale(0.58f);
    EXPECT_FLOAT_EQ(GetRenderScale(), 0.58f);
}

TEST_F(FSR3GlobalsTest, CurrentMVPPairRejectsShortInputWithoutPartialUpdate) {
    std::array<float, 16> originalView{};
    std::array<float, 16> originalProj{};
    originalView.fill(1.0f);
    originalProj.fill(2.0f);
    ASSERT_TRUE(SetCurrentMVPMatrices(
        originalView.data(), originalProj.data(), originalView.size(), originalProj.size()));

    std::array<float, 16> replacement{};
    replacement.fill(9.0f);
    EXPECT_FALSE(SetCurrentMVPMatrices(replacement.data(), replacement.data(), 15, 16));

    std::array<float, 16> actualView{};
    std::array<float, 16> actualProj{};
    GetCurrentViewMatrix(actualView.data());
    GetCurrentProjMatrix(actualProj.data());
    EXPECT_EQ(actualView, originalView);
    EXPECT_EQ(actualProj, originalProj);
}

TEST_F(FSR3GlobalsTest, PreviousMVPPairRejectsNullInputWithoutPartialUpdate) {
    std::array<float, 16> originalView{};
    std::array<float, 16> originalProj{};
    originalView.fill(3.0f);
    originalProj.fill(4.0f);
    ASSERT_TRUE(SetPreviousMVPMatrices(
        originalView.data(), originalProj.data(), originalView.size(), originalProj.size()));

    std::array<float, 16> replacement{};
    replacement.fill(8.0f);
    EXPECT_FALSE(SetPreviousMVPMatrices(nullptr, replacement.data(), 16, 16));

    std::array<float, 16> actualView{};
    std::array<float, 16> actualProj{};
    GetPreviousViewMatrix(actualView.data());
    GetPreviousProjMatrix(actualProj.data());
    EXPECT_EQ(actualView, originalView);
    EXPECT_EQ(actualProj, originalProj);
}

}

#endif

