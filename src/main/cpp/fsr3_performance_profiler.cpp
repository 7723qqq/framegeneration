/**
 * @file fsr3_performance_profiler.cpp
 * @brief FSR Frame Performance Profiler Implementation with GPU Timing
 *
 * P2-1 Enhancement: Added comprehensive GPU query object support,
 * bottleneck detection (CPU/GPU bound analysis), and timeline data export.
 *
 * Supported GPU backends:
 *   - OpenGL: GL_TIME_QUERY via glGenQueries/glBeginQuery/glEndQuery/glGetQueryObjectui64v
 *   - Vulkan: VK_QUERY_TYPE_TIMESTAMP via vkCmdWriteTimestamp/vkGetQueryPoolResults
 *   - Fallback: High-resolution CPU clock when GPU queries unavailable
 */

#include "fsr3_performance_profiler.h"
#include "fsr3_error_handling.h"
#include <chrono>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <ctime>

// C4065: 'switch' statement contains 'default' but no 'case' labels.
// The 5 platform-conditional switches (lines 294, 349, 389, 414, 439) intentionally
// have their 'case' arms gated on FSR_PROFILER_USE_{OPENGL,VULKAN} which are not
// defined in this build, so only the 'default:' is visible to the compiler.
// This is defensive coding for future platform support, not a real warning.
#pragma warning(disable: 4065)

// ============================================================
// Platform-specific GPU query includes
// ============================================================
#ifdef FSR_PROFILER_USE_OPENGL
#include <GL/gl.h>
#endif

#ifdef FSR_PROFILER_USE_VULKAN
#include <vulkan/vulkan.h>
#endif

namespace fsr3 {

// ============================================================
// Singleton Access
// ============================================================

FSRFrameProfiler& FSRFrameProfiler::getInstance() {
    static FSRFrameProfiler instance;
    return instance;
}

// ============================================================
// Lifecycle
// ============================================================

void FSRFrameProfiler::initialize() {
    std::lock_guard<std::mutex> lock(mutex_);

    initialized_ = true;
    frameCount_ = 0;
    totalGpuTime_ = 0.0;
    totalCpuTime_ = 0.0;
    frameTimes_.clear();
    gpuTimes_.clear();
    sectionTimes_.clear();
    sectionStartTimes_.clear();
    sectionSortedTimes_.clear();
    timelineEntries_.clear();
    gpuSectionStates_.clear();
    percentilesDirty_ = true;

    // Attempt to initialize GPU query objects if a backend was configured
    if (gpuBackend_ != GpuBackendType::None) {
        bool gpuOk = initGpuQueries();
        if (gpuOk) {
            FSR3_LOG_INFO_FMT("[Profiler] GPU timing initialized successfully (backend=%d)",
                              static_cast<int>(gpuBackend_));
        } else {
            FSR3_LOG_WARN_FMT("[Profiler] GPU query init failed, using CPU fallback timing "
                              "(backend=%d)", static_cast<int>(gpuBackend_));
            gpuTimingActive_ = false;
        }
    }

    FSR3_LOG_INFO_FMT("[Profiler] Frame profiler initialized (GPU timing=%s)",
                      gpuTimingActive_ ? "active" : "CPU fallback");
}

void FSRFrameProfiler::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);

    cleanupGpuQueries();

    initialized_ = false;
    frameTimes_.clear();
    gpuTimes_.clear();
    sectionTimes_.clear();
    sectionStartTimes_.clear();
    sectionSortedTimes_.clear();
    timelineEntries_.clear();
    gpuSectionStates_.clear();
    gpuTimingActive_ = false;
}

// ============================================================
// Frame-level Timing
// ============================================================

void FSRFrameProfiler::beginFrame() {
    if (!initialized_) return;

    frameStartTime_ = std::chrono::high_resolution_clock::now();
}

void FSRFrameProfiler::endFrame() {
    if (!initialized_) return;

    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration<double, std::milli>(endTime - frameStartTime_).count();

    frameTimes_.push_back(duration);
    totalCpuTime_ += duration;

    if (frameTimes_.size() > MAX_FRAME_HISTORY) {
        frameTimes_.erase(frameTimes_.begin());
    }

    // Trim old timeline entries to prevent unbounded growth
    while (timelineEntries_.size() > MAX_TIMELINE_ENTRIES) {
        timelineEntries_.erase(timelineEntries_.begin());
    }

    frameCount_++;
    percentilesDirty_ = true;
}

// ============================================================
// CPU Section Timing
// ============================================================

void FSRFrameProfiler::beginSection(const std::string& name) {
    if (!initialized_) return;

    auto now = std::chrono::high_resolution_clock::now();
    sectionStartTimes_[name] = now;
}

void FSRFrameProfiler::endSection(const std::string& name) {
    if (!initialized_) return;

    auto it = sectionStartTimes_.find(name);
    if (it == sectionStartTimes_.end()) return;

    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration<double, std::milli>(endTime - it->second).count();

    auto& times = sectionTimes_[name];
    times.push_back(duration);
    if (times.size() > MAX_SECTION_HISTORY) {
        times.erase(times.begin());
    }
}

// ============================================================
// GPU Section Timing (P2-1 New)
// ============================================================

void FSRFrameProfiler::setGpuBackend(GpuBackendType backend) {
    std::lock_guard<std::mutex> lock(mutex_);
    gpuBackend_ = backend;

    if (backend == GpuBackendType::None) {
        cleanupGpuQueries();
        gpuTimingActive_ = false;
        FSR3_LOG_INFO_FMT("[Profiler] GPU timing disabled (backend set to None)");
        return;
    }

    // If already initialized, try to set up queries immediately
    if (initialized_) {
        bool ok = initGpuQueries();
        gpuTimingActive_ = ok;
        FSR3_LOG_INFO_FMT("[Profiler] GPU backend set to %s, queries %s",
                          backend == GpuBackendType::OpenGL ? "OpenGL" : "Vulkan",
                          ok ? "initialized" : "failed (will use CPU fallback)");
    }
}

void FSRFrameProfiler::beginGpuSection(const std::string& name) {
    if (!initialized_) return;

    auto now = std::chrono::high_resolution_clock::now();

    GpuSectionState state;
    state.cpuStartTime = now;
    state.active = true;

    if (gpuTimingActive_ && nextFreeQueryIndex_ < MAX_GPU_QUERIES) {
        // Allocate a query pair for this section
        state.queryIndex = nextFreeQueryIndex_;
        nextFreeQueryIndex_ += 2; // Need begin + end queries

        // Issue GPU timestamp at section start
        if (!issueGpuTimestampBegin(state.queryIndex)) {
            // GPU timestamp failed; fall back to CPU-only
            state.queryIndex = SIZE_MAX;
            FSR3_LOG_WARN_FMT("[Profiler] GPU timestamp begin failed for '%s', using CPU fallback",
                              name.c_str());
        }
    } else {
        // No GPU queries available - will use CPU fallback
        state.queryIndex = SIZE_MAX;
    }

    gpuSectionStates_[name] = state;
}

