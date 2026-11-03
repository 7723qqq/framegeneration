// fsr4_frame_pacing_test_impl.cpp
// Lightweight standalone reimplementation of FSR4 frame pacing utility functions
// for unit testing. Pure logic: no JNI, no Vulkan, no GL, no Win32 runtime deps.
// Must be kept in sync with the production functions in fsr4/fsr4_frame_pacing.cpp.
//
// Provides:
//   - calculateP95()          - 95th percentile of a deque of uint64_t
//   - calculateAverage()      - arithmetic mean of a deque of uint64_t
//   - calculateP99()          - 99th percentile of a deque of uint64_t
//   - calculateVariance()     - population variance of a deque of uint64_t
//   - calculateStdDev()       - population standard deviation of a deque of uint64_t
//   - nsToMs() / msToNs()     - time unit conversion helpers
//   - isDroppedFrame()        - dropped frame detection
//   - estimateRemainingTime() - average render+FSR time estimation
//
// NOTE: type definitions (FramePacingConstants, FrameTimingData, FramePacingStats,
// JitterCalculator) live in fsr4_frame_pacing_test_types.h, shared with the test
// translation unit so both sides stay ODR-consistent.

#include <cstdint>
#include <cstddef>
#include <deque>
#include <vector>
#include <algorithm>
#include <cmath>

#include "fsr4_frame_pacing_test_types.h"

