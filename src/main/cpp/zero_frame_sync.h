#pragma once

#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif

#include <vulkan/vulkan.h>
#include <vector>
#include <deque>
#include <string>
#include <mutex>
#include <atomic>
#include <functional>
#include <chrono>

#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#endif

namespace glvk {

// Forward declarations for Vulkan device access
extern VkQueue fsr3_get_vk_graphics_queue(void);
extern VkQueue fsr3_get_vk_compute_queue(void);
extern uint32_t fsr3_get_vk_graphics_queue_family_index(void);
extern bool fsr3_is_vulkan_initialized(void);

// Sync mode enum
enum class SyncMode {
    BINARY_SEMAPHORE,
    TIMELINE_SEMAPHORE,
    FENCE,
    ADAPTIVE
};

static const uint32_t MAX_FRAME_COUNT = 8;

// ZeroFrameSyncConfig structure
struct ZeroFrameSyncConfig {
    SyncMode syncMode = SyncMode::TIMELINE_SEMAPHORE;
    uint32_t frameCount = 3;
    bool useExternalSemaphore = false;
    bool enableTripleBuffering = true;
    bool enableFramePacing = true;
    uint64_t targetFrameTimeNs = 16666666; // 60 FPS
    uint32_t maxFrameLatency = 2;
    double inputLagCompensationMs = 0.0;
};

// FrameSyncData structure
struct FrameSyncData {
    VkSemaphore renderComplete = VK_NULL_HANDLE;
    VkSemaphore presentComplete = VK_NULL_HANDLE;
    VkSemaphore vkStart = VK_NULL_HANDLE;
    VkFence frameFence = VK_NULL_HANDLE;
    uint64_t timelineValue = 0;
    bool inFlight = false;
    bool inUse = false;
    uint32_t frameIndex = 0;
    uint64_t frameStartTime = 0;
    uint64_t frameEndTime = 0;
};

// TripleBuffer structure
struct TripleBuffer {
    VkImage images[3] = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkImageView imageViews[3] = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkDeviceMemory memories[3] = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE};
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    bool initialized = false;
    uint32_t currentReadIndex = 0;
    uint32_t currentWriteIndex = 0;
    VkExtent2D cachedExtent = {0, 0};
    uint32_t cachedMemTypeIndex = UINT32_MAX;
    VkDeviceSize cachedAllocSize = 0;
    uint32_t readyCount = 0;
};

// ZeroFrameSyncManager class
class ZeroFrameSyncManager {
public:
    ZeroFrameSyncManager();
    ~ZeroFrameSyncManager();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, const ZeroFrameSyncConfig& config);
    void cleanup();
    bool isInitialized() const { return initialized_; }

    uint32_t beginFrame();
    void endFrame(VkQueue graphicsQueue, VkQueue computeQueue);

    VkSemaphore getGLCompleteSemaphore() const;
    VkSemaphore getVKStartSemaphore() const;
    VkSemaphore getRenderCompleteSemaphore(uint32_t frameIndex) const;
    VkSemaphore getPresentCompleteSemaphore(uint32_t frameIndex) const;
    VkSemaphore getVkStartSemaphore(uint32_t frameIndex) const;
    VkFence getFrameFence(uint32_t frameIndex) const;

    void waitForFrame(uint32_t frameIndex, uint64_t timeout = 1000000000ULL);
    void waitForAllFrames(uint64_t timeout = 1000000000ULL);

    void submitGraphics(VkCommandBuffer cmd, VkSemaphore waitSemaphore, VkPipelineStageFlags waitStage);
    void submitCompute(VkCommandBuffer cmd, VkSemaphore waitSemaphore);
    void present(VkQueue presentQueue, VkSwapchainKHR swapchain, uint32_t imageIndex);

    void updateFrameTiming();

    // Triple buffer management
    bool createTripleBuffer(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage);
    void destroyTripleBuffer();
    void advanceReadBuffer();
    void advanceWriteBuffer();

    // Triple buffer access
    VkImage getCurrentReadImage() const;
    VkImage getCurrentWriteImage() const;
    VkImageView getCurrentReadImageView() const;
    VkImageView getCurrentWriteImageView() const;

    // Visualization controls
    void setReactiveMaskVisualizationEnabled(bool enabled);
    bool isReactiveMaskVisualizationEnabled() const;
    void setDepthVisualizationEnabled(bool enabled);
    bool isDepthVisualizationEnabled() const;
    void setPerformanceOverlayEnabled(bool enabled);
    bool isPerformanceOverlayEnabled() const;
    void setMotionVectorVisualizationEnabled(bool enabled);
    bool isMotionVectorVisualizationEnabled() const;

    // Scene complexity
    float getMotionMagnitudeScore() const;
    void updateComplexityCache(float motion, float depth, float ui);

    // Debug callback
    using DebugCallback = std::function<void(const char*)>;
    void setDebugCallback(DebugCallback callback);

    // Debug and stats
    void logDebug(const char* message);
    void logError(const char* message);

    // Getters
    uint32_t getCurrentFrame() const { return currentFrame_; }
    uint32_t getFrameCount() const { return static_cast<uint32_t>(frameSyncData_.size()); }
    bool supportsTimeline() const { return supportsTimeline_; }
    bool supportsExternal() const { return supportsExternal_; }

