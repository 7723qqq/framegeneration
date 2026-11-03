// fsr4_frame_pacing_test.cpp
// Unit tests for FSR4 frame pacing utility functions.
// Tests P95/P99 percentile calculation, average calculation, variance/std dev,
// time conversion helpers, dropped frame detection, remaining time estimation,
// and JitterCalculator (record/getJitter/getAverageFrameTime/reset).
//
// Pure-logic: no JNI, no Vulkan, no GL, no Win32 runtime deps.
// Forward-declares the helper functions to avoid pulling in fsr4_frame_pacing.h
// (which would bring Win32-specific headers). The actual implementation is
// provided by fsr4_frame_pacing_test_impl.cpp — a lightweight standalone copy
// of the production frame pacing utility functions.

#include <gtest/gtest.h>
#include <cstdint>
#include <deque>
#include <vector>
#include <cmath>
#include <algorithm>

// ============================================================================
// Forward declarations — functions and structs under test
// ============================================================================
#include "fsr4_frame_pacing_test_types.h"

namespace fsr4 {
namespace frame_pacing_test {

// Percentile calculations
uint64_t calculatePercentile(const std::vector<uint64_t>& sortedValues, size_t percentile);
uint64_t calculateP95(const std::deque<uint64_t>& values);
uint64_t calculateP99(const std::deque<uint64_t>& values);

// Average calculation
uint64_t calculateAverage(const std::deque<uint64_t>& values);

// Variance and standard deviation
double calculateVariance(const std::deque<uint64_t>& values);
uint64_t calculateStdDev(const std::deque<uint64_t>& values);

// Time conversion helpers
double nsToMs(uint64_t ns);
uint64_t msToNs(double ms);

// Dropped frame detection
bool isDroppedFrame(uint64_t totalTimeNs, float targetFrameTimeMs);

// Remaining time estimation
uint64_t estimateRemainingTime(const std::deque<FrameTimingData>& history, float targetFrameTimeMs);
}  // namespace frame_pacing_test
}  // namespace fsr4

namespace {

// ============================================================================
// P95 (95th Percentile) Calculation
// ============================================================================

TEST(P95CalculationTest, EmptyDequeReturnsZero) {
    std::deque<uint64_t> empty;
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(empty), 0u);
}

TEST(P95CalculationTest, SingleElementReturnsThatElement) {
    std::deque<uint64_t> single = {42};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(single), 42u);
}

TEST(P95CalculationTest, TwoElementsReturnsUpper) {
    // P95 of 2 elements: index = 2 * 95 / 100 = 1 (0-based)
    std::deque<uint64_t> values = {10, 100};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(values), 100u);
}

TEST(P95CalculationTest, AllEqualValues) {
    std::deque<uint64_t> values = {50, 50, 50, 50, 50};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(values), 50u);
}

TEST(P95CalculationTest, MonotonicallyIncreasing) {
    // Values 1..100: P95 index = 100 * 95 / 100 = 95 (0-based) → value 96
    std::deque<uint64_t> values;
    for (uint64_t i = 1; i <= 100; ++i) {
        values.push_back(i);
    }
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(values), 96u);
}

TEST(P95CalculationTest, TwentyElementsExactP95) {
    // 20 elements: index = 20 * 95 / 100 = 19 (0-based) → last element
    std::deque<uint64_t> values = {
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
        11, 12, 13, 14, 15, 16, 17, 18, 19, 200
    };
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(values), 200u);
}

TEST(P95CalculationTest, LargeValues) {
    std::deque<uint64_t> values;
    for (uint64_t i = 1; i <= 1000; ++i) {
        values.push_back(i * 1000000);  // Values in ns range
    }
    // Sorted ascending, 1000 * 95 / 100 = 950 (0-based) → 951 * 1000000
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(values), 951000000u);
}

TEST(P95CalculationTest, UnsortedInputIsSorted) {
    // Input is unsorted; function must sort internally
    std::deque<uint64_t> values = {100, 10, 50, 90, 80, 20, 40, 30, 70, 60};
    // After sorting: 10, 20, 30, 40, 50, 60, 70, 80, 90, 100
    // P95 index = 10 * 95 / 100 = 9 → value 100
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(values), 100u);
}

// ============================================================================
// P99 (99th Percentile) Calculation
// ============================================================================

