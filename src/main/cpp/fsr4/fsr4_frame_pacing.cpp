#include "fsr4_frame_pacing.h"
#include "fsr4_log.h"

#include <algorithm>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fsr4 {
namespace vulkan {

// ============================================================================
// EnhancedFramePacingController Implementation
// ============================================================================

EnhancedFramePacingController::EnhancedFramePacingController()
    : initialized_(false)
    , targetFps_(60.0f)
    , targetFrameTimeMs_(16.67f)
    , historySize_(60)
    , adaptiveMarginNs_(500000)
    , totalFrames_(0)
    , droppedFrames_(0)
{
}

void EnhancedFramePacingController::initialize(float targetFps, size_t historySize) {
    if (initialized_) {
        FSR4_LOG_WARN("[FSR4 Pacing] Already initialized");
        return;
    }

    if (targetFps <= 0.0f) {
        FSR4_LOG_ERROR("[FSR4 Pacing] Invalid target FPS: %.2f", targetFps);
        return;
    }

    targetFps_ = targetFps;
    targetFrameTimeMs_ = 1000.0f / targetFps;
    historySize_ = historySize;

    timingHistory_.clear();
    jitterHistory_.clear();

    initialized_ = true;
    FSR4_LOG_INFO("[FSR4 Pacing] Initialized: %.2f FPS, history size: %zu",
                   targetFps_, historySize_);
}

void EnhancedFramePacingController::shutdown() {
    if (!initialized_) return;

    initialized_ = false;
    timingHistory_.clear();
    jitterHistory_.clear();

    FSR4_LOG_INFO("[FSR4 Pacing] Shutdown");
}

void EnhancedFramePacingController::recordFrame(uint64_t renderTimeNs, uint64_t fsrInferenceNs, uint64_t presentTimeNs) {
    if (!initialized_) return;

    FrameTimingData data = {};
    data.renderTimeNs = renderTimeNs;
    data.fsrInferenceNs = fsrInferenceNs;
    data.presentTimeNs = presentTimeNs;
    data.totalFrameTimeNs = renderTimeNs + fsrInferenceNs + presentTimeNs;

    LARGE_INTEGER timestamp;
    QueryPerformanceCounter(&timestamp);
    data.timestamp = timestamp.QuadPart;

    // Add to history
    if (timingHistory_.size() >= historySize_) {
        timingHistory_.pop_front();
    }
    timingHistory_.push_back(data);

    // Record jitter
    if (timingHistory_.size() >= 2) {
        auto prev = timingHistory_[timingHistory_.size() - 2];
        uint64_t jitter = 0;
        if (data.totalFrameTimeNs > prev.totalFrameTimeNs) {
            jitter = data.totalFrameTimeNs - prev.totalFrameTimeNs;
        } else {
            jitter = prev.totalFrameTimeNs - data.totalFrameTimeNs;
        }

        if (jitterHistory_.size() >= historySize_) {
            jitterHistory_.pop_front();
        }
        jitterHistory_.push_back(jitter);
    }

    totalFrames_++;

    // Check for dropped frame
    float maxFrameTimeMs = targetFrameTimeMs_ * FramePacingConstants::MAX_FRAME_TIME_MULTIPLIER;
    if (data.totalFrameTimeNs > (maxFrameTimeMs * 1000000.0f)) {
        droppedFrames_++;
        FSR4_LOG_WARN("[FSR4 Pacing] Dropped frame detected: %.2f ms (target: %.2f ms)",
                      data.totalFrameTimeNs / 1000000.0f, targetFrameTimeMs_);
    }

    // Update adaptive margin
    updateAdaptiveMargin();
}

void EnhancedFramePacingController::recordFrameTotal(uint64_t totalTimeNs) {
    if (!initialized_) return;

    FrameTimingData data = {};
    data.totalFrameTimeNs = totalTimeNs;

    LARGE_INTEGER timestamp;
    QueryPerformanceCounter(&timestamp);
    data.timestamp = timestamp.QuadPart;

    if (timingHistory_.size() >= historySize_) {
        timingHistory_.pop_front();
    }
    timingHistory_.push_back(data);

    totalFrames_++;

    updateAdaptiveMargin();
}

bool EnhancedFramePacingController::shouldSubmitNow(uint64_t currentTimeNs, uint64_t nextVBlankNs) {
    if (!initialized_ || timingHistory_.empty()) {
        return true;  // If not ready, allow submission
    }

    uint64_t estimatedRender = estimateRemainingTime();
    uint64_t totalWork = estimatedRender + adaptiveMarginNs_;

    int64_t timeToVBlank = static_cast<int64_t>(nextVBlankNs) - static_cast<int64_t>(currentTimeNs);

    bool shouldSubmit = timeToVBlank <= static_cast<int64_t>(totalWork);

    if (shouldSubmit) {
        FSR4_LOG_DEBUG("[FSR4 Pacing] Submitting frame: timeToVBlank=%lld, totalWork=%llu",
                        timeToVBlank, totalWork);
    }

    return shouldSubmit;
}

uint64_t EnhancedFramePacingController::estimateRemainingTime() {
    if (timingHistory_.empty()) {
        return static_cast<uint64_t>(targetFrameTimeMs_ * 1000000.0f);  // Default to target
    }

    uint64_t sumRender = 0;
    uint64_t sumFSR = 0;
    uint32_t count = 0;

    for (const auto& data : timingHistory_) {
        sumRender += data.renderTimeNs;
        sumFSR += data.fsrInferenceNs;
        count++;
    }

    uint64_t avgRender = count > 0 ? sumRender / count : 0;
    uint64_t avgFSR = count > 0 ? sumFSR / count : 0;

    return avgRender + avgFSR;
}

uint64_t EnhancedFramePacingController::getAdaptiveMargin() {
    return adaptiveMarginNs_;
}

FramePacingStats EnhancedFramePacingController::getStats() const {
    FramePacingStats stats = {};

    if (timingHistory_.empty()) {
        return stats;
    }

    // Calculate average FPS
    if (timingHistory_.size() >= 2) {
        auto oldest = timingHistory_.front();
        auto newest = timingHistory_.back();
        uint64_t timeDiff = newest.timestamp - oldest.timestamp;
        if (timeDiff > 0) {
            uint64_t frameCount = timingHistory_.size() - 1;
            stats.averageFps = static_cast<float>(frameCount) * 10000000.0f / static_cast<float>(timeDiff);
        }
    }

    // Calculate frame times
    std::vector<uint64_t> frameTimes;
    frameTimes.reserve(timingHistory_.size());
    for (const auto& data : timingHistory_) {
        frameTimes.push_back(data.totalFrameTimeNs);
    }

    std::sort(frameTimes.begin(), frameTimes.end());

    // P95 and P99
    size_t p95Index = frameTimes.size() * 95 / 100;
    size_t p99Index = frameTimes.size() * 99 / 100;
    stats.p95FrameTimeNs = frameTimes[p95Index < frameTimes.size() ? p95Index : frameTimes.size() - 1];
    stats.p99FrameTimeNs = frameTimes[p99Index < frameTimes.size() ? p99Index : frameTimes.size() - 1];

    // Averages
    uint64_t sumFrame = 0;
    uint64_t sumRender = 0;
    uint64_t sumFSR = 0;
    uint64_t sumPresent = 0;

    for (const auto& data : timingHistory_) {
        sumFrame += data.totalFrameTimeNs;
        sumRender += data.renderTimeNs;
        sumFSR += data.fsrInferenceNs;
        sumPresent += data.presentTimeNs;
    }

    uint32_t count = static_cast<uint32_t>(timingHistory_.size());
    stats.averageFrameTimeMs = static_cast<float>(sumFrame) / static_cast<float>(count) / 1000000.0f;
    stats.averageRenderTimeNs = sumRender / count;
    stats.averageFSRTimeNs = sumFSR / count;
    stats.averagePresentTimeNs = sumPresent / count;

    return stats;
}

float EnhancedFramePacingController::getCurrentFps() const {
    if (timingHistory_.size() < 2) {
        return targetFps_;
    }

    auto oldest = timingHistory_.front();
    auto newest = timingHistory_.back();
    uint64_t timeDiff = newest.timestamp - oldest.timestamp;

    if (timeDiff == 0) {
        return targetFps_;
    }

    uint64_t frameCount = timingHistory_.size() - 1;
    return static_cast<float>(frameCount) * 10000000.0f / static_cast<float>(timeDiff);
}

void EnhancedFramePacingController::setTargetFps(float fps) {
    if (fps <= 0.0f) {
        return;
    }

    targetFps_ = fps;
    targetFrameTimeMs_ = 1000.0f / fps;
    FSR4_LOG_INFO("[FSR4 Pacing] Target FPS updated: %.2f (frame time: %.2f ms)",
                  fps, targetFrameTimeMs_);
}

void EnhancedFramePacingController::reset() {
    timingHistory_.clear();
    jitterHistory_.clear();
    totalFrames_ = 0;
    droppedFrames_ = 0;
    adaptiveMarginNs_ = 500000;
}

void EnhancedFramePacingController::updateAdaptiveMargin() {
    if (timingHistory_.size() < 8) {
        adaptiveMarginNs_ = 500000;  // Default 0.5ms
        return;
    }

    // Calculate P95 of inference times
    std::vector<uint64_t> fsrTimes;
    fsrTimes.reserve(timingHistory_.size());
    for (const auto& data : timingHistory_) {
        fsrTimes.push_back(data.fsrInferenceNs);
    }
    std::sort(fsrTimes.begin(), fsrTimes.end());
    size_t p95Index = fsrTimes.size() * 95 / 100;
    uint64_t p95FSR = fsrTimes[p95Index < fsrTimes.size() ? p95Index : fsrTimes.size() - 1];

    // Calculate average jitter
    uint64_t avgJitter = calculateAverage(jitterHistory_);

    // Calculate adaptive margin
    uint64_t baseMargin = static_cast<uint64_t>(FramePacingConstants::BASE_MARGIN_MS * 1000000.0f);
    adaptiveMarginNs_ = baseMargin +
                       static_cast<uint64_t>(p95FSR * FramePacingConstants::P95_WEIGHT) +
                       static_cast<uint64_t>(avgJitter * FramePacingConstants::JITTER_WEIGHT);

    FSR4_LOG_DEBUG("[FSR4 Pacing] Adaptive margin: %llu ns (P95: %llu, jitter: %llu)",
                   adaptiveMarginNs_, p95FSR, avgJitter);
}

uint64_t EnhancedFramePacingController::calculateP95(const std::deque<uint64_t>& values) {
    if (values.empty()) return 0;

    std::vector<uint64_t> sorted(values.begin(), values.end());
    std::sort(sorted.begin(), sorted.end());

    size_t index = sorted.size() * 95 / 100;
    return sorted[index < sorted.size() ? index : sorted.size() - 1];
}

uint64_t EnhancedFramePacingController::calculateAverage(const std::deque<uint64_t>& values) {
    if (values.empty()) return 0;

    uint64_t sum = 0;
    for (uint64_t v : values) {
        sum += v;
    }
    return sum / values.size();
}

// ============================================================================
// JitterCalculator Implementation
// ============================================================================

JitterCalculator::JitterCalculator()
    : lastFrameTime_(0)
    , sumFrameTimes_(0)
    , sumSquaredDiffs_(0)
    , firstFrame_(true)
{
}

void JitterCalculator::recordFrameTime(uint64_t frameTimeNs) {
    if (firstFrame_) {
        firstFrame_ = false;
        lastFrameTime_ = frameTimeNs;
        if (frameTimes_.size() < 60) {
            frameTimes_.push_back(frameTimeNs);
        }
        sumFrameTimes_ = frameTimeNs;
        return;
    }

    // Calculate difference from last frame
    uint64_t diff = 0;
    if (frameTimeNs > lastFrameTime_) {
        diff = frameTimeNs - lastFrameTime_;
    } else {
        diff = lastFrameTime_ - frameTimeNs;
    }

    // Update running statistics for standard deviation
    if (frameTimes_.size() >= 2) {
        uint64_t avg = sumFrameTimes_ / frameTimes_.size();
        uint64_t diffFromAvg = (frameTimeNs > avg) ? (frameTimeNs - avg) : (avg - frameTimeNs);
        sumSquaredDiffs_ += diffFromAvg * diffFromAvg;
    }

    // Update frame times
    if (frameTimes_.size() >= 60) {
        sumFrameTimes_ -= frameTimes_.front();
        frameTimes_.pop_front();
    }
    frameTimes_.push_back(frameTimeNs);
    sumFrameTimes_ += frameTimeNs;

    lastFrameTime_ = frameTimeNs;
}

uint64_t JitterCalculator::getJitter() const {
    if (frameTimes_.size() < 2) return 0;

    uint64_t avg = sumFrameTimes_ / frameTimes_.size();
    uint64_t variance = sumSquaredDiffs_ / (frameTimes_.size() - 1);

    return static_cast<uint64_t>(std::sqrt(static_cast<double>(variance)));
}

uint64_t JitterCalculator::getAverageFrameTime() const {
    if (frameTimes_.empty()) return 0;
    return sumFrameTimes_ / frameTimes_.size();
}

void JitterCalculator::reset() {
    frameTimes_.clear();
    lastFrameTime_ = 0;
    sumFrameTimes_ = 0;
    sumSquaredDiffs_ = 0;
    firstFrame_ = true;
}

} // namespace vulkan
} // namespace fsr4
