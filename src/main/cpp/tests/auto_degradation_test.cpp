// auto_degradation_test.cpp
// Unit tests for AutoDegradationManager pure-logic functions.
// Tests FPS calculation, sliding window updates, state machine
// transitions (degrade/upgrade/locked), target version selection,
// and performance trend detection — all pure-logic paths with no
// Vulkan/GL/JNI runtime deps.
//
// Forward-declares the functions under test to avoid pulling in
// fsr_auto_degradation.h (which includes fsr_version_manager.h →
// Vulkan headers). The actual implementation is provided by
// auto_degradation_test_impl.cpp — a lightweight standalone copy
// of the production AutoDegradationManager functions.

#include <gtest/gtest.h>
#include <cmath>
#include <string>
#include <cstring>

// ============================================================================
// Forward declarations — functions under test
// ============================================================================
namespace fsr {
namespace auto_degradation_test {

enum class DegradationState {
    Normal,
    Warning,
    Degrading,
    Upgrading,
    Degraded,
    Locked
};

enum class FSRVersion {
    FSR1 = 1,
    FSR2 = 2,
    FSR2_2 = 3,
    FSR2_3 = 4,
    FSR3 = 5,
    FSR3_1 = 6,
    FSR3_1_5 = 7,
    FSR4 = 8,
    FSR4_1 = 9,
    RSR = 10,
    DirectSR = 11
};

struct AutoDegradationConfig {
    float minFpsThreshold = 30.0f;
    uint32_t framesBeforeDegradation = 60;
    float upgradeFpsThreshold = 50.0f;
    uint32_t framesBeforeUpgrade = 120;
    bool enabled = true;
    FSRVersion minimumVersion = FSRVersion::FSR1;
    FSRVersion maximumVersion = FSRVersion::FSR4_1;
};

struct PerformanceStats {
    float currentFPS = 0.0f;
    float averageFPS = 0.0f;
    float minFPS = 999.0f;
    float maxFPS = 0.0f;
    uint32_t lowFPSFrames = 0;
    uint32_t totalFrames = 0;
    double averageFrameTime = 0.0;
    double minFrameTime = 0.0;
    double maxFrameTime = 0.0;
};

// Core functions under test
float calculateFPS(const float* frameTimeWindow, size_t windowIndex, bool windowFull, size_t windowSize);
void updateSlidingWindow(float* frameTimeWindow, size_t& windowIndex, bool& windowFull, size_t windowSize, float frameTime);
bool shouldDegrade(bool configEnabled, DegradationState state, FSRVersion currentVersion, FSRVersion minimumVersion);
bool shouldUpgrade(bool configEnabled, DegradationState state, FSRVersion currentVersion, FSRVersion maximumVersion);
FSRVersion getTargetVersion(DegradationState state, FSRVersion currentVersion, FSRVersion minimumVersion, FSRVersion maximumVersion);
bool isPerformanceTrendingDown(const float* frameTimeWindow, bool windowFull, size_t windowSize);
float calculateAverageFrameTime(const float* frameTimeWindow, size_t windowIndex, bool windowFull, size_t windowSize);

// Config helpers
bool isWithinWarningRange(float fps, float minFpsThreshold);

}  // namespace auto_degradation_test
}  // namespace fsr

namespace {

using DegradationState = fsr::auto_degradation_test::DegradationState;
using FSRVersion = fsr::auto_degradation_test::FSRVersion;

static constexpr size_t SLIDING_WINDOW_SIZE = 120;
static constexpr float WARNING_BUFFER = 5.0f;

// ============================================================================
// FPS Calculation
// ============================================================================

TEST(AutoDegFPSTest, EmptyWindowReturnsDefaultFPS) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    float fps = fsr::auto_degradation_test::calculateFPS(window, 0, false, SLIDING_WINDOW_SIZE);
    EXPECT_FLOAT_EQ(fps, 60.0f);
}

TEST(AutoDegFPSTest, PartialWindowCalculatesFPS) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    // Fill first 10 entries with 16.67ms per frame (~60 FPS)
    for (size_t i = 0; i < 10; ++i) {
        window[i] = 16.67f;
    }
    float fps = fsr::auto_degradation_test::calculateFPS(window, 10, false, SLIDING_WINDOW_SIZE);
    // 1000 / 16.67 ≈ 60.0
    EXPECT_NEAR(fps, 60.0f, 0.5f);
}

