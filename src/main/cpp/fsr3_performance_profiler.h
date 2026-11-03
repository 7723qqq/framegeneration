#ifndef FSR3_PERFORMANCE_PROFILER_H
#define FSR3_PERFORMANCE_PROFILER_H

#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <sstream>

// ============================================================
// GPU Query Platform Abstraction
// Supports OpenGL (GL_TIME_QUERY) and Vulkan (VK_QUERY_TYPE_TIMESTAMP)
// with automatic fallback to CPU timing when GPU queries unavailable.
//
// Vulkan Integration Notes:
//   - When FSR_PROFILER_USE_VULKAN is defined, VkCommandBuffer-based
//     timestamp methods are available for direct command stream injection.
//   - Without external VkDevice registration, the profiler operates in
//     manual timestamp feeding mode via recordGpuTime().
// ============================================================

namespace fsr3 {

// Forward declarations for Vulkan types (only when Vulkan support enabled)
#ifdef FSR_PROFILER_USE_VULKAN
struct VkCommandBuffer_T;
typedef struct VkCommandBuffer_T* VkCommandBuffer;
struct VkDevice_T;
typedef struct VkDevice_T* VkDevice;
struct VkQueryPool_T;
typedef struct VkQueryPool_T* VkQueryPool;
struct VkPhysicalDevice_T;
typedef struct VkPhysicalDevice_T* VkPhysicalDevice;
#endif

/**
 * @brief GPU backend type for query object selection
 */
enum class GpuBackendType {
    None = 0,
    OpenGL,
    Vulkan
};

/**
 * @brief Bottleneck classification for frame analysis
 */
enum class BottleneckType {
    Unknown = 0,
    CpuBound,       // CPU is the primary bottleneck
    GpuBound,       // GPU is the primary bottleneck
    Balanced,       // Both CPU and GPU are well-balanced
    SyncBound       // Synchronization/CPU-GPU communication is bottleneck
};

/**
 * @brief Single timeline entry for visualization export
 */
struct TimelineEntry {
    std::string sectionName;
    double startTimeMs;      ///< Relative to frame start
    double endTimeMs;        ///< Relative to frame end
    double durationMs;
    bool isGpuSection;
    int frameIndex;
};

/**
 * @brief Comprehensive profiler statistics including GPU utilization analysis
 */
struct ProfilerStats {
    double frameTime = 0.0;
    double averageFrameTime = 0.0;
    double minFrameTime = 0.0;
    double maxFrameTime = 0.0;
    double fps = 0.0;
    uint64_t frameCount = 0;
    double totalGpuTime = 0.0;
    double totalCpuTime = 0.0;

    double p50FrameTime = 0.0;
    double p90FrameTime = 0.0;
    double p95FrameTime = 0.0;
    double p99FrameTime = 0.0;
    double stdDeviation = 0.0;
    double variance = 0.0;

    double gpuP50Time = 0.0;
    double gpuP95Time = 0.0;
    double gpuP99Time = 0.0;

    // ---- New GPU utilization fields (P2-1 enhancement) ----
    double gpuUtilizationPercent = 0.0;     ///< Estimated GPU utilization (0-100)
    double cpuGpuRatio = 0.0;               ///< CPU time / GPU time ratio
    double avgGpuSectionTime = 0.0;         ///< Average GPU section duration
    double avgCpuSectionTime = 0.0;         ///< Average CPU-only section duration
    BottleneckType bottleneck = BottleneckType::Unknown;
    int gpuQueryAvailable = 0;              ///< 1 if GPU timing active, 0 if CPU fallback
    GpuBackendType gpuBackend = GpuBackendType::None;

    // ---- Memory tracking fields (P2-1 enhancement) ----
    size_t peakMemoryUsageBytes = 0;        ///< Peak memory usage observed (bytes)
    size_t currentMemoryUsageBytes = 0;     ///< Current estimated memory usage (bytes)
    double memoryUtilizationPercent = 0.0;  ///< Memory utilization as percentage
    int64_t timestampLimitNs = 0;           ///< GPU timestamp period in nanoseconds

    double percentile(double p) const {
        (void)p;  // Reserved for future implementation
        if (frameCount == 0) return 0.0;
        return 0.0;
    }