TEST(P99CalculationTest, EmptyDequeReturnsZero) {
    std::deque<uint64_t> empty;
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP99(empty), 0u);
}

TEST(P99CalculationTest, SingleElementReturnsThatElement) {
    std::deque<uint64_t> single = {99};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP99(single), 99u);
}

TEST(P99CalculationTest, OneHundredElements) {
    // Values 1..100: P99 index = 100 * 99 / 100 = 99 (0-based) → value 100
    std::deque<uint64_t> values;
    for (uint64_t i = 1; i <= 100; ++i) {
        values.push_back(i);
    }
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP99(values), 100u);
}

TEST(P99CalculationTest, P99GreaterOrEqualP95) {
    std::deque<uint64_t> values;
    for (uint64_t i = 1; i <= 200; ++i) {
        values.push_back(i);
    }
    uint64_t p95 = fsr4::frame_pacing_test::calculateP95(values);
    uint64_t p99 = fsr4::frame_pacing_test::calculateP99(values);
    EXPECT_GE(p99, p95);
}

// ============================================================================
// Average Calculation
// ============================================================================

TEST(AverageCalculationTest, EmptyDequeReturnsZero) {
    std::deque<uint64_t> empty;
    EXPECT_EQ(fsr4::frame_pacing_test::calculateAverage(empty), 0u);
}

TEST(AverageCalculationTest, SingleElementReturnsThatElement) {
    std::deque<uint64_t> single = {100};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateAverage(single), 100u);
}

TEST(AverageCalculationTest, MultipleElements) {
    std::deque<uint64_t> values = {10, 20, 30, 40, 50};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateAverage(values), 30u);
}

TEST(AverageCalculationTest, AllZeroValues) {
    std::deque<uint64_t> values = {0, 0, 0, 0};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateAverage(values), 0u);
}

TEST(AverageCalculationTest, LargeValues) {
    std::deque<uint64_t> values = {1000000000, 2000000000, 3000000000};
    // Average = (1+2+3) * 10^9 / 3 = 2 * 10^9
    EXPECT_EQ(fsr4::frame_pacing_test::calculateAverage(values), 2000000000u);
}

TEST(AverageCalculationTest, IntegerTruncation) {
    // 10 / 3 = 3 (integer division truncation)
    std::deque<uint64_t> values = {1, 2, 3, 4};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateAverage(values), 2u);
}

// ============================================================================
// Variance Calculation
// ============================================================================

TEST(VarianceCalculationTest, EmptyDequeReturnsZero) {
    std::deque<uint64_t> empty;
    EXPECT_DOUBLE_EQ(fsr4::frame_pacing_test::calculateVariance(empty), 0.0);
}

TEST(VarianceCalculationTest, SingleElementReturnsZero) {
    std::deque<uint64_t> single = {100};
    EXPECT_DOUBLE_EQ(fsr4::frame_pacing_test::calculateVariance(single), 0.0);
}

TEST(VarianceCalculationTest, TwoElements) {
    // Values: {0, 10} → mean = 5, variance = ((0-5)^2 + (10-5)^2) / 2 = 25
    std::deque<uint64_t> values = {0, 10};
    EXPECT_DOUBLE_EQ(fsr4::frame_pacing_test::calculateVariance(values), 25.0);
}

TEST(VarianceCalculationTest, ConstantValuesZeroVariance) {
    std::deque<uint64_t> values = {50, 50, 50, 50, 50};
    EXPECT_DOUBLE_EQ(fsr4::frame_pacing_test::calculateVariance(values), 0.0);
}

// ============================================================================
// Standard Deviation Calculation
// ============================================================================

TEST(StdDevCalculationTest, EmptyDequeReturnsZero) {
    std::deque<uint64_t> empty;
    EXPECT_EQ(fsr4::frame_pacing_test::calculateStdDev(empty), 0u);
}

TEST(StdDevCalculationTest, SingleElementReturnsZero) {
    std::deque<uint64_t> single = {100};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateStdDev(single), 0u);
}

TEST(StdDevCalculationTest, TwoElements) {
    // Values: {0, 10} → variance = 25, stddev = 5
    std::deque<uint64_t> values = {0, 10};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateStdDev(values), 5u);
}

TEST(StdDevCalculationTest, ConstantValuesZeroStdDev) {
    std::deque<uint64_t> values = {100, 100, 100};
    EXPECT_EQ(fsr4::frame_pacing_test::calculateStdDev(values), 0u);
}

