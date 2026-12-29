#include "fsr4_inference_profiler.h"
#include "fsr4_log.h"

#include <algorithm>
#include <cmath>

namespace fsr4 {
namespace vulkan {

// ============================================================================
// FSRInferenceProfiler Implementation
// ============================================================================

FSRInferenceProfiler::FSRInferenceProfiler()
    : device_(VK_NULL_HANDLE)
    , physicalDevice_(VK_NULL_HANDLE)
    , timestampQueryPool_(VK_NULL_HANDLE)
    , frameCount_(0)
    , historyIndex_(0)
    , lastInferenceTimeNs_(0)
    , initialized_(false)
{
}

FSRInferenceProfiler::~FSRInferenceProfiler() {
    shutdown();
}

bool FSRInferenceProfiler::initialize(VkDevice device, VkPhysicalDevice physicalDevice, uint32_t frameCount) {
    if (initialized_) {
        FSR4_LOG_WARN("[FSR4 Profiler] Already initialized");
        return true;
    }

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        FSR4_LOG_ERROR("[FSR4 Profiler] Invalid device or physical device");
        return false;
    }

    device_ = device;
    physicalDevice_ = physicalDevice;
    frameCount_ = frameCount;

    // Calculate timestamp period
    timestampPeriod_ = static_cast<float>(calculateTimestampPeriod());

    // Create query pool for timestamps
    VkQueryPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    poolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
    poolInfo.queryCount = frameCount * 2;  // 2 timestamps per frame (begin/end)

    VkResult result = vkCreateQueryPool(device_, &poolInfo, nullptr, &timestampQueryPool_);
    if (result != VK_SUCCESS) {
        FSR4_LOG_ERROR("[FSR4 Profiler] Failed to create query pool: %d", result);
        return false;
    }

    // Initialize inference history
    inferenceHistory_.resize(frameCount, 0);

    initialized_ = true;
    FSR4_LOG_INFO("[FSR4 Profiler] Initialized with %u frames, timestamp period: %.2f ns",
                  frameCount, timestampPeriod_);
    return true;
}

void FSRInferenceProfiler::shutdown() {
    if (!initialized_) return;

    if (timestampQueryPool_ != VK_NULL_HANDLE) {
        vkDestroyQueryPool(device_, timestampQueryPool_, nullptr);
        timestampQueryPool_ = VK_NULL_HANDLE;
    }

    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    frameCount_ = 0;
    initialized_ = false;
    inferenceHistory_.clear();

    FSR4_LOG_INFO("[FSR4 Profiler] Shutdown");
}

uint64_t FSRInferenceProfiler::calculateTimestampPeriod() {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice_, &props);
    return static_cast<uint64_t>(props.limits.timestampPeriod);
}

void FSRInferenceProfiler::beginInference(VkCommandBuffer cmd, uint32_t frameIndex) {
    if (!initialized_ || timestampQueryPool_ == VK_NULL_HANDLE) return;
    if (cmd == VK_NULL_HANDLE) return;

    vkCmdResetQueryPool(cmd, timestampQueryPool_, frameIndex * 2, 2);
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        timestampQueryPool_, frameIndex * 2);
}

void FSRInferenceProfiler::endInference(VkCommandBuffer cmd, uint32_t frameIndex) {
    if (!initialized_ || timestampQueryPool_ == VK_NULL_HANDLE) return;
    if (cmd == VK_NULL_HANDLE) return;

    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        timestampQueryPool_, frameIndex * 2 + 1);
}

uint64_t FSRInferenceProfiler::getInferenceTime(uint32_t frameIndex) {
    if (!initialized_ || timestampQueryPool_ == VK_NULL_HANDLE) return 0;
    if (frameIndex >= frameCount_) return 0;

    uint64_t timestamps[2];
    VkResult result = vkGetQueryPoolResults(
        device_, timestampQueryPool_, frameIndex * 2, 2,
        sizeof(timestamps), timestamps, sizeof(uint64_t),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT
    );

    if (result == VK_SUCCESS) {
        uint64_t diff = timestamps[1] - timestamps[0];
        uint64_t timeNs = static_cast<uint64_t>(diff * timestampPeriod_);
        inferenceHistory_[frameIndex] = timeNs;
        lastInferenceTimeNs_ = timeNs;

        // Also update deque for external access (needed for fallback decision)
        if (inferenceHistoryDeque_.size() >= 30) {
            inferenceHistoryDeque_.pop_front();
        }
        inferenceHistoryDeque_.push_back(timeNs);

        return timeNs;
    }

    return 0;
}

