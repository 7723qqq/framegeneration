#pragma once

#include <vulkan/vulkan.h>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <functional>
#include <future>
#include <atomic>
#include <chrono>

namespace FSR3 {

enum class ComputeTaskType {
    MOTION_VECTOR_GENERATION,
    REACTIVE_MASK_COMPUTATION,
    UPSCALING,
    FRAME_GENERATION,
    POST_PROCESSING,
    CUSTOM
};

enum class TaskPriority {
    CRITICAL = 0,
    HIGH = 1,
    NORMAL = 2,
    LOW = 3,
    BACKGROUND = 4
};

struct ComputeTask {
    uint64_t taskId;
    ComputeTaskType type;
    TaskPriority priority;
    std::function<void(VkCommandBuffer)> recordCommands;
    std::shared_ptr<std::promise<void>> completionPromise;
    std::chrono::steady_clock::time_point submitTime;
    std::chrono::steady_clock::time_point deadline;
    bool isCompleted = false;
    bool isCancelled = false;
    ComputeTask() : taskId(0), type(ComputeTaskType::CUSTOM), priority(TaskPriority::NORMAL) {
        completionPromise = std::make_shared<std::promise<void>>();
    }

    bool operator>(const ComputeTask& other) const {
        if (priority != other.priority) {
            return priority > other.priority;
        }
        return submitTime > other.submitTime;
    }
};

struct ComputeQueueStats {
    uint32_t pendingTasks;
    uint32_t executingTasks;
    uint32_t completedTasks;
    float averageExecutionTimeMs;
    float averageWaitTimeMs;
    uint64_t totalTasksSubmitted;
    uint64_t totalTasksCompleted;
    uint64_t totalTasksCancelled;
};

class AsyncComputeManager {
public:
    AsyncComputeManager(VkDevice device, VkPhysicalDevice physicalDevice);
    ~AsyncComputeManager();

    bool Initialize(uint32_t computeQueueFamilyIndex);

    void Shutdown();

    std::future<void> SubmitTask(
        ComputeTaskType type,
        TaskPriority priority,
        std::function<void(VkCommandBuffer)> recordCommands,
        std::chrono::milliseconds timeout = std::chrono::milliseconds(0)
    );

    std::vector<std::future<void>> SubmitTasks(
        const std::vector<std::tuple<ComputeTaskType, TaskPriority, 
            std::function<void(VkCommandBuffer)>>>& tasks
    );

    void CancelTasks(ComputeTaskType type);

    void CancelAllPendingTasks();

    void WaitForAllTasks();

    void WaitForTasks(ComputeTaskType type);

    void Update();

    ComputeQueueStats GetStats() const;

    void SetMaxConcurrentTasks(uint32_t maxTasks);

    void SetAsyncComputeEnabled(bool enabled);
    bool IsAsyncComputeEnabled() const;

private:
    VkDevice device_;
    VkQueue computeQueue_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;

    std::priority_queue<ComputeTask, std::vector<ComputeTask>, std::greater<ComputeTask>> pendingTasks_;
    std::vector<std::unique_ptr<ComputeTask>> executingTasks_;
    std::vector<std::unique_ptr<ComputeTask>> completedTasks_;

    mutable std::mutex queueMutex_;
    std::condition_variable taskAvailable_;
    std::condition_variable taskCompleted_;

    std::vector<std::thread> workerThreads_;
    std::atomic<bool> isRunning_{false};

    std::atomic<uint32_t> maxConcurrentTasks_{4};
    std::atomic<bool> asyncComputeEnabled_{true};

    mutable std::mutex statsMutex_;
    ComputeQueueStats stats_ = {};

    std::atomic<uint64_t> nextTaskId_{1};

    struct FencePool {
        std::vector<VkFence> availableFences;
        std::vector<VkFence> inUseFences;
        std::mutex mutex;
        VkFence Acquire(VkDevice device);
        void Release(VkDevice device, VkFence fence);
        void Cleanup(VkDevice device);
    };
    FencePool fencePool_;

    void WorkerThread();

    void ExecuteTask(ComputeTask* task);

    void CleanupCompletedTasks();

    void UpdateStats(const ComputeTask& task, float executionTimeMs);
};

class ComputePipelinePrecompiler {
public:
    ComputePipelinePrecompiler(VkDevice device);
    ~ComputePipelinePrecompiler();

    void RegisterPipeline(const std::string& name, 
                          const std::vector<uint32_t>& spirvCode,
                          VkPipelineLayout layout);

    void PrecompileAllAsync();

    void WaitForPrecompilation();

    VkPipeline GetPipeline(const std::string& name) const;

    bool IsPipelineReady(const std::string& name) const;

private:
    VkDevice device_;
    struct PipelineInfo {
        std::string name;
        std::vector<uint32_t> spirvCode;
        VkPipelineLayout layout;
        VkPipeline pipeline = VK_NULL_HANDLE;
        bool isCompiled = false;
        std::future<void> compilationFuture;
    };
    std::unordered_map<std::string, std::unique_ptr<PipelineInfo>> pipelines_;
    mutable std::mutex mutex_;
};

class TimelineSemaphoreManager {
public:
    TimelineSemaphoreManager(VkDevice device);
    ~TimelineSemaphoreManager();

    bool Initialize();

    uint64_t GetCurrentValue() const;

    void Signal(uint64_t value);

    void Wait(uint64_t value, uint64_t timeoutNs = UINT64_MAX);

    VkSemaphore GetSemaphore() const { return semaphore_; }

private:
    VkDevice device_;
    VkSemaphore semaphore_ = VK_NULL_HANDLE;
    std::atomic<uint64_t> currentValue_{0};
    std::mutex semaphoreMutex_;
    PFN_vkGetSemaphoreCounterValueKHR vkGetSemaphoreCounterValue_ = nullptr;
    PFN_vkSignalSemaphoreKHR vkSignalSemaphore_ = nullptr;
    PFN_vkWaitSemaphoresKHR vkWaitSemaphores_ = nullptr;
};

}