// ============================================================================
// Time Conversion Helpers
// ============================================================================

TEST(NsToMsTest, Zero) {
    EXPECT_DOUBLE_EQ(fsr4::frame_pacing_test::nsToMs(0), 0.0);
}

TEST(NsToMsTest, OneMs) {
    EXPECT_DOUBLE_EQ(fsr4::frame_pacing_test::nsToMs(1000000), 1.0);
}

TEST(NsToMsTest, SixteenMs) {
    EXPECT_DOUBLE_EQ(fsr4::frame_pacing_test::nsToMs(16666666), 16.666666);
}

TEST(NsToMsTest, LargeValue) {
    EXPECT_DOUBLE_EQ(fsr4::frame_pacing_test::nsToMs(1000000000), 1000.0);
}

TEST(MsToNsTest, Zero) {
    EXPECT_EQ(fsr4::frame_pacing_test::msToNs(0.0), 0u);
}

TEST(MsToNsTest, OneMs) {
    EXPECT_EQ(fsr4::frame_pacing_test::msToNs(1.0), 1000000u);
}

TEST(MsToNsTest, SixteenMs) {
    EXPECT_EQ(fsr4::frame_pacing_test::msToNs(16.666666), 16666666u);
}

TEST(MsToNsTest, LargeValue) {
    EXPECT_EQ(fsr4::frame_pacing_test::msToNs(1000.0), 1000000000u);
}

TEST(MsToNsRoundTripTest, NsToMsThenBack) {
    uint64_t original = 12345678;
    double ms = fsr4::frame_pacing_test::nsToMs(original);
    uint64_t roundTrip = fsr4::frame_pacing_test::msToNs(ms);
    // Round-trip through double may lose precision; verify within 1%
    double error = std::abs(static_cast<double>(static_cast<int64_t>(original - roundTrip)));
    double ratio = error / static_cast<double>(original);
    EXPECT_LT(ratio, 0.01);
}

// ============================================================================
// Dropped Frame Detection
// ============================================================================

TEST(DroppedFrameTest, NormalFrameNotDropped) {
    // 16.67ms target, frame at 15ms = not dropped
    EXPECT_FALSE(fsr4::frame_pacing_test::isDroppedFrame(15000000, 16.67f));
}

TEST(DroppedFrameTest, AtLimitNotDropped) {
    // 16.67ms * 3.0 = 50.01ms — exactly at the limit, should NOT be dropped
    // because isDroppedFrame checks if nsToMs > max, not >=
    EXPECT_FALSE(fsr4::frame_pacing_test::isDroppedFrame(50010000, 16.67f));
}

TEST(DroppedFrameTest, ExceedsLimitIsDropped) {
    // 16.67ms * 3.0 = 50.01ms — 51ms exceeds it
    EXPECT_TRUE(fsr4::frame_pacing_test::isDroppedFrame(51000000, 16.67f));
}

TEST(DroppedFrameTest, VeryLongFrameIsDropped) {
    EXPECT_TRUE(fsr4::frame_pacing_test::isDroppedFrame(200000000, 16.67f));  // 200ms
}

TEST(DroppedFrameTest, DifferentTargets) {
    // 30 FPS -> 33.33ms target, 3x = 99.99ms threshold
    EXPECT_FALSE(fsr4::frame_pacing_test::isDroppedFrame(99900000, 33.33f));   // 99.9ms < 99.99ms
    EXPECT_TRUE(fsr4::frame_pacing_test::isDroppedFrame(100000001, 33.33f));   // 100.000001ms > 99.99ms
}

// ============================================================================
// FramePacingConstants Values
// ============================================================================

TEST(FramePacingConstantsTest, MinHistorySizeIs30) {
    EXPECT_EQ(fsr4::frame_pacing_test::FramePacingConstants::MIN_HISTORY_SIZE, 30u);
}

TEST(FramePacingConstantsTest, MaxFrameTimeMultiplierIs3) {
    EXPECT_FLOAT_EQ(fsr4::frame_pacing_test::FramePacingConstants::MAX_FRAME_TIME_MULTIPLIER, 3.0f);
}

TEST(FramePacingConstantsTest, P95WeightIs1Point2) {
    EXPECT_FLOAT_EQ(fsr4::frame_pacing_test::FramePacingConstants::P95_WEIGHT, 1.2f);
}