namespace fsr4 {
namespace frame_pacing_test {

// ============================================================================
// Percentile calculation
// ============================================================================

/**
 * Calculate the Nth percentile of a sorted range.
 * @param sortedValues Sorted vector of values (must be non-empty)
 * @param percentile Percentile to calculate (e.g. 95 for P95, 99 for P99)
 * @return Value at the given percentile
 */
uint64_t calculatePercentile(const std::vector<uint64_t>& sortedValues, size_t percentile) {
    if (sortedValues.empty()) return 0;
    size_t index = sortedValues.size() * percentile / 100;
    if (index >= sortedValues.size()) {
        index = sortedValues.size() - 1;
    }
    return sortedValues[index];
}

/**
 * Calculate P95 (95th percentile) of a deque of values.
 * Makes a copy, sorts it, and picks the 95th percentile element.
 */
uint64_t calculateP95(const std::deque<uint64_t>& values) {
    if (values.empty()) return 0;

    std::vector<uint64_t> sorted(values.begin(), values.end());
    std::sort(sorted.begin(), sorted.end());

    return calculatePercentile(sorted, 95);
}

/**
 * Calculate P99 (99th percentile) of a deque of values.
 */
uint64_t calculateP99(const std::deque<uint64_t>& values) {
    if (values.empty()) return 0;

    std::vector<uint64_t> sorted(values.begin(), values.end());
    std::sort(sorted.begin(), sorted.end());

    return calculatePercentile(sorted, 99);
}

/**
 * Calculate the arithmetic mean of a deque of values.
 */
uint64_t calculateAverage(const std::deque<uint64_t>& values) {
    if (values.empty()) return 0;

    uint64_t sum = 0;
    for (uint64_t v : values) {
        sum += v;
    }
    return sum / values.size();
}

// ============================================================================
// Variance and standard deviation
// ============================================================================

/**
 * Calculate the population variance of a deque of values.
 * Returns 0 for empty or single-element inputs.
 */
double calculateVariance(const std::deque<uint64_t>& values) {
    if (values.size() < 2) return 0.0;

    double mean = 0.0;
    for (uint64_t v : values) {
        mean += static_cast<double>(v);
    }
    mean /= static_cast<double>(values.size());

    double squaredDiffSum = 0.0;
    for (uint64_t v : values) {
        double diff = static_cast<double>(v) - mean;
        squaredDiffSum += diff * diff;
    }
    return squaredDiffSum / static_cast<double>(values.size());
}

/**
 * Calculate the population standard deviation of a deque of values.
 */
uint64_t calculateStdDev(const std::deque<uint64_t>& values) {
    double variance = calculateVariance(values);
    if (variance <= 0.0) return 0;
    return static_cast<uint64_t>(std::sqrt(variance));
}

// ============================================================================
// Time conversion helpers
// ============================================================================

double nsToMs(uint64_t ns) {
    return static_cast<double>(ns) / 1000000.0;
}

uint64_t msToNs(double ms) {
    // Round to nearest ns; truncation would lose 1ns on typical values.
    if (ms <= 0.0) return 0;
    return static_cast<uint64_t>(ms * 1000000.0 + 0.5);
}

// ============================================================================
// Dropped frame detection
// ============================================================================

/**
 * A frame is dropped when its total time strictly exceeds the target frame
 * time scaled by MAX_FRAME_TIME_MULTIPLIER (compares >, not >=).
 */
bool isDroppedFrame(uint64_t totalTimeNs, float targetFrameTimeMs) {
    return nsToMs(totalTimeNs) > targetFrameTimeMs * FramePacingConstants::MAX_FRAME_TIME_MULTIPLIER;
}

// ============================================================================
// Remaining time estimation
// ============================================================================

/**
 * Estimate the remaining frame budget from history: the average of
 * (renderTimeNs + fsrInferenceNs) across the history. With no history,
 * fall back to the target frame time in nanoseconds.
 */
uint64_t estimateRemainingTime(const std::deque<FrameTimingData>& history, float targetFrameTimeMs) {
    if (history.empty()) {
        return msToNs(targetFrameTimeMs);
    }

    uint64_t total = 0;
    for (const FrameTimingData& data : history) {
        total += data.renderTimeNs + data.fsrInferenceNs;
    }
    return total / history.size();
}

// ============================================================================
// JitterCalculator implementation
// ============================================================================

JitterCalculator::JitterCalculator()
    : lastFrameTime_(0)
    , sumFrameTimes_(0)
    , firstFrame_(true)
    , m2_(0.0)
    , count_(0)
    , mean_(0.0)
{
}

void JitterCalculator::recordFrameTime(uint64_t frameTimeNs) {
    if (firstFrame_) {
        firstFrame_ = false;
        lastFrameTime_ = frameTimeNs;
        if (frameTimes_.size() < FramePacingConstants::MAX_JITTER_HISTORY) {
            frameTimes_.push_back(frameTimeNs);
        }
        sumFrameTimes_ = frameTimeNs;
        updateWelford(frameTimeNs);
        return;
    }

    // Update running statistics (Welford)
    updateWelford(frameTimeNs);

    // Update frame times sliding window
    if (frameTimes_.size() >= FramePacingConstants::MAX_JITTER_HISTORY) {
        sumFrameTimes_ -= frameTimes_.front();
        frameTimes_.pop_front();
    }
    frameTimes_.push_back(frameTimeNs);
    sumFrameTimes_ += frameTimeNs;

    lastFrameTime_ = frameTimeNs;
}

uint64_t JitterCalculator::getJitter() const {
    if (count_ < 2) return 0;

    // Population standard deviation from Welford's M2
    double variance = m2_ / static_cast<double>(count_);
    return static_cast<uint64_t>(std::sqrt(variance));
}

uint64_t JitterCalculator::getAverageFrameTime() const {
    if (frameTimes_.empty()) return 0;
    return sumFrameTimes_ / frameTimes_.size();
}

void JitterCalculator::reset() {
    frameTimes_.clear();
    lastFrameTime_ = 0;
    sumFrameTimes_ = 0;
    firstFrame_ = true;
    m2_ = 0.0;
    count_ = 0;
    mean_ = 0.0;
}

void JitterCalculator::updateWelford(uint64_t value) {
    count_++;
    double doubleValue = static_cast<double>(value);

    if (count_ == 1) {
        mean_ = doubleValue;
        m2_ = 0.0;
        return;
    }

    double delta = doubleValue - mean_;
    mean_ += delta / static_cast<double>(count_);
    double delta2 = doubleValue - mean_;
    m2_ += delta * delta2;
}

}  // namespace frame_pacing_test
}  // namespace fsr4