private:
    bool createFrameSyncObjects();
    void destroyFrameSyncObjects();
    bool createTimelineSemaphore(VkSemaphore& semaphore, uint64_t initialValue);
    void destroyTimelineSemaphore(VkSemaphore semaphore);
    bool signalTimelineSemaphore(VkSemaphore semaphore, uint64_t value);
    bool waitTimelineSemaphore(VkSemaphore semaphore, uint64_t value, uint64_t timeout);
    uint64_t getTimelineSemaphoreValue(VkSemaphore semaphore);
    bool createGLInteropSemaphores();

    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    ZeroFrameSyncConfig config_;
    std::vector<FrameSyncData> frameSyncData_;
    TripleBuffer tripleBuffer_;

    bool initialized_ = false;
    uint32_t currentFrame_ = 0;
    bool supportsTimeline_ = false;
    bool supportsExternal_ = false;

    VkSemaphore glCompleteSemaphore_ = VK_NULL_HANDLE;
    VkSemaphore vkStartSemaphore_ = VK_NULL_HANDLE;

#ifdef _WIN32
    HANDLE glSemaphoreHandle_ = nullptr;
    HANDLE vkSemaphoreHandle_ = nullptr;
#endif

    std::atomic<bool> deviceLost_{false};

    mutable std::mutex syncMutex_;

    // Frame timing
    uint64_t lastFrameTime_ = 0;
    uint64_t frameTimeDelta_ = 0;
    uint64_t averageFrameTime_ = 0;
    uint64_t minFrameTime_ = UINT64_MAX;
    uint64_t maxFrameTime_ = 0;
    uint32_t frameTimeSampleCount_ = 0;
    double frameTimeMs_ = 0.0;
    double averageFrameTimeMs_ = 0.0;

    // Stats
    uint64_t totalFrames_ = 0;
    uint64_t totalFrameTime_ = 0;
    uint64_t totalWaitTime_ = 0;

    // Visualization controls
    mutable std::mutex visControlMutex_;
    std::atomic<bool> reactiveMaskVisEnabled_{false};
    std::atomic<bool> depthVisEnabled_{false};
    std::atomic<bool> performanceOverlayEnabled_{false};
    std::atomic<bool> perfOverlayEnabled_{false};
    std::atomic<bool> motionVisEnabled_{false};
    DebugCallback debugCallback_;
    float cachedMotionMagnitudeScore_ = 0.0f;
    float cachedDepthVariationScore_ = 0.0f;
    float cachedUIComplexityScore_ = 0.0f;
};

// Global accessor for ZeroFrameSyncManager
ZeroFrameSyncManager* getZeroFrameSyncManager();