void FSRInferenceProfiler::recordInference(uint64_t durationNs) {
    if (!initialized_) return;

    inferenceHistory_[historyIndex_] = durationNs;
    lastInferenceTimeNs_ = durationNs;
    historyIndex_ = (historyIndex_ + 1) % inferenceHistory_.size();

    // Also update deque for external access
    if (inferenceHistoryDeque_.size() >= 30) {
        inferenceHistoryDeque_.pop_front();
    }
    inferenceHistoryDeque_.push_back(durationNs);
}

uint64_t FSRInferenceProfiler::getAverageInferenceTime() const {
    if (inferenceHistory_.empty()) return 0;

    uint64_t sum = 0;
    uint32_t count = 0;
    for (uint64_t time : inferenceHistory_) {
        if (time > 0) {
            sum += time;
            ++count;
        }
    }

    return count > 0 ? sum / count : 0;
}

uint64_t FSRInferenceProfiler::getP95InferenceTime() const {
    if (inferenceHistory_.empty()) return 0;

    std::vector<uint64_t> sorted;
    sorted.reserve(inferenceHistory_.size());
    for (uint64_t time : inferenceHistory_) {
        if (time > 0) {
            sorted.push_back(time);
        }
    }

    if (sorted.empty()) return 0;

    std::sort(sorted.begin(), sorted.end());

    size_t p95Index = sorted.size() * 95 / 100;
    if (p95Index >= sorted.size()) p95Index = sorted.size() - 1;

    return sorted[p95Index];
}

uint64_t FSRInferenceProfiler::getMaxInferenceTime() const {
    uint64_t maxVal = 0;
    for (uint64_t time : inferenceHistory_) {
        if (time > maxVal) maxVal = time;
    }
    return maxVal;
}

uint64_t FSRInferenceProfiler::getMinInferenceTime() const {
    uint64_t minVal = UINT64_MAX;
    for (uint64_t time : inferenceHistory_) {
        if (time > 0 && time < minVal) minVal = time;
    }
    return minVal == UINT64_MAX ? 0 : minVal;
}

bool FSRInferenceProfiler::isReady() const {
    return initialized_ && timestampQueryPool_ != VK_NULL_HANDLE;
}

// ============================================================================
// AdaptivePresentDeadline Implementation
// ============================================================================

AdaptivePresentDeadline::AdaptivePresentDeadline() {
    inferenceHistory.resize(HISTORY_SIZE, 0);
    jitterHistory.resize(HISTORY_SIZE, 0);
}

void AdaptivePresentDeadline::recordFSRInference(uint64_t durationNs) {
    if (inferenceHistory.size() >= HISTORY_SIZE) {
        inferenceHistory.pop_front();
    }
    inferenceHistory.push_back(durationNs);
}

void AdaptivePresentDeadline::recordJitter(uint64_t jitterNs) {
    if (jitterHistory.size() >= HISTORY_SIZE) {
        jitterHistory.pop_front();
    }
    jitterHistory.push_back(jitterNs);
}

uint64_t AdaptivePresentDeadline::calculateDynamicMargin() {
    if (inferenceHistory.empty()) {
        return baseMarginNs;
    }

    uint64_t p95 = calculateP95();
    uint64_t avgJitter = calculateAverageJitter();

    uint64_t margin = baseMarginNs +
                      static_cast<uint64_t>(p95 * P95_WEIGHT) +
                      static_cast<uint64_t>(avgJitter * JITTER_WEIGHT);

    return margin;
}