    /**
     * @brief Get human-readable bottleneck description
     */
    std::string getBottleneckDescription() const {
        switch (bottleneck) {
            case BottleneckType::CpuBound:
                return "CPU Bound - Consider optimizing game logic or reducing draw calls";
            case BottleneckType::GpuBound:
                return "GPU Bound - Consider reducing resolution or visual quality";
            case BottleneckType::Balanced:
                return "Balanced - CPU and GPU workload well-distributed";
            case BottleneckType::SyncBound:
                return "Sync Bound - CPU-GPU synchronization overhead detected";
            default:
                return "Unknown - Insufficient data for analysis";
        }
    }
};

/**
 * @brief FSR Frame Performance Profiler with GPU Timing Support
 *
 * Provides comprehensive CPU and GPU timing instrumentation.
 * When GPU query objects (OpenGL GL_TIME_QUERY / Vulkan VK_QUERY_TYPE_TIMESTAMP)
 * are available, uses hardware timestamps for accurate GPU measurements.
 * Automatically degrades to CPU-side timing when GPU queries are not supported.
 *
 * Usage pattern:
 *   1. Call initialize() once at startup
 *   2. Optionally call setGpuBackend() to enable GPU timing
 *   3. Each frame: beginFrame() ... [sections] ... endFrame()
 *   4. For GPU sections: beginGpuSection("name") ... endGpuSection("name")
 *   5. Retrieve stats via getStats()
 *   6. Export timeline via getTimelineData() / exportTimelineJson()
 */
class FSRFrameProfiler {
public:
    static FSRFrameProfiler& getInstance();

    void initialize();
    void shutdown();

    // ---- Frame-level timing ----
    void beginFrame();
    void endFrame();

    // ---- CPU Section timing ----
    void beginSection(const std::string& name);
    void endSection(const std::string& name);

    // ---- GPU Section timing (P2-1 new) ----

    /**
     * @brief Begin a GPU-timed section using query objects
     *
     * Issues a GPU timestamp at the current point in the command stream.
     * If GPU queries are not available, falls back to CPU timing automatically.
     *
     * @param name  Unique identifier for this GPU section
     */
    void beginGpuSection(const std::string& name);

    /**
     * @brief End a GPU-timed section
     *
     * Issues a second GPU timestamp and calculates elapsed GPU time.
     * The result is stored in both gpuTimes_ and sectionTimes_["gpu:<name>"].
     *
     * @param name  Must match the name passed to beginGpuSection()
     */
    void endGpuSection(const std::string& name);

    /**
     * @brief Set the GPU backend type for query object creation
     *
     * Must be called before initialize() or before first GPU section.
     * Sets up the appropriate query pool for the target API.
     *
     * @param backend  OpenGL or Vulkan; None disables GPU timing
     */
    void setGpuBackend(GpuBackendType backend);

    /**
     * @brief Check if GPU query timing is currently active
     */
    bool isGpuTimingActive() const { return gpuTimingActive_; }

    /**
     * @brief Get the currently configured GPU backend type
     */
    GpuBackendType getGpuBackend() const { return gpuBackend_; }

    // ---- Statistics accessors ----
    double getFrameTime() const;
    double getAverageFrameTime() const;
    double getMinFrameTime() const;
    double getMaxFrameTime() const;
    double getFPS() const;
    double getSectionTime(const std::string& name) const;
    uint64_t getFrameCount() const;

    void reset();
    ProfilerStats getStats();

    double getPercentile(double percentile) const;
    double getPercentile(const std::string& section, double percentile) const;

    /** @brief Manual GPU time recording (legacy API, still supported) */
    void recordGpuTime(double gpuTimeMs);

    bool isInitialized() const { return initialized_; }

    // ---- Timeline export (P2-1 new) ----

    /**
     * @brief Get all recorded timeline entries for visualization
     * @return Vector of timeline entries with timing data
     */
    std::vector<TimelineEntry> getTimelineData() const;

    /**
     * @brief Export timeline data as JSON string for external visualization tools
     * @return JSON-formatted string containing all timeline entries
     */
    std::string exportTimelineJson() const;

    /**
     * @brief Export timeline data as CSV string for spreadsheet analysis
     * @return CSV-formatted string with header row
     */
    std::string exportTimelineCsv() const;

    /**
     * @brief Get the bottleneck analysis result
     * @return BottleneckType enum indicating primary performance limiter
     */
    BottleneckType detectBottleneck();

    /**
     * @brief Get detailed GPU vs CPU comparison report
     * @return Multi-line string with comparative analysis
     */
    std::string getGpuCpuComparisonReport() const;

    // ---- Report Export (P2-1 enhancement) ----

    /**
     * @brief Export full performance report to file (CSV or JSON format)
     *
     * Writes a comprehensive performance report including frame statistics,
     * GPU timing data, section breakdown, bottleneck analysis, and memory
     * tracking information to the specified file path.
     *
     * The output format is determined by the file extension:
     *   - .json  -> JSON formatted report with nested structure
     *   - .csv   -> CSV formatted report suitable for spreadsheet import
     *   - Other  -> Defaults to JSON format
     *
     * @param path  Absolute or relative file path for the report output.
     *               The directory must exist; the file will be created/overwritten.
     * @return true if the report was written successfully, false on I/O error
     *
     * @note Thread-safe: acquires internal mutex during write operation.
     *       Call after collecting sufficient frame data (recommended: 60+ frames).
     */
    bool exportReport(const char* path) const;