// PresentTimingHelper class
class PresentTimingHelper {
public:
    PresentTimingHelper();
    ~PresentTimingHelper();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, VkSwapchainKHR swapchain);
    void cleanup();
    void logDebug(const char* message);
    void logError(const char* message);
    bool isExtensionAvailable() const { return extensionAvailable_; }
    uint64_t getRefreshCycleDurationNs() const { return static_cast<uint64_t>(refreshTiming_.refreshCycleDuration); }

    struct RefreshTiming {
        bool isValid = false;
        double refreshDurationMs = 0.0;
        double refreshRate = 0.0;
        double refreshRateHz = 60.0;
        double refreshDuration = 0.0;
        double refreshDurationMultiplier = 1.0;
        double refreshCycleDuration = 0.0;
    };

    struct PresentationTiming {
        uint32_t presentID = 0;
        uint64_t desiredPresentTime = 0;
        uint64_t actualPresentTime = 0;
        uint64_t earliestPresentTime = 0;
        uint64_t presentMargin = 0;
        VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
    };

    struct PredictedPresentationTime {
        uint64_t predictedTime = 0;
        uint64_t minTime = 0;
        uint64_t maxTime = 0;
        uint64_t earliestPresentTime = 0;
        uint64_t latestPresentTime = 0;
        double confidence = 0.0;
        uint32_t refreshCyclesAhead = 0;
        uint32_t refreshCyclesUntilPresent = 0;
        uint64_t targetPresentTime = 0;
    };

private:
    bool checkExtensionSupport(VkPhysicalDevice physicalDevice) const;
    bool loadExtensionFunctions();
    bool queryRefreshCycleDuration();
    bool queryPastPresentationTiming();
    void updateStatistics();
    PredictedPresentationTime predictNextPresentationTime(uint32_t framesAhead = 1);
    void setTargetPresentTime(uint32_t presentID, uint64_t targetTimeNs);
    void setDesiredPresentTime(VkPresentTimeGOOGLE* presentTimeInfo);
    void onPresent(uint32_t presentID);
    void updatePresentationTiming();
    void adjustFrameQueueDepth();
    double calculatePresentationLatencyMs() const;
    double calculateFramePacingJitterMs() const;
    double calculateInputLagMs() const;

    std::mutex timingMutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    bool extensionAvailable_ = false;
    bool enabled_ = false;
    RefreshTiming refreshTiming_;
    std::vector<PresentationTiming> presentationHistory_;
    static const uint32_t PRESENTATION_HISTORY_SIZE = 60;
    static const uint32_t MAX_PRESENTATION_HISTORY = 120;
    static const uint64_t QUERY_INTERVAL_NS = 1000000000ULL; // 1 second
    uint32_t currentPresentID_ = 0;
    double lastPresentTimeMs_ = 0.0;
    double averagePresentIntervalMs_ = 0.0;
    double jitterMs_ = 0.0;
    uint64_t lastPresentTimeNs_ = 0;
    uint64_t presentCount_ = 0;
    double refreshRateHz_ = 60.0;
    uint64_t lastQueryTimeNs_ = 0;
    uint64_t queryIntervalNs_ = 1000000000ULL; // 1 second
    bool needsUpdate_ = false;

    // Extension function pointers
    PFN_vkGetRefreshCycleDurationGOOGLE vkGetRefreshCycleDurationGOOGLE_ = nullptr;
    PFN_vkGetPastPresentationTimingGOOGLE vkGetPastPresentationTimingGOOGLE_ = nullptr;

    // Configuration
    struct Config {
        bool enablePredictiveScheduling = false;
        bool enableAdaptiveFramePacing = false;
        bool enableLowLatencyMode = false;
        uint32_t maxFrameLatency = 2;
        double targetFrameTimeMs = 16.667;
        double inputLagCompensationMs = 0.0;
    };
    Config config_;
    double averagePresentationLatencyMs_ = 0.0;
    double averageJitterMs_ = 0.0;
    double averageInputLagMs_ = 0.0;
    std::function<void(const char*)> debugCallback_;
};

// LatencyOptimizer class
class LatencyOptimizer {
public:
    LatencyOptimizer();
    ~LatencyOptimizer() = default;