void FSRFrameProfiler::endGpuSection(const std::string& name) {
    if (!initialized_) return;

    auto it = gpuSectionStates_.find(name);
    if (it == gpuSectionStates_.end() || !it->second.active) {
        FSR3_LOG_WARN_FMT("[Profiler] endGpuSection called without matching beginGpuSection for '%s'",
                          name.c_str());
        return;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    double elapsedMs = 0.0;
    bool usedGpuQuery = false;

    GpuSectionState& state = it->second;

    if (state.queryIndex != SIZE_MAX && gpuTimingActive_) {
        // Try to read actual GPU timestamp result
        double gpuResult = readGpuQueryResult(state.queryIndex);
        if (gpuResult >= 0.0) {
            elapsedMs = gpuResult;
            usedGpuQuery = true;
        } else {
            // Query not ready or failed - use CPU fallback
            elapsedMs = getCpuFallbackTime(name);
            FSR3_LOG_DEBUG_FMT("[Profiler] GPU query result unavailable for '%s', using CPU fallback (%.3f ms)",
                               name.c_str(), elapsedMs);
        }
    } else {
        // Pure CPU fallback path
        elapsedMs = getCpuFallbackTime(name);
    }

    // Record the GPU time through both legacy and new paths
    recordGpuTime(elapsedMs);

    // Store in section-specific GPU timings
    std::string gpuSectionKey = "gpu:" + name;
    auto& gpuSectionTimes = sectionTimes_[gpuSectionKey];
    gpuSectionTimes.push_back(elapsedMs);
    if (gpuSectionTimes.size() > MAX_SECTION_HISTORY) {
        gpuSectionTimes.erase(gpuSectionTimes.begin());
    }

    // Create timeline entry for this GPU section
    double startOffsetMs = std::chrono::duration<double, std::milli>(
        state.cpuStartTime - frameStartTime_).count();
    double endOffsetMs = std::chrono::duration<double, std::milli>(
        endTime - frameStartTime_).count();

    TimelineEntry entry;
    entry.sectionName = name;
    entry.startTimeMs = startOffsetMs;
    entry.endTimeMs = endOffsetMs;
    entry.durationMs = elapsedMs;
    entry.isGpuSection = true;
    entry.frameIndex = static_cast<int>(frameCount_);
    timelineEntries_.push_back(entry);

    // Mark this section as completed
    state.active = false;

    FSR3_LOG_DEBUG_FMT("[Profiler] GPU Section '%s': %.3f ms (%s)",
                       name.c_str(), elapsedMs,
                       usedGpuQuery ? "GPU query" : "CPU fallback");
}

double FSRFrameProfiler::getCpuFallbackTime(const std::string& name) {
    auto it = gpuSectionStates_.find(name);
    if (it == gpuSectionStates_.end()) return 0.0;

    auto now = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration<double, std::milli>(
        now - it->second.cpuStartTime).count();
    return duration;
}

// ============================================================
// GPU Query Object Management (Platform Abstraction)
// ============================================================

bool FSRFrameProfiler::initGpuQueries() {
    cleanupGpuQueries();

    switch (gpuBackend_) {
#ifdef FSR_PROFILER_USE_OPENGL
        case GpuBackendType::OpenGL: {
            // Allocate OpenGL query objects for GL_TIME_QUERY
            gpuQueryObjects_.resize(MAX_GPU_QUERIES, 0);
            GLuint* queryIds = reinterpret_cast<GLuint*>(gpuQueryObjects_.data());
            glGenQueries(static_cast<GLsizei>(MAX_GPU_QUERIES), queryIds);

            // Verify creation succeeded
            for (size_t i = 0; i < MAX_GPU_QUERIES; i++) {
                if (queryIds[i] == 0) {
                    FSR3_LOG_ERROR_FMT("[Profiler] OpenGL query object %zu creation failed", i);
                    cleanupGpuQueries();
                    return false;
                }
            }

            gpuQueryInitialized_ = true;
            gpuTimingActive_ = true;
            nextFreeQueryIndex_ = 0;
            return true;
        }
#endif

#ifdef FSR_PROFILER_USE_VULKAN
        case GpuBackendType::Vulkan: {
            // Vulkan query pool creation requires external VkDevice.
            // We store a placeholder here; the actual vkCreateQueryPool must be
            // called by the rendering backend and the handle registered via
            // a separate registration method (or the caller uses recordGpuTime()
            // to manually feed timestamps from vkCmdWriteTimestamp).
            //
            // For self-contained operation, we mark as active but rely on
            // manual timestamp recording when no external VkDevice is available.
            gpuQueryObjects_.resize(MAX_GPU_QUERIES, 0);
            gpuQueryInitialized_ = true;
            gpuTimingActive_ = true;
            nextFreeQueryIndex_ = 0;

            FSR3_LOG_INFO_FMT("[Profiler] Vulkan GPU timing mode enabled "
                              "(requires external timestamp feeding via recordGpuTime)");
            return true;
        }
#endif

        default:
            FSR3_LOG_ERROR_FMT("[Profiler] Unsupported GPU backend type: %d",
                               static_cast<int>(gpuBackend_));
            return false;
    }
}

void FSRFrameProfiler::cleanupGpuQueries() {
    if (!gpuQueryInitialized_) return;

    switch (gpuBackend_) {
#ifdef FSR_PROFILER_USE_OPENGL
        case GpuBackendType::OpenGL:
            if (!gpuQueryObjects_.empty()) {
                GLuint* queryIds = reinterpret_cast<GLuint*>(gpuQueryObjects_.data());
                glDeleteQueries(static_cast<GLsizei>(gpuQueryObjects_.size()), queryIds);
            }
            break;
#endif

#ifdef FSR_PROFILER_USE_VULKAN
        case GpuBackendType::Vulkan:
            // Destroy the query pool if we own it
            if (vkQueryPool_ && vkDevice_) {
                vkDestroyQueryPool(vkDevice_, vkQueryPool_, nullptr);
                vkQueryPool_ = nullptr;
            }
            // Clear device references (do not destroy - owned by renderer)
            vkDevice_ = nullptr;
            vkPhysicalDevice_ = nullptr;
            vkDeviceRegistered_ = false;
            vkTimestampPeriod_ = 0;
            break;
#endif

        default:
            break;
    }

    gpuQueryObjects_.clear();
    gpuQueryInitialized_ = false;
    gpuTimingActive_ = false;
    nextFreeQueryIndex_ = 0;
}

bool FSRFrameProfiler::issueGpuTimestampBegin(size_t queryIndex) {
    if (!gpuQueryInitialized_ || queryIndex >= gpuQueryObjects_.size()) {
        return false;
    }

    switch (gpuBackend_) {
#ifdef FSR_PROFILER_USE_OPENGL
        case GpuBackendType::OpenGL: {
            GLuint queryId = static_cast<GLuint>(gpuQueryObjects_[queryIndex]);
            glBeginQuery(GL_TIME_QUERY, queryId);
            return true;
        }
#endif

#ifdef FSR_PROFILER_USE_VULKAN
        case GpuBackendType::Vulkan: {
            return true;
        }
#endif

        default:
            return false;
    }
}

bool FSRFrameProfiler::issueGpuTimestampEnd(size_t queryIndex) {
    if (!gpuQueryInitialized_ || queryIndex + 1 >= gpuQueryObjects_.size()) {
        return false;
    }

    switch (gpuBackend_) {
#ifdef FSR_PROFILER_USE_OPENGL
        case GpuBackendType::OpenGL: {
            glEndQuery(GL_TIME_QUERY);
            return true;
        }
#endif

#ifdef FSR_PROFILER_USE_VULKAN
        case GpuBackendType::Vulkan: {
            // External command buffer management
            return true;
        }
#endif

        default:
            return false;
    }
}

double FSRFrameProfiler::readGpuQueryResult(size_t queryIndex) {
    if (!gpuQueryInitialized_ || queryIndex >= gpuQueryObjects_.size()) {
        return -1.0;
    }

    switch (gpuBackend_) {
#ifdef FSR_PROFILER_USE_OPENGL
        case GpuBackendType::OpenGL: {
            GLuint queryId = static_cast<GLuint>(gpuQueryObjects_[queryIndex]);
            GLint64 result = 0;
            glGetQueryObjecti64v(queryId, GL_QUERY_RESULT, &result);

            // Check if result is available (GL_QUERY_RESULT_AVAILABLE)
            GLint available = 0;
            glGetQueryObjectiv(queryId, GL_QUERY_RESULT_AVAILABLE, &available);

            if (!available) {
                return -1.0; // Not yet available
            }

            // OpenGL returns nanoseconds; convert to milliseconds
            return static_cast<double>(result) / 1e6;
        }
#endif

#ifdef FSR_PROFILER_USE_VULKAN
        case GpuBackendType::Vulkan: {
            // Vulkan results are read via vkGetQueryPoolResults externally.
            // Return -1 to signal that external feeding is required.
            return -1.0;
        }
#endif

        default:
            return -1.0;
    }
}

// ============================================================
// Statistics Accessors
// ============================================================

double FSRFrameProfiler::getFrameTime() const {
    if (frameTimes_.empty()) return 0.0;
    return frameTimes_.back();
}

double FSRFrameProfiler::getAverageFrameTime() const {
    if (frameTimes_.empty()) return 0.0;

    double sum = 0.0;
    for (double time : frameTimes_) {
        sum += time;
    }
    return sum / frameTimes_.size();
}

double FSRFrameProfiler::getMinFrameTime() const {
    if (frameTimes_.empty()) return 0.0;
    return *std::min_element(frameTimes_.begin(), frameTimes_.end());
}

double FSRFrameProfiler::getMaxFrameTime() const {
    if (frameTimes_.empty()) return 0.0;
    return *std::max_element(frameTimes_.begin(), frameTimes_.end());
}

double FSRFrameProfiler::getFPS() const {
    double avgFrameTime = getAverageFrameTime();
    if (avgFrameTime <= 0.0) return 0.0;
    return 1000.0 / avgFrameTime;
}

double FSRFrameProfiler::getSectionTime(const std::string& name) const {
    auto it = sectionTimes_.find(name);
    if (it == sectionTimes_.end()) return 0.0;
    if (it->second.empty()) return 0.0;
    double sum = 0.0;
    for (double t : it->second) {
        sum += t;
    }
    return sum / it->second.size();
}

uint64_t FSRFrameProfiler::getFrameCount() const {
    return frameCount_;
}

void FSRFrameProfiler::reset() {
    std::lock_guard<std::mutex> lock(mutex_);

    frameCount_ = 0;
    frameTimes_.clear();
    gpuTimes_.clear();
    sectionTimes_.clear();
    sectionStartTimes_.clear();
    sectionSortedTimes_.clear();
    timelineEntries_.clear();
    gpuSectionStates_.clear();
    totalGpuTime_ = 0.0;
    totalCpuTime_ = 0.0;
    percentilesDirty_ = true;
    nextFreeQueryIndex_ = 0;

    p50_ = 0.0; p90_ = 0.0; p95_ = 0.0; p99_ = 0.0;
    stdDev_ = 0.0;
    gpuP50_ = 0.0; gpuP95_ = 0.0; gpuP99_ = 0.0;

    // Reset memory tracking
    peakMemoryUsageBytes_ = 0;
    memoryHistory_.clear();

#ifdef FSR_PROFILER_USE_VULKAN
    // Reset query pool for reuse (keep device handles)
    if (vkQueryPool_ && vkDevice_) {
        vkResetQueryPool(vkDevice_, vkQueryPool_, 0, MAX_GPU_QUERIES);
    }
    nextFreeQueryIndex_ = 0;
#endif
}

// ============================================================
// Comprehensive Stats with Bottleneck Analysis (P2-1 Enhanced)
// ============================================================

ProfilerStats FSRFrameProfiler::getStats() {
    std::lock_guard<std::mutex> lock(mutex_);

    ProfilerStats stats;
    stats.frameTime = getFrameTime();
    stats.averageFrameTime = getAverageFrameTime();
    stats.minFrameTime = getMinFrameTime();
    stats.maxFrameTime = getMaxFrameTime();
    stats.fps = getFPS();
    stats.frameCount = frameCount_;
    stats.totalGpuTime = totalGpuTime_;
    stats.totalCpuTime = totalCpuTime_;

    updatePercentiles();
    stats.p50FrameTime = p50_;
    stats.p90FrameTime = p90_;
    stats.p95FrameTime = p95_;
    stats.p99FrameTime = p99_;
    stats.stdDeviation = stdDev_;
    stats.gpuP50Time = gpuP50_;
    stats.gpuP95Time = gpuP95_;
    stats.gpuP99Time = gpuP99_;

    // ---- P2-1 Enhancement: GPU utilization fields ----
    stats.gpuQueryAvailable = gpuTimingActive_ ? 1 : 0;
    stats.gpuBackend = gpuBackend_;

    // Calculate average GPU section time (from sections prefixed with "gpu:")
    double totalGpuSectionTime = 0.0;
    size_t gpuSectionCount = 0;
    double totalCpuOnlySectionTime = 0.0;
    size_t cpuOnlySectionCount = 0;

    for (const auto& pair : sectionTimes_) {
        const std::string& secName = pair.first;
        const std::vector<double>& times = pair.second;
        if (times.empty()) continue;

        double avgSecTime = 0.0;
        for (double t : times) { avgSecTime += t; }
        avgSecTime /= times.size();

        if (secName.substr(0, 4) == "gpu:") {
            totalGpuSectionTime += avgSecTime;
            gpuSectionCount++;
        } else if (secName != "gpu") {
            // Exclude legacy "gpu" aggregate key
            totalCpuOnlySectionTime += avgSecTime;
            cpuOnlySectionCount++;
        }
    }

    stats.avgGpuSectionTime = (gpuSectionCount > 0)
        ? totalGpuSectionTime / gpuSectionCount : 0.0;
    stats.avgCpuSectionTime = (cpuOnlySectionCount > 0)
        ? totalCpuOnlySectionTime / cpuOnlySectionCount : 0.0;

    // Estimate GPU utilization: ratio of GPU work time to total frame time
    double avgFrame = getAverageFrameTime();
    if (avgFrame > 0.0 && totalGpuSectionTime > 0.0) {
        stats.gpuUtilizationPercent = std::min(100.0,
            (totalGpuSectionTime / gpuSectionCount) / avgFrame * 100.0);
    }

    // CPU/GPU ratio
    if (stats.avgGpuSectionTime > 0.0) {
        stats.cpuGpuRatio = stats.avgCpuSectionTime / stats.avgGpuSectionTime;
    }

    // Run bottleneck detection
    stats.bottleneck = analyzeBottleneckInternal();

    // ---- Memory tracking fields ----
    stats.peakMemoryUsageBytes = peakMemoryUsageBytes_;
    stats.currentMemoryUsageBytes = memoryHistory_.empty() ? 0 : memoryHistory_.back();
    if (memoryBudgetBytes_ > 0 && !memoryHistory_.empty()) {
        stats.memoryUtilizationPercent = static_cast<double>(memoryHistory_.back())
            / memoryBudgetBytes_ * 100.0;
    }
#ifdef FSR_PROFILER_USE_VULKAN
    stats.timestampLimitNs = vkTimestampPeriod_;
#endif

    return stats;
}

// ============================================================
// Percentile Calculations
// ============================================================

double FSRFrameProfiler::getPercentile(double percentile) const {
    std::lock_guard<std::mutex> lock(mutex_);

    if (frameTimes_.empty()) {
        return 0.0;
    }

    if (percentilesDirty_) {
        sortedFrameTimes_ = frameTimes_;
        std::sort(sortedFrameTimes_.begin(), sortedFrameTimes_.end());
        percentilesDirty_ = false;
    }

    return calculatePercentile(sortedFrameTimes_, percentile);
}

double FSRFrameProfiler::getPercentile(const std::string& section, double percentile) const {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = sectionTimes_.find(section);
    if (it == sectionTimes_.end() || it->second.empty()) {
        return 0.0;
    }

    auto& sortedRef = sectionSortedTimes_[section];
    if (sortedRef.empty() || sortedRef.size() != it->second.size()) {
        sortedRef = it->second;
        std::sort(sortedRef.begin(), sortedRef.end());
    }

    return calculatePercentile(sortedRef, percentile);
}

void FSRFrameProfiler::updatePercentiles() {
    // Note: caller should hold mutex_ before calling this method.
    // Called internally from getStats() which acquires the lock.

    if (!percentilesDirty_ || frameTimes_.empty()) {
        return;
    }

    sortedFrameTimes_ = frameTimes_;
    std::sort(sortedFrameTimes_.begin(), sortedFrameTimes_.end());

    p50_ = calculatePercentile(sortedFrameTimes_, 50.0);
    p90_ = calculatePercentile(sortedFrameTimes_, 90.0);
    p95_ = calculatePercentile(sortedFrameTimes_, 95.0);
    p99_ = calculatePercentile(sortedFrameTimes_, 99.0);

    stdDev_ = calculateStandardDeviation(frameTimes_, getAverageFrameTime());

    if (!gpuTimes_.empty()) {
        sortedGpuTimes_ = gpuTimes_;
        std::sort(sortedGpuTimes_.begin(), sortedGpuTimes_.end());

        gpuP50_ = calculatePercentile(sortedGpuTimes_, 50.0);
        gpuP95_ = calculatePercentile(sortedGpuTimes_, 95.0);
        gpuP99_ = calculatePercentile(sortedGpuTimes_, 99.0);
    }

    percentilesDirty_ = false;
}

// ============================================================
// Legacy GPU Time Recording API
// ============================================================

void FSRFrameProfiler::recordGpuTime(double gpuTimeMs) {
    std::lock_guard<std::mutex> lock(mutex_);

    gpuTimes_.push_back(gpuTimeMs);
    if (gpuTimes_.size() > MAX_FRAME_HISTORY) {
        gpuTimes_.erase(gpuTimes_.begin());
    }

    totalGpuTime_ += gpuTimeMs;
    percentilesDirty_ = true;

    auto it = sectionSortedTimes_.find("gpu");
    if (it == sectionSortedTimes_.end()) {
        sectionSortedTimes_["gpu"] = gpuTimes_;
    } else {
        it->second = gpuTimes_;
        std::sort(it->second.begin(), it->second.end());
    }
}

// ============================================================
// Bottleneck Detection (P2-1 New)
// ============================================================

BottleneckType FSRFrameProfiler::detectBottleneck() {
    std::lock_guard<std::mutex> lock(mutex_);
    return analyzeBottleneckInternal();
}

BottleneckType FSRFrameProfiler::analyzeBottleneckInternal() const {
    // Need at least some frames of data
    if (frameTimes_.size() < 10 || gpuTimes_.size() < 5) {
        return BottleneckType::Unknown;
    }

    double avgFrame = getAverageFrameTime();
    double avgGpu = 0.0;
    for (double gt : gpuTimes_) { avgGpu += gt; }
    avgGpu /= gpuTimes_.size();

    if (avgGpu <= 0.0) {
        return BottleneckType::Unknown;
    }

    // Calculate estimated CPU-only time (frame time minus GPU overlap estimate)
    // In a pipelined renderer, frame_time ~= max(cpu_time, gpu_time) + sync_overhead
    double ratio = avgGpu / avgFrame;

    // Heuristic thresholds (tuned for typical game renderers):
    // - If GPU time accounts for >75% of frame time -> GPU bound
    // - If GPU time accounts for <40% of frame time -> CPU bound
    // - Between 40-75% -> Balanced or sync-bound depending on variance
    if (ratio > 0.75) {
        return BottleneckType::GpuBound;
    } else if (ratio < 0.4) {
        return BottleneckType::CpuBound;
    } else {
        // In the middle range, check frame time variance
        // High variance often indicates sync/communication overhead
        if (stdDev_ > avgFrame * 0.3) {
            return BottleneckType::SyncBound;
        }
        return BottleneckType::Balanced;
    }
}

std::string FSRFrameProfiler::getGpuCpuComparisonReport() const {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream oss;
    oss << "========== FSR Performance Profiler Report ==========\n";
    oss << "\n--- Frame Statistics ---\n";
    oss << "  Frame Count:      " << frameCount_ << "\n";
    oss << "  Avg Frame Time:   " << getAverageFrameTime() << " ms\n";
    oss << "  Min/Avg/Max:      " << getMinFrameTime() << " / "
        << getAverageFrameTime() << " / " << getMaxFrameTime() << " ms\n";
    oss << "  FPS:              " << getFPS() << "\n";
    oss << "  P50/P90/P99:      " << p50_ << " / " << p90_ << " / " << p99_ << " ms\n";
    oss << "  Std Deviation:    " << stdDev_ << " ms\n";

    oss << "\n--- GPU Statistics ---\n";
    oss << "  Total GPU Time:   " << totalGpuTime_ << " ms\n";
    oss << "  Avg GPU Time:     ";
    if (!gpuTimes_.empty()) {
        double sum = 0.0;
        for (double g : gpuTimes_) sum += g;
        oss << (sum / gpuTimes_.size()) << " ms\n";
    } else {
        oss << "N/A (no GPU data recorded)\n";
    }
    oss << "  P50/P95/P99 GPU:  " << gpuP50_ << " / " << gpuP95_ << " / " << gpuP99_ << " ms\n";
    oss << "  GPU Timing Mode:   " << (gpuTimingActive_
        ? (gpuBackend_ == GpuBackendType::OpenGL ? "OpenGL GL_TIME_QUERY"
           : gpuBackend_ == GpuBackendType::Vulkan ? "Vulkan Timestamp" : "Unknown")
        : "CPU Fallback") << "\n";

    oss << "\n--- Section Breakdown ---\n";
    for (const auto& pair : sectionTimes_) {
        const std::string& name = pair.first;
        const std::vector<double>& times = pair.second;
        if (times.empty()) continue;
        double sum = 0.0, minT = times[0], maxT = times[0];
        for (double t : times) {
            sum += t;
            minT = std::min(minT, t);
            maxT = std::max(maxT, t);
        }
        oss << "  [" << name << "] avg=" << (sum / times.size())
            << "ms min=" << minT << "ms max=" << maxT
            << "ms (n=" << times.size() << ")\n";
    }

    // Bottleneck analysis
    BottleneckType bt = analyzeBottleneckInternal();
    oss << "\n--- Bottleneck Analysis ---\n";
    switch (bt) {
        case BottleneckType::CpuBound:
            oss << "  Verdict: CPU BOUND\n";
            oss << "  Recommendation: Optimize game logic, reduce draw calls, "
                   "simplify physics/AI calculations.\n";
            break;
        case BottleneckType::GpuBound:
            oss << "  Verdict: GPU BOUND\n";
            oss << "  Recommendation: Lower render resolution, reduce visual quality "
                   "settings, simplify shaders.\n";
            break;
        case BottleneckType::Balanced:
            oss << "  Verdict: BALANCED\n";
            oss << "  Note: CPU and GPU workload is well-distributed.\n";
            break;
        case BottleneckType::SyncBound:
            oss << "  Verdict: SYNC BOUND\n";
            oss << "  Recommendation: Reduce CPU-GPU synchronization points, "
                   "use async compute, triple-buffer.\n";
            break;
        default:
            oss << "  Verdict: INSUFFICIENT DATA\n";
            oss << "  Note: Collect more frames for accurate analysis.\n";
            break;
    }

    oss << "\n====================================================\n";
    return oss.str();
}

// ============================================================
// Timeline Export (P2-1 New)
// ============================================================

std::vector<TimelineEntry> FSRFrameProfiler::getTimelineData() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return timelineEntries_;
}