    // ---- Vulkan Command Buffer API (P2-1 enhancement) ----

#ifdef FSR_PROFILER_USE_VULKAN
    /**
     * @brief Register external Vulkan device for query pool management
     *
     * Must be called before beginGpuSection() when using Vulkan backend.
     * Stores device handles needed for VkQueryPool creation and timestamp
     * period calibration.
     *
     * @param device        Valid VkDevice handle from the rendering backend
     * @param physicalDevice VkPhysicalDevice for timestamp period query
     * @return true if handles were accepted and stored successfully
     */
    bool registerVulkanDevice(VkDevice device, VkPhysicalDevice physicalDevice);

    /**
     * @brief Begin a GPU-timed section with explicit VkCommandBuffer
     *
     * Issues vkCmdWriteTimestamp(VK_PIPELINE_STAGE_TOP_OF_BIT) into the
     * provided command buffer at the current point in the command stream.
     * This is the preferred Vulkan integration path as it gives accurate
     * GPU pipeline timestamps without CPU-GPU synchronization overhead.
     *
     * @param name  Unique identifier for this GPU section
     * @param cmd   Valid VkCommandBuffer in recording state
     *
     * @pre registerVulkanDevice() must have been called successfully
     * @pre Command buffer must be in VK_RECORDING state
     *
     * @note The matching endGpuSectionVk() must use the same command buffer
     *       or a subsequent submission that preserves ordering. Results are
     *       read back via vkGetQueryPoolResults in endGpuSectionVk().
     */
    void beginGpuSectionVk(const std::string& name, VkCommandBuffer cmd);

    /**
     * @brief End a GPU-timed section with explicit VkCommandBuffer
     *
     * Issues vkCmdWriteTimestamp(VK_PIPELINE_STAGE_BOTTOM_OF_BIT) and
     * reads back query results via vkGetQueryPoolResults with
     * VK_QUERY_RESULT_WAIT_BIT for synchronous accuracy.
     *
     * @param name  Must match the name passed to beginGpuSectionVk()
     * @param cmd   VkCommandBuffer (can be different from begin if same queue)
     * @return Elapsed GPU time in milliseconds, or -1.0 on failure
     *
     * @note This call may stall if GPU has not yet reached the timestamp point.
     *       For non-blocking reads, consider using recordGpuTime() with
     *       async query results read elsewhere.
     */
    double endGpuSectionVk(const std::string& name, VkCommandBuffer cmd);
#endif // FSR_PROFILER_USE_VULKAN

    // ---- Memory Tracking (P2-1 enhancement) ----

    /**
     * @brief Record a memory usage sample for tracking
     *
     * Call this periodically (e.g., once per frame or per second) to build
     * a memory usage profile over time. Tracks peak and computes utilization.
     *
     * @param currentBytes  Current memory allocation size in bytes
     */
    void recordMemoryUsage(size_t currentBytes);

    /**
     * @brief Get estimated GPU utilization percentage
     *
     * Uses a sliding window of recent GPU section times compared to total
     * frame times to estimate how much of each frame the GPU is actively
     * working. Accounts for pipelining overlap between CPU and GPU.
     *
     * @return Value in [0.0, 100.0] representing estimated GPU busy percentage,
     *         or 0.0 if insufficient data available
     */
    double getGpuUtilization() const;

    /**
     * @brief Set the memory budget for utilization calculation
     *
     * @param budgetBytes  Total available memory budget (e.g., VRAM size)
     */
    void setMemoryBudget(size_t budgetBytes);

private:
    FSRFrameProfiler() = default;
    ~FSRFrameProfiler() = default;

    static constexpr size_t MAX_FRAME_HISTORY = 120;
    static constexpr size_t MAX_SECTION_HISTORY = 60;
    static constexpr size_t MAX_TIMELINE_ENTRIES = 500;
    static constexpr size_t MAX_GPU_QUERIES = 32;

    // Core calculation helpers
    double calculatePercentile(const std::vector<double>& sortedData, double percentile) const;
    double calculateStandardDeviation(const std::vector<double>& data, double mean) const;
    void updatePercentiles();

    // GPU query helpers
    bool initGpuQueries();
    void cleanupGpuQueries();
    bool issueGpuTimestampBegin(size_t queryIndex);
    bool issueGpuTimestampEnd(size_t queryIndex);
    double readGpuQueryResult(size_t queryIndex);
    double getCpuFallbackTime(const std::string& name);