    void initialize(VkDevice device);
    void beginInputSampling();
    void endInputSampling();
    void beginRender();
    void endRender();
    void beginPresent();
    void endPresent();
    void optimize();
    void resetStatistics();

private:
    std::mutex latencyMutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    int64_t inputStartTime_ = 0;
    int64_t inputEndTime_ = 0;
    int64_t renderStartTime_ = 0;
    int64_t renderEndTime_ = 0;
    int64_t presentStartTime_ = 0;
    int64_t presentEndTime_ = 0;
    double averageLatencyMs_ = 0.0;
    std::atomic<double> minLatencyMs_{1000.0};
    std::atomic<double> maxLatencyMs_{0.0};
    uint32_t sampleCount_ = 0;
    std::atomic<double> inputLatencyMs_{0.0};
    std::atomic<double> renderLatencyMs_{0.0};
    std::atomic<double> presentLatencyMs_{0.0};
    std::atomic<double> totalLatencyMs_{0.0};
    std::atomic<uint32_t> predictionFrames_{0};
    double predictedLatencyMs_ = 0.0;
    double optimizationFactor_ = 1.0;
};

// FramePacingController class
class FramePacingController {
public:
    FramePacingController();
    ~FramePacingController() = default;

    void initialize(uint32_t targetFPS, bool enableVSync);
    bool shouldPresent();
    void onPresent();
    void setTargetFPS(uint32_t fps);
    void setVSyncEnabled(bool enabled);
    double getTimeToNextFrameMs() const;
    double getAverageFPS() const;
    double getCurrentFPS() const;

private:
    static const uint32_t FRAME_TIME_HISTORY = 60;

    mutable std::mutex pacingMutex_;
    std::vector<double> frameTimes_;
    std::atomic<uint32_t> targetFPS_{60};
    std::atomic<bool> vSyncEnabled_{false};
    std::atomic<double> frameIntervalMs_{16.667};
    std::atomic<bool> motionVisEnabled_{false};
    std::atomic<bool> reactiveMaskVisEnabled_{false};
    std::atomic<bool> depthVisEnabled_{false};
    std::atomic<bool> perfOverlayEnabled_{false};

    uint64_t lastPresentTime_ = 0;
    double lastFrameTimeMs_ = 0.0;
    uint64_t nextPresentTime_ = 0;
};

// FrameQueueConfig structure
struct FrameQueueConfig {
    bool enableDynamicAdjustment = true;
    bool enableLowLatencyMode = false;
    uint32_t currentQueueDepth = 2;
    uint32_t minQueueDepth = 1;
    uint32_t maxQueueDepth = 4;
    double targetFrameTimeMs = 16.667;
    double latencyThresholdMs = 20.0;
    double highLatencyThresholdMs = 30.0;
    double lowLatencyThresholdMs = 10.0;
};

// FrameQueueManager class
class FrameQueueManager {
public:
    FrameQueueManager();
    ~FrameQueueManager() = default;

    void initialize(const FrameQueueConfig& config);
    uint32_t getOptimalQueueDepth(double frameTimeMs, double targetFrameTimeMs);
    void updateQueueDepth(double currentLatencyMs);
    void setLowLatencyMode(bool enabled);
    void onFrameStart();
    void onFrameEnd();
    void adjustQueueDepthInternal(int32_t delta);
    void updateEfficiency(double frameTimeMs, double targetFrameTimeMs);
    void resetStatistics();

private:
    static const uint32_t FRAME_HISTORY_SIZE = 60;
    static const uint32_t LATENCY_HISTORY_SIZE = 30;

    std::mutex queueMutex_;
    FrameQueueConfig config_;
    std::vector<double> frameTimeHistory_;
    std::vector<double> latencyHistory_;
    uint32_t droppedFrames_ = 0;
    uint32_t totalFrames_ = 0;
    double queueEfficiency_ = 1.0;
    uint32_t consecutiveHighLatencyFrames_ = 0;
    uint32_t consecutiveLowLatencyFrames_ = 0;
    uint64_t frameStartTime_ = 0;
    uint64_t frameEndTime_ = 0;
    bool lowLatencyMode_ = false;
};