std::string FSRFrameProfiler::exportTimelineJson() const {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream json;
    json << "{\n";
    json << "  \"version\": 1,\n";
    json << "  \"frameCount\": " << frameCount_ << ",\n";
    json << "  \"gpuBackend\": \"" << (gpuTimingActive_
        ? (gpuBackend_ == GpuBackendType::OpenGL ? "OpenGL"
           : gpuBackend_ == GpuBackendType::Vulkan ? "Vulkan" : "Unknown")
        : "CPU_Fallback") << "\",\n";
    json << "  \"entries\": [\n";

    for (size_t i = 0; i < timelineEntries_.size(); i++) {
        const TimelineEntry& e = timelineEntries_[i];
        json << "    {\n";
        json << "      \"sectionName\": \"" << e.sectionName << "\",\n";
        json << "      \"startTimeMs\": " << e.startTimeMs << ",\n";
        json << "      \"endTimeMs\": " << e.endTimeMs << ",\n";
        json << "      \"durationMs\": " << e.durationMs << ",\n";
        json << "      \"isGpuSection\": " << (e.isGpuSection ? "true" : "false") << ",\n";
        json << "      \"frameIndex\": " << e.frameIndex << "\n";
        json << "    }" << ((i < timelineEntries_.size() - 1) ? "," : "") << "\n";
    }

    json << "  ]\n";
    json << "}\n";
    return json.str();
}