TEST(AutoDegFPSTest, FullWindowCalculatesFPS) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    // Fill entire window with 33.33ms per frame (~30 FPS)
    for (size_t i = 0; i < SLIDING_WINDOW_SIZE; ++i) {
        window[i] = 33.33f;
    }
    float fps = fsr::auto_degradation_test::calculateFPS(window, 0, true, SLIDING_WINDOW_SIZE);
    EXPECT_NEAR(fps, 30.0f, 0.5f);
}

TEST(AutoDegFPSTest, HighFrameTimeLowFPS) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < 30; ++i) {
        window[i] = 50.0f;  // 50ms = 20 FPS
    }
    float fps = fsr::auto_degradation_test::calculateFPS(window, 30, false, SLIDING_WINDOW_SIZE);
    EXPECT_NEAR(fps, 20.0f, 0.5f);
}

TEST(AutoDegFPSTest, VeryLowFrameTimeHighFPS) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < 30; ++i) {
        window[i] = 5.0f;  // 5ms = 200 FPS
    }
    float fps = fsr::auto_degradation_test::calculateFPS(window, 30, false, SLIDING_WINDOW_SIZE);
    EXPECT_NEAR(fps, 200.0f, 1.0f);
}

TEST(AutoDegFPSTest, ZeroAverageFrameTimeReturnsDefault) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    // window[0] = 0 means avg frame time is 0 → return default 60
    float fps = fsr::auto_degradation_test::calculateFPS(window, 1, false, SLIDING_WINDOW_SIZE);
    EXPECT_FLOAT_EQ(fps, 60.0f);
}

// ============================================================================
// Sliding Window Update
// ============================================================================

TEST(AutoDegSlidingWindowTest, BasicUpdate) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    size_t index = 0;
    bool full = false;

    fsr::auto_degradation_test::updateSlidingWindow(window, index, full, SLIDING_WINDOW_SIZE, 16.67f);

    EXPECT_EQ(window[0], 16.67f);
    EXPECT_EQ(index, 1u);
    EXPECT_FALSE(full);
}

TEST(AutoDegSlidingWindowTest, WrapAroundDetected) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    size_t index = SLIDING_WINDOW_SIZE - 1;
    bool full = false;

    fsr::auto_degradation_test::updateSlidingWindow(window, index, full, SLIDING_WINDOW_SIZE, 16.67f);

    EXPECT_EQ(window[SLIDING_WINDOW_SIZE - 1], 16.67f);
    EXPECT_EQ(index, 0u);  // Wraps to 0
    EXPECT_TRUE(full);
}

TEST(AutoDegSlidingWindowTest, MultipleWrites) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    size_t index = 0;
    bool full = false;

    for (int i = 0; i < 5; ++i) {
        fsr::auto_degradation_test::updateSlidingWindow(window, index, full, SLIDING_WINDOW_SIZE, static_cast<float>(i) * 10.0f);
    }

    EXPECT_EQ(index, 5u);
    EXPECT_FALSE(full);
    EXPECT_FLOAT_EQ(window[0], 0.0f);
    EXPECT_FLOAT_EQ(window[4], 40.0f);
}

TEST(AutoDegSlidingWindowTest, FullCyclePreservesCorrectCount) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    size_t index = 0;
    bool full = false;

    for (size_t i = 0; i < SLIDING_WINDOW_SIZE + 10; ++i) {
        fsr::auto_degradation_test::updateSlidingWindow(window, index, full, SLIDING_WINDOW_SIZE, 16.67f);
    }

    EXPECT_EQ(index, 10u);  // 10 extra after full cycle
    EXPECT_TRUE(full);
}

// ============================================================================
// Should Degrade / Should Upgrade
// ============================================================================

TEST(AutoDegShouldDegradeTest, DisabledReturnsFalse) {
    EXPECT_FALSE(fsr::auto_degradation_test::shouldDegrade(
        false, DegradationState::Degrading, FSRVersion::FSR3, FSRVersion::FSR1));
}

TEST(AutoDegShouldDegradeTest, LockedReturnsFalse) {
    EXPECT_FALSE(fsr::auto_degradation_test::shouldDegrade(
        true, DegradationState::Locked, FSRVersion::FSR3, FSRVersion::FSR1));
}

TEST(AutoDegShouldDegradeTest, NormalStateReturnsFalse) {
    EXPECT_FALSE(fsr::auto_degradation_test::shouldDegrade(
        true, DegradationState::Normal, FSRVersion::FSR3, FSRVersion::FSR1));
}

