#include "fsr3_hybrid_spinlock.h"
#include "fsr3_globals.h"
#include "fsr_log.h"
#include <atomic>
#include <thread>
#include <chrono>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fsr3 {

constexpr uint32_t HYBRID_SPINLOCK_TIMEOUT_NS = 10000000ULL;
constexpr uint32_t HYBRID_SPINLOCK_SLEEP_THRESHOLD_NS = 1000000ULL;
constexpr uint32_t HYBRID_SPINLOCK_YIELD_THRESHOLD_NS = 500000ULL;
constexpr int HYBRID_SPINLOCK_MAX_SPIN_ITERATIONS = 1000;

struct HybridSpinlockContext {
    std::atomic<bool> gpuWorkPending{false};
    std::atomic<uint64_t> frameCounter{0};
    std::atomic<uint64_t> completedFrameCounter{0};
    std::atomic<uint64_t> lastGpuTimestamp{0};
    std::atomic<uint64_t> firstFrameTimestamp{0};

    std::atomic<bool> enabled{false};
    std::atomic<int> mode{static_cast<int>(HybridSpinlockMode::Adaptive)};
    std::atomic<uint32_t> spinIterations{0};
    std::atomic<uint32_t> yieldThreshold{HYBRID_SPINLOCK_YIELD_THRESHOLD_NS};
    std::atomic<uint32_t> sleepThreshold{HYBRID_SPINLOCK_SLEEP_THRESHOLD_NS};
    std::atomic<uint32_t> consecutiveTimeouts{0};

    VkDevice device = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;

    std::atomic<bool> initialized{false};
    std::mutex stateMutex;
};

static HybridSpinlockContext s_hybridSpinlock;

static uint64_t GetCurrentTimestampNS() {
    auto now = std::chrono::steady_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count();
}

bool HybridSpinlock_Init(VkDevice device, VkQueue graphicsQueue, VkCommandPool commandPool) {
    std::lock_guard<std::mutex> lock(s_hybridSpinlock.stateMutex);
    if (s_hybridSpinlock.initialized) {
        FSR_LOG_WARN("[HybridSpinlock] Already initialized");
        return true;
    }

    if (device == VK_NULL_HANDLE || graphicsQueue == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[HybridSpinlock] Invalid Vulkan handles");
        return false;
    }

    s_hybridSpinlock.device = device;
    s_hybridSpinlock.graphicsQueue = graphicsQueue;
    s_hybridSpinlock.commandPool = commandPool;
    s_hybridSpinlock.enabled = true;
    s_hybridSpinlock.mode = static_cast<int>(HybridSpinlockMode::Adaptive);

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    VkResult result = vkCreateFence(device, &fenceInfo, nullptr, &s_hybridSpinlock.fence);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("[HybridSpinlock] Failed to create fence: %d", result);
        return false;
    }

    s_hybridSpinlock.initialized = true;
    FSR_LOG_INFO("[HybridSpinlock] Initialized with hybrid spin-wait mode");
    return true;
}

void HybridSpinlock_Shutdown() {
    std::lock_guard<std::mutex> lock(s_hybridSpinlock.stateMutex);
    if (!s_hybridSpinlock.initialized) {
        return;
    }

    if (s_hybridSpinlock.fence != VK_NULL_HANDLE && s_hybridSpinlock.device != VK_NULL_HANDLE) {
        vkDestroyFence(s_hybridSpinlock.device, s_hybridSpinlock.fence, nullptr);
        s_hybridSpinlock.fence = VK_NULL_HANDLE;
    }

    s_hybridSpinlock.enabled = false;
    s_hybridSpinlock.initialized = false;

    FSR_LOG_INFO("[HybridSpinlock] Shutdown complete");
}

void HybridSpinlock_SetEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(s_hybridSpinlock.stateMutex);
    s_hybridSpinlock.enabled = enabled;
    FSR_LOG_INFO("[HybridSpinlock] %s", enabled ? "enabled" : "disabled");
}

