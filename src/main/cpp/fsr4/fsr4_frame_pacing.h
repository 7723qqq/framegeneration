#pragma once

#include <cstdint>
#include <deque>
#include <vector>

namespace fsr4 {
namespace vulkan {

/**
 * Frame Timing Data
 *
 * Stores timing information for a single frame.
 */
struct FrameTimingData {
    uint64_t renderTimeNs = 0;
    uint64_t fsrInferenceNs = 0;
    uint64_t presentTimeNs = 0;
    uint64_t totalFrameTimeNs = 0;
    uint64_t timestamp = 0;
};

/**
 * Frame Pacing Statistics
 *
 * Statistical summary of frame timing.
 */
struct FramePacingStats {
    float averageFps = 0.0f;
    float minFps = 0.0f;
    float maxFps = 0.0f;
    float fpsVariance = 0.0f;
    float averageFrameTimeMs = 0.0f;
    uint64_t averageRenderTimeNs = 0;
    uint64_t averageFSRTimeNs = 0;
    uint64_t averagePresentTimeNs = 0;
    uint64_t p95FrameTimeNs = 0;
    uint64_t p99FrameTimeNs = 0;
};

/**
 * Enhanced Frame Pacing Controller
 *
 * Provides adaptive frame pacing with FSR4 inference time compensation.
 * Features:
 * - Sliding window timing history
 * - Adaptive safety margin calculation
 * - Jitter compensation
 * - AI inference time smoothing
 */
class EnhancedFramePacingController {
public:
    EnhancedFramePacingController();

    /**
     * Initialize the controller
     * @param targetFps Target frames per second
     * @param historySize Size of timing history window
     */
    void initialize(float targetFps, size_t historySize = 60);

    /**
     * Shutdown the controller
     */
    void shutdown();

    /**
     * Record frame timing
     * @param renderTimeNs Render time in nanoseconds
     * @param fsrInferenceTimeNs FSR inference time in nanoseconds
     * @param presentTimeNs Present time in nanoseconds
     */
    void recordFrame(uint64_t renderTimeNs, uint64_t fsrInferenceTimeNs, uint64_t presentTimeNs);

    /**
     * Record frame with total time
     * @param totalTimeNs Total frame time in nanoseconds
     */
    void recordFrameTotal(uint64_t totalTimeNs);

    /**
     * Check if frame should be submitted now
     * @param currentTimeNs Current time in nanoseconds
     * @param nextVBlankNs Next vblank time in nanoseconds
     * @return true if should submit now
     */
    bool shouldSubmitNow(uint64_t currentTimeNs, uint64_t nextVBlankNs);

    /**
     * Get estimated remaining time for current frame
     * @return Estimated remaining time in nanoseconds
     */
    uint64_t estimateRemainingTime();

    /**
     * Get the adaptive safety margin
     * @return Safety margin in nanoseconds
     */
    uint64_t getAdaptiveMargin();

    /**
     * Get current statistics
     * @return Current pacing statistics
     */
    FramePacingStats getStats() const;

    /**
     * Get current FPS
     * @return Current estimated FPS
     */
    float getCurrentFps() const;

    /**
     * Get target frame time
     * @return Target frame time in milliseconds
     */
    float getTargetFrameTimeMs() const { return targetFrameTimeMs_; }

    /**
     * Set target FPS
     * @param fps Target FPS
     */
    void setTargetFps(float fps);

    /**
     * Check if controller is initialized
     * @return true if ready
     */
    bool isReady() const { return initialized_; }

    /**
     * Reset all statistics
     */
    void reset();

    /**
     * Get frame timing history
     * @return Reference to timing history
     */
    const std::deque<FrameTimingData>& getHistory() const { return timingHistory_; }

private:
    bool initialized_ = false;
    float targetFps_ = 60.0f;
    float targetFrameTimeMs_ = 16.67f;
    size_t historySize_ = 60;

    // Timing history
    std::deque<FrameTimingData> timingHistory_;
    std::deque<uint64_t> jitterHistory_;

    // Adaptive margin
    uint64_t adaptiveMarginNs_ = 500000;  // 0.5ms base margin

    // Counters
    uint64_t totalFrames_ = 0;
    uint64_t droppedFrames_ = 0;

    // Calculate statistics
    void updateAdaptiveMargin();
    void updateStats();

    uint64_t calculateP95(const std::deque<uint64_t>& values);
    uint64_t calculateAverage(const std::deque<uint64_t>& values);
};

/**
 * Frame Pacing Constants
 */
struct FramePacingConstants {
    // Minimum history size for reliable statistics
    static constexpr size_t MIN_HISTORY_SIZE = 30;

    // Maximum acceptable frame time (before considered dropped)
    static constexpr float MAX_FRAME_TIME_MULTIPLIER = 3.0f;

    // Adaptive margin weights
    static constexpr float P95_WEIGHT = 1.2f;
    static constexpr float JITTER_WEIGHT = 0.5f;
    static constexpr float BASE_MARGIN_MS = 0.5f;

    // FPS calculation window
    static constexpr size_t FPS_WINDOW_FRAMES = 120;
};

/**
 * Jitter Calculator
 *
 * Calculates frame-to-frame jitter for pacing analysis.
 */
class JitterCalculator {
public:
    JitterCalculator();

    /**
     * Record a frame time
     * @param frameTimeNs Frame time in nanoseconds
     */
    void recordFrameTime(uint64_t frameTimeNs);

    /**
     * Get current jitter estimate
     * @return Jitter in nanoseconds (standard deviation)
     */
    uint64_t getJitter() const;

    /**
     * Get average frame time
     * @return Average frame time in nanoseconds
     */
    uint64_t getAverageFrameTime() const;

    /**
     * Reset calculator
     */
    void reset();

private:
    std::deque<uint64_t> frameTimes_;
    uint64_t lastFrameTime_ = 0;
    uint64_t sumFrameTimes_ = 0;
    uint64_t sumSquaredDiffs_ = 0;
    bool firstFrame_ = true;
};

} // namespace vulkan
} // namespace fsr4