// InputLatencyOptimizer class
class InputLatencyOptimizer {
public:
    InputLatencyOptimizer();
    ~InputLatencyOptimizer() = default;

    void initialize(VkDevice device);
    void beginFrameBoundarySampling();
    void endFrameBoundarySampling();
    void sampleInputAtOptimalTime();
    bool shouldSampleInputNow(double timeToNextPresentMs);
    double getCurrentInputLagMs() const;
    double getOptimalSamplingTimeMs() const;
    void update();
    void resetStatistics();
    void recordInputSample();
    double calculateOptimalSamplingOffset() const;

private:
    static const uint32_t INPUT_LAG_HISTORY_SIZE = 30;

    std::mutex inputMutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    std::vector<double> inputLagHistory_;
    double averageInputLagMs_ = 0.0;
    double currentInputLagMs_ = 0.0;
    double optimalSamplingTimeMs_ = 0.0;
    uint64_t frameBoundaryStartTime_ = 0;
    uint64_t frameBoundaryEndTime_ = 0;
    uint64_t lastInputTime_ = 0;
    uint32_t sampleCount_ = 0;
    uint64_t inputSampleTime_ = 0;
    PresentTimingHelper* presentTimingHelper_ = nullptr;
    bool unbufferedRendering_ = false;
    ZeroFrameSyncConfig config_;
};

// FSRInferenceProfiler class
class FSRInferenceProfiler {
public:
    FSRInferenceProfiler();
    ~FSRInferenceProfiler();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, uint32_t frameCount);
    void cleanup();
    void beginInferenceProfiling(VkCommandBuffer cmd, uint32_t frameIndex);
    void endInferenceProfiling(VkCommandBuffer cmd, uint32_t frameIndex);
    void recordInferenceTime(uint64_t durationNs);
    void updateStatistics();
    uint64_t getInferenceTime(uint32_t frameIndex);
    bool isInferenceStable() const;
    uint64_t calculatePercentile(const std::deque<uint64_t>& data, float percentile) const;
    float calculateVarianceCoefficient() const;
    void logError(const char* message);

private:
    static const uint32_t INFERENCE_HISTORY_SIZE = 30;

    std::mutex profilerMutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkQueryPool timestampQueryPool_ = VK_NULL_HANDLE;
    std::vector<uint64_t> inferenceHistory_;
    uint64_t lastInferenceNs_ = 0;
    uint64_t averageInferenceNs_ = 0;
    uint64_t minInferenceNs_ = UINT64_MAX;
    uint64_t maxInferenceNs_ = 0;
    uint32_t queryCount_ = 0;
    uint64_t p95InferenceNs_ = 0;
    double varianceCoefficient_ = 0.0;
    std::function<void(const char*)> debugCallback_;
};

// AdaptivePresentScheduler class
struct AdaptiveSafetyMargin {
    uint64_t safetyMarginNs = 1000000;
    uint64_t minMarginNs = 500000;
    uint64_t maxMarginNs = 5000000;
    uint64_t baseMarginNs = 1000000;
    uint64_t totalMarginNs = 0;
    uint64_t fsrInferenceMarginNs = 0;
    uint64_t jitterMarginNs = 0;
    float jitterMultiplier = 1.5f;
    float inferenceMultiplier = 1.2f;
    float renderMultiplier = 1.1f;
};

class AdaptivePresentScheduler {
public:
    AdaptivePresentScheduler();
    ~AdaptivePresentScheduler();