void HybridSpinlock_SetMode(HybridSpinlockMode mode) {
    std::lock_guard<std::mutex> lock(s_hybridSpinlock.stateMutex);
    s_hybridSpinlock.mode.store(static_cast<int>(mode));
    const char* modeStr = (mode == HybridSpinlockMode::Adaptive) ? "adaptive" :
                          (mode == HybridSpinlockMode::Sleep) ? "sleep" : "spin-only";
    FSR_LOG_INFO("[HybridSpinlock] Mode set: %s", modeStr);
}

bool HybridSpinlock_IsEnabled() {
    return s_hybridSpinlock.enabled;
}

HybridSpinlockMode HybridSpinlock_GetMode() {
    return static_cast<HybridSpinlockMode>(s_hybridSpinlock.mode.load());
}

void HybridSpinlock_BeginFrame() {
    if (!s_hybridSpinlock.initialized || !s_hybridSpinlock.enabled) {
        return;
    }

    s_hybridSpinlock.gpuWorkPending.store(true);

    if (s_hybridSpinlock.fence != VK_NULL_HANDLE) {
        VkResult result = vkResetFences(s_hybridSpinlock.device, 1, &s_hybridSpinlock.fence);
        if (result != VK_SUCCESS) {
            FSR_LOG_ERROR("[HybridSpinlock] vkResetFences failed: %d", result);
        }
    }

    if (s_hybridSpinlock.firstFrameTimestamp.load() == 0) {
        s_hybridSpinlock.firstFrameTimestamp.store(GetCurrentTimestampNS());
    }
}

void HybridSpinlock_EndFrame() {
    if (!s_hybridSpinlock.initialized || !s_hybridSpinlock.enabled) {
        return;
    }

    s_hybridSpinlock.frameCounter.fetch_add(1);
}

bool HybridSpinlock_WaitForGpuCompletion() {
    if (!s_hybridSpinlock.initialized || !s_hybridSpinlock.enabled) {
        return true;
    }

    if (s_hybridSpinlock.device == VK_NULL_HANDLE || s_hybridSpinlock.fence == VK_NULL_HANDLE) {
        return false;
    }

    if (!s_hybridSpinlock.gpuWorkPending.load()) {
        return true;
    }

    uint64_t startTime = GetCurrentTimestampNS();
    uint32_t spinCount = 0;

    bool useHybrid = (s_hybridSpinlock.mode.load() == static_cast<int>(HybridSpinlockMode::Adaptive));
    bool useSleep = (s_hybridSpinlock.mode.load() == static_cast<int>(HybridSpinlockMode::Sleep));

    if (useHybrid) {
        while (spinCount < HYBRID_SPINLOCK_MAX_SPIN_ITERATIONS) {
            VkResult result = vkGetFenceStatus(s_hybridSpinlock.device, s_hybridSpinlock.fence);

            if (result == VK_SUCCESS) {
                s_hybridSpinlock.gpuWorkPending.store(false);
                s_hybridSpinlock.completedFrameCounter.fetch_add(1);
                s_hybridSpinlock.lastGpuTimestamp.store(GetCurrentTimestampNS());
                s_hybridSpinlock.spinIterations.store(spinCount);
                s_hybridSpinlock.consecutiveTimeouts.store(0);
                return true;
            }

            uint64_t elapsed = GetCurrentTimestampNS() - startTime;

            if (elapsed > HYBRID_SPINLOCK_SLEEP_THRESHOLD_NS) {
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            } else if (elapsed > HYBRID_SPINLOCK_YIELD_THRESHOLD_NS) {
                std::this_thread::yield();
            }

            spinCount++;
        }

        s_hybridSpinlock.spinIterations.store(spinCount);

        uint64_t waitTime = GetCurrentTimestampNS() - startTime;
        if (waitTime > HYBRID_SPINLOCK_SLEEP_THRESHOLD_NS) {
            VkResult result = vkWaitForFences(s_hybridSpinlock.device, 1, &s_hybridSpinlock.fence,
                                              VK_TRUE, HYBRID_SPINLOCK_TIMEOUT_NS / 1000000);
            if (result == VK_SUCCESS) {
                s_hybridSpinlock.gpuWorkPending.store(false);
                s_hybridSpinlock.completedFrameCounter.fetch_add(1);
                s_hybridSpinlock.lastGpuTimestamp.store(GetCurrentTimestampNS());
                s_hybridSpinlock.consecutiveTimeouts.store(0);
                return true;
            }
        }
    } else {
        VkResult result = vkWaitForFences(s_hybridSpinlock.device, 1, &s_hybridSpinlock.fence,
                                          VK_TRUE, HYBRID_SPINLOCK_TIMEOUT_NS / 1000000);
        if (result == VK_SUCCESS) {
            s_hybridSpinlock.gpuWorkPending.store(false);
            s_hybridSpinlock.completedFrameCounter.fetch_add(1);
            s_hybridSpinlock.lastGpuTimestamp.store(GetCurrentTimestampNS());
            s_hybridSpinlock.consecutiveTimeouts.store(0);
            return true;
        }
    }

    uint32_t timeouts = s_hybridSpinlock.consecutiveTimeouts.fetch_add(1) + 1;
    FSR_LOG_WARN("[HybridSpinlock] GPU wait timeout after %u iterations (consecutive: %u)", spinCount, timeouts);

    if (timeouts >= 3) {
        s_hybridSpinlock.mode = static_cast<int>(HybridSpinlockMode::SpinOnly);
        FSR_LOG_ERROR("[HybridSpinlock] %u consecutive timeouts, switching to Sync mode", timeouts);
    }

    return false;
}