TEST(AutoDegShouldDegradeTest, DegradingStateReturnsTrue) {
    EXPECT_TRUE(fsr::auto_degradation_test::shouldDegrade(
        true, DegradationState::Degrading, FSRVersion::FSR3, FSRVersion::FSR1));
}

TEST(AutoDegShouldDegradeTest, AtMinimumVersionReturnsFalse) {
    EXPECT_FALSE(fsr::auto_degradation_test::shouldDegrade(
        true, DegradationState::Degrading, FSRVersion::FSR1, FSRVersion::FSR1));
}

TEST(AutoDegShouldUpgradeTest, DisabledReturnsFalse) {
    EXPECT_FALSE(fsr::auto_degradation_test::shouldUpgrade(
        false, DegradationState::Upgrading, FSRVersion::FSR3, FSRVersion::FSR4_1));
}

TEST(AutoDegShouldUpgradeTest, LockedReturnsFalse) {
    EXPECT_FALSE(fsr::auto_degradation_test::shouldUpgrade(
        true, DegradationState::Locked, FSRVersion::FSR3, FSRVersion::FSR4_1));
}

TEST(AutoDegShouldUpgradeTest, UpgradingStateReturnsTrue) {
    EXPECT_TRUE(fsr::auto_degradation_test::shouldUpgrade(
        true, DegradationState::Upgrading, FSRVersion::FSR3, FSRVersion::FSR4_1));
}

TEST(AutoDegShouldUpgradeTest, AtMaximumVersionReturnsFalse) {
    EXPECT_FALSE(fsr::auto_degradation_test::shouldUpgrade(
        true, DegradationState::Upgrading, FSRVersion::FSR4_1, FSRVersion::FSR4_1));
}

// ============================================================================
// Target Version Selection
// ============================================================================

TEST(AutoDegTargetVersionTest, DegradeReturnsPreviousVersion) {
    FSRVersion target = fsr::auto_degradation_test::getTargetVersion(
        DegradationState::Degrading, FSRVersion::FSR3, FSRVersion::FSR1, FSRVersion::FSR4_1);
    EXPECT_EQ(target, FSRVersion::FSR2_3);  // FSR3 (5) → FSR2_3 (4)
}

TEST(AutoDegTargetVersionTest, UpgradeReturnsNextVersion) {
    FSRVersion target = fsr::auto_degradation_test::getTargetVersion(
        DegradationState::Upgrading, FSRVersion::FSR3, FSRVersion::FSR1, FSRVersion::FSR4_1);
    EXPECT_EQ(target, FSRVersion::FSR3_1);  // FSR3 (5) → FSR3_1 (6)
}

TEST(AutoDegTargetVersionTest, DegradeClampedToMinimum) {
    FSRVersion target = fsr::auto_degradation_test::getTargetVersion(
        DegradationState::Degrading, FSRVersion::FSR2, FSRVersion::FSR1, FSRVersion::FSR4_1);
    EXPECT_EQ(target, FSRVersion::FSR1);  // FSR2 (2) → FSR1 (1)
}

TEST(AutoDegTargetVersionTest, UpgradeClampedToMaximum) {
    FSRVersion target = fsr::auto_degradation_test::getTargetVersion(
        DegradationState::Upgrading, FSRVersion::FSR4, FSRVersion::FSR1, FSRVersion::FSR4);
    EXPECT_EQ(target, FSRVersion::FSR4);  // Already at max
}

TEST(AutoDegTargetVersionTest, NormalStateReturnsCurrent) {
    FSRVersion target = fsr::auto_degradation_test::getTargetVersion(
        DegradationState::Normal, FSRVersion::FSR3, FSRVersion::FSR1, FSRVersion::FSR4_1);
    EXPECT_EQ(target, FSRVersion::FSR3);
}

TEST(AutoDegTargetVersionTest, WarningStateReturnsCurrent) {
    FSRVersion target = fsr::auto_degradation_test::getTargetVersion(
        DegradationState::Warning, FSRVersion::FSR3, FSRVersion::FSR1, FSRVersion::FSR4_1);
    EXPECT_EQ(target, FSRVersion::FSR3);
}

// ============================================================================
// Performance Trend Detection
// ============================================================================