    // Bottleneck detection
    BottleneckType analyzeBottleneckInternal() const;

    // ---- CPU timing state ----
    std::chrono::high_resolution_clock::time_point frameStartTime_;
    std::vector<double> frameTimes_;
    std::vector<double> gpuTimes_;
    mutable std::vector<double> sortedFrameTimes_;
    mutable std::vector<double> sortedGpuTimes_;

    std::unordered_map<std::string, std::chrono::high_resolution_clock::time_point> sectionStartTimes_;
    std::unordered_map<std::string, std::vector<double>> sectionTimes_;
    mutable std::unordered_map<std::string, std::vector<double>> sectionSortedTimes_;

    // ---- GPU timing state (P2-1 new) ----
    GpuBackendType gpuBackend_ = GpuBackendType::None;
    bool gpuTimingActive_ = false;
    bool gpuQueryInitialized_ = false;

    // GPU section tracking: maps section name -> (cpu_start_time, query_index)
    struct GpuSectionState {
        std::chrono::high_resolution_clock::time_point cpuStartTime;
        size_t queryIndex;
        bool active;
    };
    std::unordered_map<std::string, GpuSectionState> gpuSectionStates_;

    // Per-frame GPU section results for timeline
    std::vector<TimelineEntry> timelineEntries_;

    // GPU query object handles (opaque - actual types depend on platform)
    // For OpenGL: GLuint query IDs
    // For Vulkan: VkQueryPool + per-query indices
    std::vector<uint64_t> gpuQueryObjects_;
    size_t nextFreeQueryIndex_ = 0;

#ifdef FSR_PROFILER_USE_VULKAN
    // Vulkan device handles for query pool management (registered externally)
    VkDevice vkDevice_ = nullptr;
    VkPhysicalDevice vkPhysicalDevice_ = nullptr;
    VkQueryPool vkQueryPool_ = nullptr;
    int64_t vkTimestampPeriod_ = 0;  ///< Nanoseconds per timestamp tick
    bool vkDeviceRegistered_ = false;
#endif

    // ---- Memory tracking state ----
    size_t memoryBudgetBytes_ = 0;           ///< User-configured memory budget
    size_t peakMemoryUsageBytes_ = 0;        ///< Peak memory observed
    std::vector<size_t> memoryHistory_;      ///< Sliding window of memory samples
    static constexpr size_t MAX_MEMORY_SAMPLES = 120;

    // ---- Accumulated statistics ----
    uint64_t frameCount_ = 0;
    double totalGpuTime_ = 0.0;
    double totalCpuTime_ = 0.0;

    // ---- Percentile cache (mutable for lazy computation) ----
    mutable double p50_ = 0.0;
    mutable double p90_ = 0.0;
    mutable double p95_ = 0.0;
    mutable double p99_ = 0.0;
    mutable double stdDev_ = 0.0;

    mutable double gpuP50_ = 0.0;
    mutable double gpuP95_ = 0.0;
    mutable double gpuP99_ = 0.0;

    mutable bool percentilesDirty_ = true;
    bool initialized_ = false;
    mutable std::mutex mutex_;
};

// ============================================================
// Inline template implementations
// ============================================================

inline double FSRFrameProfiler::calculatePercentile(
    const std::vector<double>& sortedData, double percentile) const
{
    if (sortedData.empty()) {
        return 0.0;
    }

    if (percentile <= 0.0) {
        return sortedData.front();
    }
    if (percentile >= 100.0) {
        return sortedData.back();
    }

    double index = (percentile / 100.0) * (sortedData.size() - 1);
    size_t lowerIndex = static_cast<size_t>(std::floor(index));
    size_t upperIndex = static_cast<size_t>(std::ceil(index));

    if (lowerIndex == upperIndex || upperIndex >= sortedData.size()) {
        return sortedData[lowerIndex];
    }

    double fraction = index - lowerIndex;
    return sortedData[lowerIndex] * (1.0 - fraction) + sortedData[upperIndex] * fraction;
}

inline double FSRFrameProfiler::calculateStandardDeviation(
    const std::vector<double>& data, double mean) const
{
    if (data.size() < 2) {
        return 0.0;
    }

    double sumSquaredDiff = 0.0;
    for (double val : data) {
        double diff = val - mean;
        sumSquaredDiff += diff * diff;
    }

    double variance = sumSquaredDiff / (data.size() - 1);
    return std::sqrt(variance);
}

} // namespace fsr3

#endif // FSR3_PERFORMANCE_PROFILER_H