    void initialize(const AdaptiveSafetyMargin& config);
    void setRefreshCycle(uint64_t refreshCycleNs);
    void setTargetRefreshRate(float refreshRateHz);
    void updateFSRInferenceTime(uint64_t inferenceTimeNs);
    void updateRenderTime(uint64_t renderTimeNs);
    void updateJitter(uint64_t jitterNs);
    uint64_t calculateSubmitDeadline(uint64_t nextVBlankNs);
    bool shouldSubmitNow(uint64_t currentTimeNs, uint64_t nextVBlankNs);
    uint64_t calculateDynamicSafetyMargin();
    void updateMargin();
    uint64_t estimateRenderTime();
    uint64_t estimateFSRInferenceTime();

private:
    std::mutex schedulerMutex_;
    AdaptiveSafetyMargin marginConfig_;
    uint64_t refreshCycleNs_ = 0;
    float targetRefreshRateHz_ = 60.0f;
    std::deque<uint64_t> fsrInferenceHistory_;
    std::deque<uint64_t> renderTimeHistory_;
    std::deque<uint64_t> jitterHistory_;
    uint64_t currentMarginNs_ = 0;
    static const uint32_t HISTORY_SIZE = 30;
};

// FSRVersionManager class
enum class FSRHardwareTier {
    FALLBACK = 0,
    GENERIC_COMPUTE = 1,
    RDNA3_SIMULATED = 2,
    RDNA4_NATIVE = 3
};

enum class FSRVersion {
    FSR_1_0 = 1,
    FSR_2_0 = 2,
    FSR_3_0 = 3,
    FSR_3_1 = 31,
    FSR_4_0 = 40
};

enum class FSRQualityMode {
    Performance = 0,
    Balanced = 1,
    Quality = 2,
    UltraQuality = 3,
    Native = 4
};

struct FSRConfig {
    FSRVersion version = FSRVersion::FSR_3_1;
    FSRQualityMode quality = FSRQualityMode::Quality;
    float sharpness = 0.8f;
    uint32_t renderWidth = 1920;
    uint32_t renderHeight = 1080;
    uint32_t displayWidth = 1920;
    uint32_t displayHeight = 1080;
    float varianceThreshold = 0.15f;
    float inferenceTimeThresholdMs = 5.0f;
    float maxInferenceTimeMs = 10.0f;
    bool enableAutoFallback = true;
    float targetRefreshRate = 60.0f;
};

class FSRVersionManager {
public:
    FSRVersionManager();
    ~FSRVersionManager();

    void initialize(VkPhysicalDevice physicalDevice);
    FSRHardwareTier detectHardwareTier(VkPhysicalDevice physicalDevice);
    void updateActiveConfig();
    void configure(const FSRConfig& config);
    bool shouldFallbackToFSR31() const;
    void performAutoFallback();
    float calculateTimeScale(float actualFrameTimeMs);

private:
    mutable std::mutex versionMutex_;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    FSRHardwareTier hardwareTier_ = FSRHardwareTier::FALLBACK;
    FSRConfig requestedConfig_;
    FSRConfig activeConfig_;
    std::deque<uint64_t> inferenceHistory_;
    static const uint32_t INFERENCE_HISTORY_SIZE = 60;
};

// LateLatchManager class
struct LateLatchData {
    float viewMatrix[16];
    float projectionMatrix[16];
    uint64_t inputTimestamp;
    uint32_t frameId = 0;
    uint32_t dataReady = 0;
};

class LateLatchManager {
public:
    LateLatchManager();
    ~LateLatchManager();

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice);
    void cleanup();
    bool createBuffer();
    void destroyBuffer();
    void updateAtLastMoment(const float* viewMatrix, const float* projMatrix);
    void logDebug(const char* message);
    void logError(const char* message);

private:
    std::mutex latchMutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkBuffer latchBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory latchMemory_ = VK_NULL_HANDLE;
    void* mappedMemory_ = nullptr;
    LateLatchData latchData_ = {};
    bool initialized_ = false;
    std::function<void(const char*)> debugCallback_;
};

// ExclusiveFullscreenManager class
class ExclusiveFullscreenManager {
public:
    ExclusiveFullscreenManager();
    ~ExclusiveFullscreenManager();