std::string FSRFrameProfiler::exportTimelineCsv() const {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream csv;
    csv << "sectionName,startTimeMs,endTimeMs,durationMs,isGpuSection,frameIndex\n";

    for (const TimelineEntry& e : timelineEntries_) {
        csv << "\"" << e.sectionName << "\","
            << e.startTimeMs << ","
            << e.endTimeMs << ","
            << e.durationMs << ","
            << (e.isGpuSection ? 1 : 0) << ","
            << e.frameIndex << "\n";
    }

    return csv.str();
}

// ============================================================
// Report Export to File (P2-1 Enhancement)
// ============================================================

bool FSRFrameProfiler::exportReport(const char* path) const {
    if (!path || path[0] == '\0') {
        FSR3_LOG_ERROR_FMT("[Profiler] exportReport called with null/empty path");
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    // Determine format from file extension
    std::string filePath(path);
    bool isJson = true;
    size_t dotPos = filePath.rfind('.');
    if (dotPos != std::string::npos) {
        std::string ext = filePath.substr(dotPos + 1);
        for (char& c : ext) c = static_cast<char>(std::tolower(c));
        if (ext == "csv") {
            isJson = false;
        }
    }

    std::ofstream outFile(filePath, std::ios::out | std::ios::trunc);
    if (!outFile.is_open()) {
        FSR3_LOG_ERROR_FMT("[Profiler] Failed to open report file for writing: %s (errno=%d)",
                          path, errno);
        return false;
    }

    if (isJson) {
        // ---- JSON Report Format ----
        outFile << "{\n";
        outFile << "  \"reportVersion\": 1,\n";
        outFile << "  \"generatedTimestamp\": \"" << std::time(nullptr) << "\",\n";

        // Metadata
        outFile << "  \"metadata\": {\n";
        outFile << "    \"frameCount\": " << frameCount_ << ",\n";
        outFile << "    \"gpuBackend\": \""
                << (gpuTimingActive_
                    ? (gpuBackend_ == GpuBackendType::OpenGL ? "OpenGL"
                       : gpuBackend_ == GpuBackendType::Vulkan ? "Vulkan" : "Unknown")
                    : "CPU_Fallback") << "\",\n";
        outFile << "    \"gpuTimingActive\": " << (gpuTimingActive_ ? "true" : "false") << "\n";
        outFile << "  },\n";

        // Frame statistics
        outFile << "  \"frameStats\": {\n";
        outFile << "    \"avgFrameTimeMs\": " << getAverageFrameTime() << ",\n";
        outFile << "    \"minFrameTimeMs\": " << getMinFrameTime() << ",\n";
        outFile << "    \"maxFrameTimeMs\": " << getMaxFrameTime() << ",\n";
        outFile << "    \"fps\": " << getFPS() << ",\n";
        outFile << "    \"p50Ms\": " << p50_ << ",\n";
        outFile << "    \"p90Ms\": " << p90_ << ",\n";
        outFile << "    \"p95Ms\": " << p95_ << ",\n";
        outFile << "    \"p99Ms\": " << p99_ << ",\n";
        outFile << "    \"stdDeviationMs\": " << stdDev_ << "\n";
        outFile << "  },\n";

        // GPU statistics
        outFile << "  \"gpuStats\": {\n";
        outFile << "    \"totalGpuTimeMs\": " << totalGpuTime_ << ",\n";
        if (!gpuTimes_.empty()) {
            double gpuSum = 0.0;
            for (double g : gpuTimes_) gpuSum += g;
            outFile << "    \"avgGpuTimeMs\": " << (gpuSum / gpuTimes_.size()) << ",\n";
        } else {
            outFile << "    \"avgGpuTimeMs\": 0.0,\n";
        }
        outFile << "    \"p50GpuMs\": " << gpuP50_ << ",\n";
        outFile << "    \"p95GpuMs\": " << gpuP95_ << ",\n";
        outFile << "    \"p99GpuMs\": " << gpuP99_ << "\n";
        outFile << "  },\n";

        // Bottleneck analysis
        BottleneckType bt = analyzeBottleneckInternal();
        outFile << "  \"bottleneckAnalysis\": {\n";
        outFile << "    \"type\": \"";
        switch (bt) {
            case BottleneckType::CpuBound:   outFile << "CpuBound"; break;
            case BottleneckType::GpuBound:   outFile << "GpuBound"; break;
            case BottleneckType::Balanced:   outFile << "Balanced"; break;
            case BottleneckType::SyncBound:  outFile << "SyncBound"; break;
            default:                         outFile << "Unknown"; break;
        }
        outFile << "\",\n";
        outFile << "    \"description\": \"" << ProfilerStats().getBottleneckDescription() << "\"\n";
        outFile << "  },\n";

        // Memory tracking
        outFile << "  \"memoryTracking\": {\n";
        outFile << "    \"peakMemoryBytes\": " << peakMemoryUsageBytes_ << ",\n";
        outFile << "    \"currentMemoryBytes\": "
                << (memoryHistory_.empty() ? 0 : memoryHistory_.back()) << ",\n";
        outFile << "    \"memoryBudgetBytes\": " << memoryBudgetBytes_ << ",\n";
        double memUtil = 0.0;
        if (memoryBudgetBytes_ > 0 && !memoryHistory_.empty()) {
            memUtil = static_cast<double>(memoryHistory_.back()) / memoryBudgetBytes_ * 100.0;
        }
        outFile << "    \"utilizationPercent\": " << memUtil << "\n";
        outFile << "  },\n";

        // Section breakdown as JSON array
        outFile << "  \"sections\": [\n";
        size_t secIdx = 0;
        for (const auto& pair : sectionTimes_) {
            const std::string& name = pair.first;
            const std::vector<double>& times = pair.second;
            if (times.empty()) continue;

            double sum = 0.0, minT = times[0], maxT = times[0];
            for (double t : times) { sum += t; minT = std::min(minT, t); maxT = std::max(maxT, t); }

            outFile << "    {\n";
            outFile << "      \"name\": \"" << name << "\",\n";
            outFile << "      \"avgMs\": " << (sum / times.size()) << ",\n";
            outFile << "      \"minMs\": " << minT << ",\n";
            outFile << "      \"maxMs\": " << maxT << ",\n";
            outFile << "      \"sampleCount\": " << times.size() << "\n";
            outFile << "    }" << ((secIdx < sectionTimes_.size() - 1) ? "," : "") << "\n";
            secIdx++;
        }
        outFile << "  ]\n";

        outFile << "}\n";
    } else {
        // ---- CSV Report Format ----
        outFile << "# FSR Performance Profiler Report\n";
        outFile << "# Generated: " << std::time(nullptr) << "\n";
        outFile << "# GPU Backend: "
                << (gpuTimingActive_
                    ? (gpuBackend_ == GpuBackendType::OpenGL ? "OpenGL"
                       : gpuBackend_ == GpuBackendType::Vulkan ? "Vulkan" : "Unknown")
                    : "CPU_Fallback") << "\n";
        outFile << "# \n";

        outFile << "[Frame Statistics]\n";
        outFile << "Metric,Value\n";
        outFile << "FrameCount," << frameCount_ << "\n";
        outFile << "AvgFrameTimeMs," << getAverageFrameTime() << "\n";
        outFile << "MinFrameTimeMs," << getMinFrameTime() << "\n";
        outFile << "MaxFrameTimeMs," << getMaxFrameTime() << "\n";
        outFile << "FPS," << getFPS() << "\n";
        outFile << "P50_FrameTimeMs," << p50_ << "\n";
        outFile << "P90_FrameTimeMs," << p90_ << "\n";
        outFile << "P95_FrameTimeMs," << p95_ << "\n";
        outFile << "P99_FrameTimeMs," << p99_ << "\n";
        outFile << "StdDeviationMs," << stdDev_ << "\n";
        outFile << "\n";

        outFile << "[GPU Statistics]\n";
        outFile << "Metric,Value\n";
        outFile << "TotalGpuTimeMs," << totalGpuTime_ << "\n";
        if (!gpuTimes_.empty()) {
            double gpuSum = 0.0;
            for (double g : gpuTimes_) gpuSum += g;
            outFile << "AvgGpuTimeMs," << (gpuSum / gpuTimes_.size()) << "\n";
        } else {
            outFile << "AvgGpuTimeMs,N/A\n";
        }
        outFile << "P50_GpuMs," << gpuP50_ << "\n";
        outFile << "P95_GpuMs," << gpuP95_ << "\n";
        outFile << "P99_GpuMs," << gpuP99_ << "\n";
        outFile << "\n";

        // Bottleneck
        BottleneckType bt = analyzeBottleneckInternal();
        outFile << "[Bottleneck Analysis]\n";
        outFile << "Type,";
        switch (bt) {
            case BottleneckType::CpuBound:   outFile << "CpuBound\n"; break;
            case BottleneckType::GpuBound:   outFile << "GpuBound\n"; break;
            case BottleneckType::Balanced:   outFile << "Balanced\n"; break;
            case BottleneckType::SyncBound:  outFile << "SyncBound\n"; break;
            default:                         outFile << "Unknown\n"; break;
        }
        outFile << "\n";

        // Memory
        outFile << "[Memory Tracking]\n";
        outFile << "Metric,Value\n";
        outFile << "PeakMemoryBytes," << peakMemoryUsageBytes_ << "\n";
        outFile << "CurrentMemoryBytes,"
                << (memoryHistory_.empty() ? 0 : memoryHistory_.back()) << "\n";
        outFile << "MemoryBudgetBytes," << memoryBudgetBytes_ << "\n";
        double memUtil = 0.0;
        if (memoryBudgetBytes_ > 0 && !memoryHistory_.empty()) {
            memUtil = static_cast<double>(memoryHistory_.back()) / memoryBudgetBytes_ * 100.0;
        }
        outFile << "UtilizationPercent," << memUtil << "\n";
        outFile << "\n";

        // Section breakdown
        outFile << "[Section Breakdown]\n";
        outFile << "SectionName,AvgMs,MinMs,MaxMs,SampleCount,IsGPUSection\n";
        for (const auto& pair : sectionTimes_) {
            const std::string& name = pair.first;
            const std::vector<double>& times = pair.second;
            if (times.empty()) continue;

            double sum = 0.0, minT = times[0], maxT = times[0];
            for (double t : times) { sum += t; minT = std::min(minT, t); maxT = std::max(maxT, t); }
            bool isGpu = (name.substr(0, 4) == "gpu:");

            outFile << "\"" << name << "\","
                    << (sum / times.size()) << ","
                    << minT << "," << maxT << ","
                    << times.size() << ","
                    << (isGpu ? 1 : 0) << "\n";
        }

        // Timeline data
        outFile << "\n[Timeline Data]\n";
        outFile << "SectionName,StartTimeMs,EndTimeMs,DurationMs,IsGpuSection,FrameIndex\n";
        for (const TimelineEntry& e : timelineEntries_) {
            outFile << "\"" << e.sectionName << "\","
                    << e.startTimeMs << ","
                    << e.endTimeMs << ","
                    << e.durationMs << ","
                    << (e.isGpuSection ? 1 : 0) << ","
                    << e.frameIndex << "\n";
        }
    }

    bool writeOk = !outFile.fail();
    outFile.close();

    if (writeOk) {
        FSR3_LOG_INFO_FMT("[Profiler] Report exported successfully to: %s (%s format)",
                          path, isJson ? "JSON" : "CSV");
    } else {
        FSR3_LOG_ERROR_FMT("[Profiler] Write error on report file: %s", path);
    }

    return writeOk;
}

// ============================================================
// Vulkan Command Buffer API Implementation (P2-1 Enhancement)
// ============================================================

#ifdef FSR_PROFILER_USE_VULKAN

bool FSRFrameProfiler::registerVulkanDevice(VkDevice device, VkPhysicalDevice physicalDevice) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!device || !physicalDevice) {
        FSR3_LOG_ERROR_FMT("[Profiler] registerVulkanDevice called with null handles");
        return false;
    }

    vkDevice_ = device;
    vkPhysicalDevice_ = physicalDevice;
    vkDeviceRegistered_ = true;

    // Query timestamp period from physical device properties
    VkPhysicalDeviceProperties props = {};
    vkGetPhysicalDeviceProperties(physicalDevice, &props);
    vkTimestampPeriod_ = static_cast<int64_t>(props.limits.timestampPeriod);

    FSR3_LOG_INFO_FMT("[Profiler] Vulkan device registered: timestampPeriod=%lld ns",
                      static_cast<long long>(vkTimestampPeriod_));

    // Create query pool for timestamps
    VkQueryPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    poolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
    poolInfo.queryCount = static_cast<uint32_t>(MAX_GPU_QUERIES);

    VkResult result = vkCreateQueryPool(device, &poolInfo, nullptr, &vkQueryPool_);
    if (result != VK_SUCCESS) {
        FSR3_LOG_ERROR_FMT("[Profiler] vkCreateQueryPool failed with VkResult=%d",
                           static_cast<int>(result));
        vkQueryPool_ = nullptr;
        return false;
    }

    // Reset query pool to initial state
    vkResetQueryPool(device, vkQueryPool_, 0, MAX_GPU_QUERIES);

    // Mark GPU timing as active
    gpuQueryInitialized_ = true;
    gpuTimingActive_ = true;
    nextFreeQueryIndex_ = 0;

    FSR3_LOG_INFO_FMT("[Profiler] Vulkan QueryPool created with %d queries",
                      MAX_GPU_QUERIES);
    return true;
}