TEST(FramePacingConstantsTest, JitterWeightIs0Point5) {
    EXPECT_FLOAT_EQ(fsr4::frame_pacing_test::FramePacingConstants::JITTER_WEIGHT, 0.5f);
}

TEST(FramePacingConstantsTest, BaseMarginMsIs0Point5) {
    EXPECT_FLOAT_EQ(fsr4::frame_pacing_test::FramePacingConstants::BASE_MARGIN_MS, 0.5f);
}

TEST(FramePacingConstantsTest, FpsWindowFramesIs120) {
    EXPECT_EQ(fsr4::frame_pacing_test::FramePacingConstants::FPS_WINDOW_FRAMES, 120u);
}

TEST(FramePacingConstantsTest, MaxJitterHistoryIs60) {
    EXPECT_EQ(fsr4::frame_pacing_test::FramePacingConstants::MAX_JITTER_HISTORY, 60u);
}

// ============================================================================
// Remaining Time Estimation
// ============================================================================

TEST(RemainingTimeTest, EmptyHistoryReturnsTargetFrameTime) {
    std::deque<fsr4::frame_pacing_test::FrameTimingData> empty;
    uint64_t estimated = fsr4::frame_pacing_test::estimateRemainingTime(empty, 16.67f);
    EXPECT_EQ(estimated, 16670000u);
}

TEST(RemainingTimeTest, SingleEntry) {
    std::deque<fsr4::frame_pacing_test::FrameTimingData> history;
    fsr4::frame_pacing_test::FrameTimingData data;
    data.renderTimeNs = 5000000;      // 5ms
    data.fsrInferenceNs = 3000000;    // 3ms
    history.push_back(data);

    uint64_t estimated = fsr4::frame_pacing_test::estimateRemainingTime(history, 16.67f);
    EXPECT_EQ(estimated, 8000000u);  // 8ms = 5ms + 3ms
}

TEST(RemainingTimeTest, MultipleEntriesAverage) {
    std::deque<fsr4::frame_pacing_test::FrameTimingData> history;

    auto makeData = [](uint64_t render, uint64_t fsr) {
        fsr4::frame_pacing_test::FrameTimingData d;
        d.renderTimeNs = render;
        d.fsrInferenceNs = fsr;
        return d;
    };

    history.push_back(makeData(4000000, 2000000));  // 6ms
    history.push_back(makeData(6000000, 4000000));  // 10ms
    history.push_back(makeData(5000000, 3000000));  // 8ms

    // Average render = 5ms, average FSR = 3ms → 8ms total
    uint64_t estimated = fsr4::frame_pacing_test::estimateRemainingTime(history, 16.67f);
    EXPECT_EQ(estimated, 8000000u);
}

TEST(RemainingTimeTest, ZeroValues) {
    std::deque<fsr4::frame_pacing_test::FrameTimingData> history;
    fsr4::frame_pacing_test::FrameTimingData data;
    data.renderTimeNs = 0;
    data.fsrInferenceNs = 0;
    history.push_back(data);

    uint64_t estimated = fsr4::frame_pacing_test::estimateRemainingTime(history, 16.67f);
    EXPECT_EQ(estimated, 0u);
}

// ============================================================================
// FramePacingStats Default Values
// ============================================================================

TEST(FramePacingStatsTest, DefaultValues) {
    fsr4::frame_pacing_test::FramePacingStats stats;
    EXPECT_FLOAT_EQ(stats.averageFps, 0.0f);
    EXPECT_FLOAT_EQ(stats.minFps, 0.0f);
    EXPECT_FLOAT_EQ(stats.maxFps, 0.0f);
    EXPECT_FLOAT_EQ(stats.fpsVariance, 0.0f);
    EXPECT_FLOAT_EQ(stats.averageFrameTimeMs, 0.0f);
    EXPECT_EQ(stats.averageRenderTimeNs, 0u);
    EXPECT_EQ(stats.averageFSRTimeNs, 0u);
    EXPECT_EQ(stats.averagePresentTimeNs, 0u);
    EXPECT_EQ(stats.p95FrameTimeNs, 0u);
    EXPECT_EQ(stats.p99FrameTimeNs, 0u);
}

// ============================================================================
// JitterCalculator — Initial State
// ============================================================================

