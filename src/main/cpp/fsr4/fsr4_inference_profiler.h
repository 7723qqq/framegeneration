#pragma once

#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include <vulkan/vulkan.h>
#include <cstdint>
#include <vector>
#include <deque>
#include "fsr4_hardware_detection.h"

namespace fsr4 {
namespace vulkan {

/**
 * FSR4 Inference Profiler
 *
 * Uses GPU timestamp queries to measure FSR4 AI inference time.
 * Tracks history for statistical analysis and adaptive safety margin calculation.
 */
class FSRInferenceProfiler {
public:
    FSRInferenceProfiler();
    ~FSRInferenceProfiler();

    /**
     * Initialize the profiler
     * @param device Vulkan device
     * @param physicalDevice Physical device for timestamp period
     * @param frameCount Number of frames to track
     * @return true if successful
     */
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, uint32_t frameCount);

    /**
     * Shutdown and release resources
     */
    void shutdown();

    /**
     * Begin inference timing for a frame
     * @param cmd Command buffer to record timestamp
     * @param frameIndex Frame index for query pool
     */
    void beginInference(VkCommandBuffer cmd, uint32_t frameIndex);

    /**
     * End inference timing for a frame
     * @param cmd Command buffer to record timestamp
     * @param frameIndex Frame index for query pool
     */
    void endInference(VkCommandBuffer cmd, uint32_t frameIndex);

    /**
     * Get the inference time for a specific frame
     * @param frameIndex Frame index
     * @return Inference time in nanoseconds, or 0 if not available
     */
    uint64_t getInferenceTime(uint32_t frameIndex);

    /**
     * Record an inference time measurement
     * @param durationNs Duration in nanoseconds
     */
    void recordInference(uint64_t durationNs);

    /**
     * Get average inference time
     * @return Average time in nanoseconds
     */
    uint64_t getAverageInferenceTime() const;

    /**
     * Get P95 (95th percentile) inference time
     * @return P95 time in nanoseconds
     */
    uint64_t getP95InferenceTime() const;

    /**
     * Get maximum inference time in history
     * @return Max time in nanoseconds
     */
    uint64_t getMaxInferenceTime() const;

    /**
     * Get minimum inference time in history
     * @return Min time in nanoseconds
     */
    uint64_t getMinInferenceTime() const;

    /**
     * Check if profiler is ready
     * @return true if initialized
     */
    bool isReady() const;

    /**
     * Get the last recorded inference time
     * @return Last inference time in nanoseconds
     */
    uint64_t getLastInferenceTime() const { return lastInferenceTimeNs_; }

    /**
     * Get reference to inference history for external analysis
     * @return Reference to inference history deque
     */
    const std::deque<uint64_t>& getInferenceHistory() const { return inferenceHistoryDeque_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkQueryPool timestampQueryPool_ = VK_NULL_HANDLE;
    uint32_t frameCount_ = 0;
    uint32_t historyIndex_ = 0;
    uint64_t lastInferenceTimeNs_ = 0;
    bool initialized_ = false;

    std::vector<uint64_t> inferenceHistory_;
    std::deque<uint64_t> inferenceHistoryDeque_;  // For external access
    float timestampPeriod_ = 1.0f;

    uint64_t calculateTimestampPeriod();
};

/**
 * Adaptive Present Deadline Calculator
 *
 * Calculates dynamic safety margin based on FSR inference time history.
 * Uses P95 inference time + base margin + jitter compensation.
 */
struct AdaptivePresentDeadline {
    static constexpr uint64_t DEFAULT_BASE_MARGIN_NS = 500000;  // 0.5ms base margin
    static constexpr size_t HISTORY_SIZE = 16;
    static constexpr float JITTER_WEIGHT = 0.5f;
    static constexpr float P95_WEIGHT = 1.2f;

    uint64_t baseMarginNs = DEFAULT_BASE_MARGIN_NS;
    std::deque<uint64_t> inferenceHistory;
    std::deque<uint64_t> jitterHistory;
    uint32_t historyIndex = 0;

    AdaptivePresentDeadline();

    /**
     * Record an FSR inference duration
     * @param durationNs Duration in nanoseconds
     */
    void recordFSRInference(uint64_t durationNs);

    /**
     * Record a frame-to-frame jitter measurement
     * @param jitterNs Jitter in nanoseconds
     */
    void recordJitter(uint64_t jitterNs);

    /**
     * Calculate dynamic safety margin
     * @return Margin in nanoseconds
     */
    uint64_t calculateDynamicMargin();

    /**
     * Get the submit deadline for a given vblank and estimated render time
     * @param nextVBlank Next vblank timestamp in nanoseconds
     * @param estimatedRender Estimated render time in nanoseconds
     * @return Deadline timestamp in nanoseconds
     */
    uint64_t getSubmitDeadline(uint64_t nextVBlank, uint64_t estimatedRender);

    /**
     * Clear all history
     */
    void reset();

    /**
     * Check if enough history is available for reliable calculation
     * @return true if history size >= 8
     */
    bool hasReliableHistory() const;

private:
    uint64_t calculateP95();
    uint64_t calculateAverageJitter();
};


/**
 * Check if FSR should fallback to FSR 3.1 based on inference history
 *
 * Fallback conditions:
 * - Inference time variance > 15%
 * - Max inference time > average * 2
 * - Average inference time > 8ms
 *
 * @param inferenceHistory Vector of inference times in nanoseconds
 * @return true if should fallback to FSR 3.1
 */
bool shouldFallbackToFSR31(const std::deque<uint64_t>& inferenceHistory);

/**
 * Calculate coefficient of variation (variance / average)
 * Used to detect unstable inference times
 *
 * @param inferenceHistory Vector of inference times
 * @return Coefficient of variation, or 0 if average is 0
 */
double calculateInferenceVariance(const std::deque<uint64_t>& inferenceHistory);

} // namespace vulkan
} // namespace fsr4