void FSRFrameProfiler::beginGpuSectionVk(const std::string& name, VkCommandBuffer cmd) {
    if (!initialized_ || !vkDeviceRegistered_ || !vkQueryPool_) {
        FSR3_LOG_WARN_FMT("[Profiler] beginGpuSectionVk skipped: Vulkan not initialized");
        return;
    }

    if (!cmd) {
        FSR3_LOG_WARN_FMT('[Profiler] beginGpuSectionVk called with null VkCommandBuffer');
        return;
    }

    auto now = std::chrono::high_resolution_clock::now();

    GpuSectionState state;
    state.cpuStartTime = now;
    state.active = true;

    if (nextFreeQueryIndex_ + 1 < MAX_GPU_QUERIES) {
        state.queryIndex = nextFreeQueryIndex_;
        nextFreeQueryIndex_ += 2; // Reserve begin + end query slots

        // Issue pipeline-top timestamp into command buffer
        vkCmdWriteTimestamp(cmd,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            vkQueryPool_,
                            static_cast<uint32_t>(state.queryIndex));
    } else {
        state.queryIndex = SIZE_MAX;
        FSR3_LOG_WARN_FMT("[Profiler] GPU query pool exhausted for '%s' (max=%d)",
                          name.c_str(), MAX_GPU_QUERIES);
    }

    gpuSectionStates_[name] = state;
}