void HybridSpinlock_SetThresholds(uint32_t yieldThresholdNs, uint32_t sleepThresholdNs) {
    std::lock_guard<std::mutex> lock(s_hybridSpinlock.stateMutex);
    s_hybridSpinlock.yieldThreshold = yieldThresholdNs;
    s_hybridSpinlock.sleepThreshold = sleepThresholdNs;
    FSR_LOG_INFO("[HybridSpinlock] Thresholds set - yield: %uns, sleep: %uns",
                 yieldThresholdNs, sleepThresholdNs);
}

uint64_t HybridSpinlock_GetCompletedFrameCount() {
    return s_hybridSpinlock.completedFrameCounter.load();
}

uint64_t HybridSpinlock_GetPendingFrameCount() {
    return s_hybridSpinlock.frameCounter.load() - s_hybridSpinlock.completedFrameCounter.load();
}

float HybridSpinlock_GetAverageLatencyMs() {
    uint64_t completed = s_hybridSpinlock.completedFrameCounter.load();
    if (completed == 0) {
        return 0.0f;
    }

    uint64_t lastTs = s_hybridSpinlock.lastGpuTimestamp.load();
    uint64_t firstTs = s_hybridSpinlock.firstFrameTimestamp.load();
    if (lastTs <= firstTs) {
        return 0.0f;
    }

    uint64_t totalElapsedNs = lastTs - firstTs;
    double avgNs = static_cast<double>(totalElapsedNs) / static_cast<double>(completed);
    return static_cast<float>(avgNs / 1000000.0);
}

bool HybridSpinlock_SubmitWithSync(VkCommandBuffer commandBuffer, bool waitForCompletion) {
    if (!s_hybridSpinlock.initialized) {
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        return false;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFence fenceToUse = (s_hybridSpinlock.fence != VK_NULL_HANDLE && waitForCompletion)
                         ? s_hybridSpinlock.fence
                         : VK_NULL_HANDLE;

    VkResult result = vkQueueSubmit(s_hybridSpinlock.graphicsQueue, 1, &submitInfo, fenceToUse);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("[HybridSpinlock] Queue submit failed: %d", result);
        return false;
    }

    if (waitForCompletion) {
        return HybridSpinlock_WaitForGpuCompletion();
    }

    return true;
}

uint32_t HybridSpinlock_GetSpinIterationCount() {
    return s_hybridSpinlock.spinIterations;
}

void HybridSpinlock_ResetStats() {
    s_hybridSpinlock.completedFrameCounter.store(0);
    s_hybridSpinlock.frameCounter.store(0);
    s_hybridSpinlock.spinIterations = 0;
    FSR_LOG_INFO("[HybridSpinlock] Stats reset");
}

}