TEST(AutoDegTrendTest, NotFullReturnsFalse) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < SLIDING_WINDOW_SIZE / 2; ++i) {
        window[i] = 16.67f;
    }
    EXPECT_FALSE(fsr::auto_degradation_test::isPerformanceTrendingDown(window, false, SLIDING_WINDOW_SIZE));
}

TEST(AutoDegTrendTest, SteadyPerformanceNotTrending) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < SLIDING_WINDOW_SIZE; ++i) {
        window[i] = 16.67f;
    }
    EXPECT_FALSE(fsr::auto_degradation_test::isPerformanceTrendingDown(window, true, SLIDING_WINDOW_SIZE));
}

TEST(AutoDegTrendTest, IncreasingFrameTimesTrendingDown) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < SLIDING_WINDOW_SIZE; ++i) {
        // First half: 16.67ms, second half: 25ms (50% increase → above 20% threshold)
        window[i] = (i < SLIDING_WINDOW_SIZE / 2) ? 16.67f : 25.0f;
    }
    EXPECT_TRUE(fsr::auto_degradation_test::isPerformanceTrendingDown(window, true, SLIDING_WINDOW_SIZE));
}

TEST(AutoDegTrendTest, SmallIncreaseNotTrending) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < SLIDING_WINDOW_SIZE; ++i) {
        // First half: 16.67ms, second half: 18ms (8% increase → below 20% threshold)
        window[i] = (i < SLIDING_WINDOW_SIZE / 2) ? 16.67f : 18.0f;
    }
    EXPECT_FALSE(fsr::auto_degradation_test::isPerformanceTrendingDown(window, true, SLIDING_WINDOW_SIZE));
}

TEST(AutoDegTrendTest, ImprovingPerformanceNotTrending) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < SLIDING_WINDOW_SIZE; ++i) {
        // First half: 25ms, second half: 16.67ms (improving)
        window[i] = (i < SLIDING_WINDOW_SIZE / 2) ? 25.0f : 16.67f;
    }
    EXPECT_FALSE(fsr::auto_degradation_test::isPerformanceTrendingDown(window, true, SLIDING_WINDOW_SIZE));
}

// ============================================================================
// Average Frame Time Calculation
// ============================================================================

TEST(AutoDegAvgFrameTimeTest, EmptyWindowReturnsZero) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    double avg = fsr::auto_degradation_test::calculateAverageFrameTime(window, 0, false, SLIDING_WINDOW_SIZE);
    EXPECT_DOUBLE_EQ(avg, 0.0);
}

TEST(AutoDegAvgFrameTimeTest, PartialWindow) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < 5; ++i) {
        window[i] = 10.0f;
    }
    double avg = fsr::auto_degradation_test::calculateAverageFrameTime(window, 5, false, SLIDING_WINDOW_SIZE);
    EXPECT_DOUBLE_EQ(avg, 10.0);
}

TEST(AutoDegAvgFrameTimeTest, FullWindow) {
    float window[SLIDING_WINDOW_SIZE] = {0};
    for (size_t i = 0; i < SLIDING_WINDOW_SIZE; ++i) {
        window[i] = 20.0f;
    }
    double avg = fsr::auto_degradation_test::calculateAverageFrameTime(window, 0, true, SLIDING_WINDOW_SIZE);
    EXPECT_DOUBLE_EQ(avg, 20.0);
}

// ============================================================================
// Warning Range Detection
// ============================================================================

TEST(AutoDegWarningTest, FpsBelowRangeReturnsFalse) {
    // fps = 25, threshold = 30 → below threshold, not in warning range
    EXPECT_FALSE(fsr::auto_degradation_test::isWithinWarningRange(25.0f, 30.0f));
}

TEST(AutoDegWarningTest, FpsInWarningRange) {
    // fps = 32, threshold = 30 → within [30, 35) warning range
    EXPECT_TRUE(fsr::auto_degradation_test::isWithinWarningRange(32.0f, 30.0f));
}

TEST(AutoDegWarningTest, FpsAtThresholdNotWarning) {
    // fps = 30, threshold = 30 → exactly at threshold, not above
    EXPECT_FALSE(fsr::auto_degradation_test::isWithinWarningRange(30.0f, 30.0f));
}

TEST(AutoDegWarningTest, FpsAboveWarningRange) {
    // fps = 40, threshold = 30 → above 35, not in warning range
    EXPECT_FALSE(fsr::auto_degradation_test::isWithinWarningRange(40.0f, 30.0f));
}

}  // namespace