double FSRFrameProfiler::endGpuSectionVk(const std::string& name, VkCommandBuffer cmd) {
    if (!initialized_) return -1.0;

    auto it = gpuSectionStates_.find(name);
    if (it == gpuSectionStates_.end() || !it->second.active) {
        FSR3_LOG_WARN_FMT("[Profiler] endGpuSectionVk called without matching begin for '%s'",
                          name.c_str());
        return -1.0;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    double elapsedMs = 0.0;
    bool usedGpuQuery = false;

    GpuSectionState& state = it->second;

    if (state.queryIndex != SIZE_MAX && vkDeviceRegistered_ && vkQueryPool_ && cmd) {
        // Issue pipeline-bottom timestamp
        vkCmdWriteTimestamp(cmd,
                            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                            vkQueryPool_,
                            static_cast<uint32_t>(state.queryIndex + 1));

        // Read back both query results synchronously
        uint64_t results[2] = {0, 0};
        VkResult result = vkGetQueryPoolResults(
            vkDevice_,
            vkQueryPool_,
            static_cast<uint32_t>(state.queryIndex),
            2,
            sizeof(results),
            results,
            sizeof(uint64_t),
            VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);

        if (result == VK_SUCCESS) {
            // Calculate elapsed time in nanoseconds, then convert to milliseconds
            uint64_t elapsedTicks = results[1] - results[0];
            double elapsedNs = static_cast<double>(elapsedTicks) * vkTimestampPeriod_;
            elapsedMs = elapsedNs / 1e6;
            usedGpuQuery = true;
        } else {
            // Query result not ready or error - fall back to CPU timing
            FSR3_LOG_WARN_FMT(
                "[Profiler] vkGetQueryPoolResults failed for '%s' (VkResult=%d), using CPU fallback",
                name.c_str(), static_cast<int>(result));
            elapsedMs = getCpuFallbackTime(name);
        }
    } else {
        // No valid Vulkan query available
        elapsedMs = getCpuFallbackTime(name);
    }

    // Record through standard paths
    recordGpuTime(elapsedMs);

    // Store in section-specific timings
    std::string gpuSectionKey = "gpu:" + name;
    auto& gpuSectionTimes = sectionTimes_[gpuSectionKey];
    gpuSectionTimes.push_back(elapsedMs);
    if (gpuSectionTimes.size() > MAX_SECTION_HISTORY) {
        gpuSectionTimes.erase(gpuSectionTimes.begin());
    }

    // Create timeline entry
    double startOffsetMs = std::chrono::duration<double, std::milli>(
        state.cpuStartTime - frameStartTime_).count();
    double endOffsetMs = std::chrono::duration<double, std::milli>(
        endTime - frameStartTime_).count();

    TimelineEntry entry;
    entry.sectionName = name;
    entry.startTimeMs = startOffsetMs;
    entry.endTimeMs = endOffsetMs;
    entry.durationMs = elapsedMs;
    entry.isGpuSection = true;
    entry.frameIndex = static_cast<int>(frameCount_);
    timelineEntries_.push_back(entry);

    state.active = false;

    FSR3_LOG_DEBUG_FMT("[Profiler] GPU Section [VK] '%s': %.3f ms (%s)",
                       name.c_str(), elapsedMs,
                       usedGpuQuery ? "VK_TIMESTAMP" : "CPU fallback");

    return elapsedMs;
}

#endif // FSR_PROFILER_USE_VULKAN

// ============================================================
// Memory Tracking Implementation (P2-1 Enhancement)
// ============================================================

void FSRFrameProfiler::recordMemoryUsage(size_t currentBytes) {
    std::lock_guard<std::mutex> lock(mutex_);

    memoryHistory_.push_back(currentBytes);
    if (memoryHistory_.size() > MAX_MEMORY_SAMPLES) {
        memoryHistory_.erase(memoryHistory_.begin());
    }

    if (currentBytes > peakMemoryUsageBytes_) {
        peakMemoryUsageBytes_ = currentBytes;
    }
}

double FSRFrameProfiler::getGpuUtilization() const {
    std::lock_guard<std::mutex> lock(mutex_);

    // Need sufficient data points for meaningful estimation
    if (frameTimes_.size() < 10 || gpuTimes_.size() < 5) {
        return 0.0;
    }

    // Use sliding window approach: look at last N frames
    size_t windowSize = std::min(static_cast<size_t>(30), frameTimes_.size());
    size_t startIdx = frameTimes_.size() - windowSize;

    double totalGpuInWindow = 0.0;
    double totalFrameInWindow = 0.0;
    size_t validGpuSamples = 0;

    for (size_t i = startIdx; i < frameTimes_.size(); i++) {
        totalFrameInWindow += frameTimes_[i];
    }

    // Sum GPU times in the same window (GPU times are recorded per-frame via recordGpuTime)
    size_t gpuStartIdx = (gpuTimes_.size() >= windowSize)
        ? (gpuTimes_.size() - windowSize) : 0;
    for (size_t i = gpuStartIdx; i < gpuTimes_.size(); i++) {
        totalGpuInWindow += gpuTimes_[i];
        validGpuSamples++;
    }

    if (totalFrameInWindow <= 0.0 || validGpuSamples == 0) {
        return 0.0;
    }

    // Raw ratio of GPU time to frame time
    double avgGpuPerFrame = totalGpuInWindow / validGpuSamples;
    double avgFrameTime = totalFrameInWindow / windowSize;

    // In a pipelined renderer, GPU and CPU work overlap.
    // The utilization estimate accounts for this:
    // - If GPU time >> frame time -> GPU is fully saturated (~100%)
    // - If GPU time ~ frame time -> GPU is the bottleneck (~80-100%)
    // - If GPU time << frame time -> GPU has idle periods
    double rawRatio = avgGpuPerFrame / avgFrameTime;

    // Apply pipelining correction factor
    // Typical renderers have 1-2 frames of pipeline depth
    double utilization;
    if (rawRatio >= 1.0) {
        // GPU takes longer than frame interval -> fully saturated
        utilization = 98.0; // Cap at 98% to leave headroom
    } else if (rawRatio >= 0.7) {
        // High GPU load with some overlap
        utilization = 70.0 + (rawRatio - 0.7) * 90.0; // Maps 0.7->70%, 1.0->97%
    } else if (rawRatio >= 0.3) {
        // Moderate GPU load
        utilization = 30.0 + (rawRatio - 0.3) * 100.0; // Maps 0.3->30%, 0.7->70%
    } else {
        // Low GPU load
        utilization = rawRatio * 100.0; // Linear scaling below 30%
    }

    return std::max(0.0, std::min(100.0, utilization));
}

void FSRFrameProfiler::setMemoryBudget(size_t budgetBytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    memoryBudgetBytes_ = budgetBytes;
    FSR3_LOG_INFO_FMT("[Profiler] Memory budget set to %zu bytes (%.1f MB)",
                      budgetBytes, budgetBytes / (1024.0 * 1024.0));
}

} // namespace fsr3