TEST(JitterCalculatorTest, DefaultJitterIsZero) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    EXPECT_EQ(calc.getJitter(), 0u);
}

TEST(JitterCalculatorTest, DefaultAverageFrameTimeIsZero) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    EXPECT_EQ(calc.getAverageFrameTime(), 0u);
}

// ============================================================================
// JitterCalculator — recordFrameTime and getAverageFrameTime
// ============================================================================

TEST(JitterCalculatorTest, SingleFrameRecorded) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    calc.recordFrameTime(16666666);  // 16.67ms
    EXPECT_EQ(calc.getAverageFrameTime(), 16666666u);
    // Single frame: jitter needs at least 2 frames
    EXPECT_EQ(calc.getJitter(), 0u);
}

TEST(JitterCalculatorTest, TwoConstantFramesProducesZeroJitter) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    calc.recordFrameTime(16666666);
    calc.recordFrameTime(16666666);
    EXPECT_EQ(calc.getAverageFrameTime(), 16666666u);
    EXPECT_EQ(calc.getJitter(), 0u);
}

TEST(JitterCalculatorTest, TwoDifferentFramesProducesJitter) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    calc.recordFrameTime(10000000);  // 10ms
    calc.recordFrameTime(20000000);  // 20ms
    // mean = 15, variance = ((10-15)^2 + (20-15)^2) / 2 = 25, stddev = 5ms = 5000000ns
    EXPECT_EQ(calc.getAverageFrameTime(), 15000000u);
    EXPECT_EQ(calc.getJitter(), 5000000u);
}

TEST(JitterCalculatorTest, MultipleFrames) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    // Values: 10, 12, 14, 16, 18 — constant step of 2
    // mean = 14, variance = ((10-14)^2 + (12-14)^2 + (14-14)^2 + (16-14)^2 + (18-14)^2) / 5
    //                      = (16 + 4 + 0 + 4 + 16) / 5 = 40 / 5 = 8
    // stddev ≈ 2.828ms = 2828427ns
    calc.recordFrameTime(10000000);
    calc.recordFrameTime(12000000);
    calc.recordFrameTime(14000000);
    calc.recordFrameTime(16000000);
    calc.recordFrameTime(18000000);

    EXPECT_EQ(calc.getAverageFrameTime(), 14000000u);
    uint64_t jitter = calc.getJitter();
    EXPECT_GT(jitter, 2000000u);
    EXPECT_LT(jitter, 3500000u);
}

// ============================================================================
// JitterCalculator — Reset
// ============================================================================

TEST(JitterCalculatorTest, ResetClearsState) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    calc.recordFrameTime(10000000);
    calc.recordFrameTime(20000000);
    calc.recordFrameTime(15000000);

    EXPECT_NE(calc.getAverageFrameTime(), 0u);
    EXPECT_NE(calc.getJitter(), 0u);

    calc.reset();

    EXPECT_EQ(calc.getAverageFrameTime(), 0u);
    EXPECT_EQ(calc.getJitter(), 0u);
}

TEST(JitterCalculatorTest, ResetThenRecord) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    calc.recordFrameTime(10000000);
    calc.recordFrameTime(20000000);
    calc.reset();

    // After reset, recording one frame: average = frame time, jitter = 0
    calc.recordFrameTime(33333333);
    EXPECT_EQ(calc.getAverageFrameTime(), 33333333u);
    EXPECT_EQ(calc.getJitter(), 0u);
}

// ============================================================================
// JitterCalculator — Many Frames
// ============================================================================

TEST(JitterCalculatorTest, ManyConstantFrames) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    for (int i = 0; i < 100; ++i) {
        calc.recordFrameTime(16666666);
    }
    EXPECT_EQ(calc.getAverageFrameTime(), 16666666u);
    EXPECT_EQ(calc.getJitter(), 0u);
}

TEST(JitterCalculatorTest, ManyVaryingFrames) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    // Alternating pattern: 15ms, 20ms, 15ms, 20ms, ...
    for (int i = 0; i < 100; ++i) {
        calc.recordFrameTime((i % 2 == 0) ? 15000000u : 20000000u);
    }
    // Average should be 17.5ms = 17500000ns
    EXPECT_EQ(calc.getAverageFrameTime(), 17500000u);
    // Jitter should be non-zero
    EXPECT_GT(calc.getJitter(), 0u);
}

// ============================================================================
// JitterCalculator — Edge cases
// ============================================================================