    bool enableExclusiveFullscreen(HWND hwnd);
    void disableExclusiveFullscreen();
    bool isDWMActive(HWND hwnd);
    void logDebug(const char* message);
    void logError(const char* message);

private:
    std::mutex fullscreenMutex_;
    bool isExclusive_ = false;
    bool dwmActive_ = false;
    HWND hwnd_ = nullptr;
    LONG_PTR originalStyle_ = 0;
    RECT originalRect_ = {};
    DEVMODE originalDisplayMode_ = {};
    std::function<void(const char*)> debugCallback_;
};

// FSRInferenceCompensator class
class FSRInferenceCompensator {
public:
    FSRInferenceCompensator();
    ~FSRInferenceCompensator() = default;

    void initialize();
    void recordInference(uint64_t durationNs);
    void updatePrediction();
    bool isInferenceStable() const;
    double getCompensationFactor() const;
    double calculateJitter() const;
    double calculateJitterInternal() const;
    uint64_t getCompensatedWaitTime(uint64_t targetWaitNs) const;

private:
    mutable std::mutex compensatorMutex_;
    std::deque<uint64_t> inferenceHistory_;
    uint64_t averageInferenceNs_ = 0;
    uint64_t maxInferenceNs_ = 0;
    uint64_t minInferenceNs_ = UINT64_MAX;
    uint64_t predictedInferenceNs_ = 0;
    double compensationFactor_ = 1.0;
    double jitter_ = 0.0;
    static const uint32_t HISTORY_SIZE = 30;
};

// ScanlineSynchronizer class
#ifdef _WIN32
// D3DKMT structures for hardware scanline detection
typedef LONG NTSTATUS;
typedef struct _D3DKMT_OPENADAPTERFROMHDC {
    HDC hDc;
    HANDLE hAdapter;
    LUID AdapterLuid;
    UINT VidPnSourceId;
} D3DKMT_OPENADAPTERFROMHDC;
typedef struct _D3DKMT_CLOSEADAPTER {
    HANDLE hAdapter;
} D3DKMT_CLOSEADAPTER;
typedef struct _D3DKMT_GETSCANLINE {
    HANDLE hAdapter;
    UINT VidPnSourceId;
    BOOLEAN InVerticalBlank;
    UINT ScanLine;
} D3DKMT_GETSCANLINE;

typedef NTSTATUS (WINAPI *D3DKMTOpenAdapterFromHdcFunc)(D3DKMT_OPENADAPTERFROMHDC*);
typedef NTSTATUS (WINAPI *D3DKMTCloseAdapterFunc)(const D3DKMT_CLOSEADAPTER*);
typedef NTSTATUS (WINAPI *D3DKMTGetScanLineFunc)(D3DKMT_GETSCANLINE*);
#endif

class ScanlineSynchronizer {
public:
    ScanlineSynchronizer();
    ~ScanlineSynchronizer() = default;

    void initialize(uint32_t totalScanlines, double refreshRateHz);
    uint32_t getCurrentScanline();
    bool waitForScanline(uint32_t targetScanline, uint32_t tolerance = 5);
    uint32_t calculateSafeScanline(double marginMs = 2.0);
    double getScanlineTime() const;
    void logDebug(const char* message);
    void logError(const char* message);

private:
#ifdef _WIN32
    void detectHardwareScanlineSupport();
    bool tryInitializeD3DKMT(const char* deviceName);
    uint32_t getHardwareScanline();
#endif

    std::mutex syncMutex_;
    std::atomic<uint32_t> totalScanlines_{1080};
    std::atomic<double> refreshRateHz_{60.0};
    bool hardwareScanlineSupported_ = false;
    bool enabled_ = false;
    std::function<void(const char*)> debugCallback_;
#ifdef _WIN32
    void* d3dkmtHandle_ = nullptr;
    void* adapterHandle_ = nullptr;
    HMONITOR hMonitor_ = nullptr;
    D3DKMTOpenAdapterFromHdcFunc d3dkmtOpenAdapterFromHdc_ = nullptr;
    D3DKMTCloseAdapterFunc d3dkmtCloseAdapter_ = nullptr;
    D3DKMTGetScanLineFunc d3dkmtGetScanLine_ = nullptr;
    uint32_t vidPnSourceId_ = 0;
#endif
};

} // namespace glvk