uint64_t AdaptivePresentDeadline::getSubmitDeadline(uint64_t nextVBlank, uint64_t estimatedRender) {
    uint64_t dynamicMargin = calculateDynamicMargin();
    uint64_t deadline = nextVBlank - estimatedRender - dynamicMargin;
    return deadline;
}

void AdaptivePresentDeadline::reset() {
    inferenceHistory.clear();
    jitterHistory.clear();
    historyIndex = 0;
}

bool AdaptivePresentDeadline::hasReliableHistory() const {
    size_t validCount = 0;
    for (uint64_t time : inferenceHistory) {
        if (time > 0) ++validCount;
    }
    return validCount >= 8;
}

uint64_t AdaptivePresentDeadline::calculateP95() {
    if (inferenceHistory.empty()) return 0;

    std::vector<uint64_t> sorted;
    sorted.reserve(inferenceHistory.size());
    for (uint64_t time : inferenceHistory) {
        if (time > 0) sorted.push_back(time);
    }

    if (sorted.empty()) return 0;

    std::sort(sorted.begin(), sorted.end());

    size_t p95Index = sorted.size() * 95 / 100;
    if (p95Index >= sorted.size()) p95Index = sorted.size() - 1;

    return sorted[p95Index];
}

uint64_t AdaptivePresentDeadline::calculateAverageJitter() {
    if (jitterHistory.empty()) return 0;

    uint64_t sum = 0;
    uint32_t count = 0;
    for (uint64_t jitter : jitterHistory) {
        sum += jitter;
        ++count;
    }

    return count > 0 ? sum / count : 0;
}

// ============================================================================
// Fallback Decision Functions
// ============================================================================

bool shouldFallbackToFSR31(const std::deque<uint64_t>& inferenceHistory) {
    if (inferenceHistory.size() < 30) {
        return false;
    }

    uint64_t avg = 0, maxVal = 0, minVal = UINT64_MAX;
    uint32_t validCount = 0;

    for (uint64_t t : inferenceHistory) {
        if (t > 0) {
            avg += t;
            maxVal = std::max(maxVal, t);
            minVal = std::min(minVal, t);
            ++validCount;
        }
    }

    if (validCount < 30) return false;

    avg /= validCount;
    if (avg == 0) return false;

    // Calculate variance
    double variance = 0;
    for (uint64_t t : inferenceHistory) {
        if (t > 0) {
            double diff = static_cast<double>(t) - static_cast<double>(avg);
            variance += diff * diff;
        }
    }
    variance /= validCount;

    double stdDev = std::sqrt(variance);
    double coefficient = stdDev / static_cast<double>(avg);

    // Condition 1: Variance > 15%
    if (coefficient > 0.15) {
        FSR4_LOG_WARN("[FSR4 Profiler] High variance detected: %.2f%%", coefficient * 100);
        return true;
    }

    // Condition 2: Max > avg * 2
    if (maxVal > avg * 2) {
        FSR4_LOG_WARN("[FSR4 Profiler] Max inference time too high: %llu vs avg %llu",
                      maxVal, avg);
        return true;
    }

    // Condition 3: Average > 8ms
    if (avg > 8000000) {
        FSR4_LOG_WARN("[FSR4 Profiler] Average inference time too high: %.2f ms",
                      avg / 1000000.0);
        return true;
    }

    return false;
}

double calculateInferenceVariance(const std::deque<uint64_t>& inferenceHistory) {
    if (inferenceHistory.empty()) return 0.0;

    uint64_t avg = 0;
    uint32_t validCount = 0;

    for (uint64_t t : inferenceHistory) {
        if (t > 0) {
            avg += t;
            ++validCount;
        }
    }

    if (validCount == 0) return 0.0;
    avg /= validCount;

    if (avg == 0) return 0.0;

    double variance = 0;
    for (uint64_t t : inferenceHistory) {
        if (t > 0) {
            double diff = static_cast<double>(t) - static_cast<double>(avg);
            variance += diff * diff;
        }
    }
    variance /= validCount;

    double stdDev = std::sqrt(variance);
    return stdDev / static_cast<double>(avg);
}

} // namespace vulkan
} // namespace fsr4