TEST(JitterCalculatorTest, VeryLargeFrameTimes) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    calc.recordFrameTime(1000000000);  // 1 second
    calc.recordFrameTime(2000000000);  // 2 seconds
    EXPECT_EQ(calc.getAverageFrameTime(), 1500000000u);
    EXPECT_GT(calc.getJitter(), 0u);
}

TEST(JitterCalculatorTest, ZeroFrameTimes) {
    fsr4::frame_pacing_test::JitterCalculator calc;
    calc.recordFrameTime(0);
    calc.recordFrameTime(0);
    calc.recordFrameTime(0);
    EXPECT_EQ(calc.getAverageFrameTime(), 0u);
    EXPECT_EQ(calc.getJitter(), 0u);
}

// ============================================================================
// Combined: Calculate P95 from jitter calculator output
// ============================================================================

TEST(CombinedPacingTest, P95OfJitterValues) {
    // Use calculateP95 on frame times to verify cross-function integration
    std::deque<uint64_t> frameTimes;
    // 100 frame times, most at 16ms, 5 outliers at 30ms
    for (int i = 0; i < 95; ++i) {
        frameTimes.push_back(16000000);
    }
    for (int i = 0; i < 5; ++i) {
        frameTimes.push_back(30000000);
    }
    // P95 index = 100 * 95 / 100 = 95 (0-based) → the first 30000000
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP95(frameTimes), 30000000u);
    // P99 index = 100 * 99 / 100 = 99 (0-based) → last element = 30000000
    EXPECT_EQ(fsr4::frame_pacing_test::calculateP99(frameTimes), 30000000u);
}

TEST(CombinedPacingTest, AverageAndP95Consistency) {
    // Average should always be <= P95 for typical distributions
    std::deque<uint64_t> values;
    for (uint64_t i = 1; i <= 50; ++i) {
        values.push_back(i * 1000000);
    }
    uint64_t avg = fsr4::frame_pacing_test::calculateAverage(values);
    uint64_t p95 = fsr4::frame_pacing_test::calculateP95(values);
    EXPECT_LE(avg, p95);
}

// ============================================================================
// Percentile Helper — calculatePercentile
// ============================================================================

TEST(PercentileHelperTest, EmptyReturnsZero) {
    std::vector<uint64_t> empty;
    EXPECT_EQ(fsr4::frame_pacing_test::calculatePercentile(empty, 50), 0u);
}

TEST(PercentileHelperTest, SingleElementReturnsIt) {
    std::vector<uint64_t> single = {42};
    EXPECT_EQ(fsr4::frame_pacing_test::calculatePercentile(single, 50), 42u);
    EXPECT_EQ(fsr4::frame_pacing_test::calculatePercentile(single, 95), 42u);
    EXPECT_EQ(fsr4::frame_pacing_test::calculatePercentile(single, 99), 42u);
}

TEST(PercentileHelperTest, FiftyPercentileIsMedian) {
    std::vector<uint64_t> values = {10, 20, 30, 40, 50};
    // 5 * 50 / 100 = 2 → index 2 → value 30
    EXPECT_EQ(fsr4::frame_pacing_test::calculatePercentile(values, 50), 30u);
}

TEST(PercentileHelperTest, ZeroPercentileIsFirst) {
    std::vector<uint64_t> values = {10, 20, 30};
    // 3 * 0 / 100 = 0 → index 0 → value 10
    EXPECT_EQ(fsr4::frame_pacing_test::calculatePercentile(values, 0), 10u);
}

TEST(PercentileHelperTest, HundredPercentileIsLast) {
    std::vector<uint64_t> values = {10, 20, 30};
    // 3 * 100 / 100 = 3 → clamped to size-1=2 → value 30
    EXPECT_EQ(fsr4::frame_pacing_test::calculatePercentile(values, 100), 30u);
}

// ============================================================================
// FramePacingConstants — Edge cases (member values via nsToMs/msToNs)
// ============================================================================

TEST(FramePacingConstantsTest, BaseMarginMsInNs) {
    float baseMs = fsr4::frame_pacing_test::FramePacingConstants::BASE_MARGIN_MS;
    uint64_t baseNs = fsr4::frame_pacing_test::msToNs(baseMs);
    EXPECT_EQ(baseNs, 500000u);  // 0.5ms = 500000ns
}

}  // namespace