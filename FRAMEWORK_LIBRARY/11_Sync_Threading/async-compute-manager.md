# 异步计算管理器

## 概述

`fsr3_async_compute_manager.cpp` 实现了异步计算任务管理，支持多线程任务提交、Fence 池、优先级调度和 Timeline 信号量。

**源码位置**: `src/main/cpp/fsr3_async_compute_manager.cpp`

---

## 命名空间

```cpp
namespace FSR3 {
```

---

## 核心常量

```cpp
constexpr uint32_t FENCE_POOL_SIZE_MULTIPLIER = 2;
constexpr float STATS_SMOOTHING_FACTOR = 0.1f;
constexpr uint64_t FENCE_TIMEOUT_NS = 10000000000ULL;  // 10秒
constexpr uint32_t DEFAULT_MAX_CONCURRENT_TASKS = 4;
```

---

## 初始化

```cpp
bool AsyncComputeManager::Initialize(uint32_t computeQueueFamilyIndex) {
    vkGetDeviceQueue(device_, computeQueueFamilyIndex, 0, &computeQueue_);

    // 创建命令池
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = computeQueueFamilyIndex;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_);

    // 创建 Fence 池
    for (uint32_t i = 0; i < maxConcurrentTasks_ * FENCE_POOL_SIZE_MULTIPLIER; i++) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        VkFence fence;
        vkCreateFence(device_, &fenceInfo, nullptr, &fence);
        fencePool_.availableFences.push_back(fence);
    }

    // 启动工作线程
    uint32_t threadCount = std::min(maxConcurrentTasks_, std::thread::hardware_concurrency());
    for (uint32_t i = 0; i < threadCount; i++) {
        workerThreads_.emplace_back(&AsyncComputeManager::WorkerThread, this);
    }

    return true;
}
```

---

## 任务提交

```cpp
std::future<void> AsyncComputeManager::SubmitTask(
    ComputeTaskType type,
    TaskPriority priority,
    std::function<void(VkCommandBuffer)> recordCommands,
    std::chrono::milliseconds timeout = std::chrono::milliseconds(0)) {

    ComputeTask task;
    task.taskId = nextTaskId_++;
    task.type = type;
    task.priority = priority;
    task.recordCommands = std::move(recordCommands);
    task.submitTime = std::chrono::steady_clock::now();

    if (timeout.count() > 0) {
        task.deadline = task.submitTime + timeout;
    }

    std::future<void> future = task.completionPromise->get_future();

    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        pendingTasks_.push(std::move(task));
        stats_.totalTasksSubmitted++;
    }

    taskAvailable_.notify_one();
    return future;
}
```

---

## 批量任务提交

```cpp
std::vector<std::future<void>> AsyncComputeManager::SubmitTasks(
    const std::vector<std::tuple<ComputeTaskType, TaskPriority,
        std::function<void(VkCommandBuffer)>>>& tasks) {

    std::vector<std::future<void>> futures;
    futures.reserve(tasks.size());

    {
        std::lock_guard<std::mutex> lock(queueMutex_);

        for (const auto& [type, priority, recordCommands] : tasks) {
            ComputeTask task;
            task.taskId = nextTaskId_++;
            task.type = type;
            task.priority = priority;
            task.recordCommands = recordCommands;
            task.submitTime = std::chrono::steady_clock::now();
            task.deadline = std::chrono::steady_clock::time_point::max();

            futures.push_back(task.completionPromise->get_future());
            pendingTasks_.push(std::move(task));
        }

        stats_.totalTasksSubmitted += tasks.size();
    }

    taskAvailable_.notify_all();
    return futures;
}
```

---

## 任务取消

```cpp
void AsyncComputeManager::CancelTasks(ComputeTaskType type) {
    std::lock_guard<std::mutex> lock(queueMutex_);

    std::vector<ComputeTask> remainingTasks;

    while (!pendingTasks_.empty()) {
        ComputeTask task = pendingTasks_.top();
        pendingTasks_.pop();

        if (task.type == type) {
            if (task.completionPromise) {
                task.completionPromise->set_exception(
                    std::make_exception_ptr(std::runtime_error("Task cancelled"))
                );
            }
            stats_.totalTasksCancelled++;
        } else {
            remainingTasks.push_back(std::move(task));
        }
    }

    for (auto& task : remainingTasks) {
        pendingTasks_.push(std::move(task));
    }
}
```

---

## 工作线程

```cpp
void AsyncComputeManager::WorkerThread() {
    while (isRunning_) {
        std::unique_ptr<ComputeTask> task;

        {
            std::unique_lock<std::mutex> lock(queueMutex_);

            taskAvailable_.wait(lock, [this]() {
                return !isRunning_ || !pendingTasks_.empty();
            });

            if (!isRunning_) break;

            if (executingTasks_.size() >= maxConcurrentTasks_) {
                lock.unlock();
                std::this_thread::yield();
                continue;
            }

            task = std::make_unique<ComputeTask>(pendingTasks_.top());
            pendingTasks_.pop();
            executingTasks_.push_back(std::make_unique<ComputeTask>(*task));
        }

        try {
            auto startTime = std::chrono::steady_clock::now();
            ExecuteTask(task.get());
            auto endTime = std::chrono::steady_clock::now();

            float executionTimeMs = std::chrono::duration<float, std::milli>(endTime - startTime).count();

            if (task->completionPromise) {
                task->completionPromise->set_value();
            }

            UpdateStats(*completedTasks_.back(), executionTimeMs);
            taskCompleted_.notify_all();

        } catch (const std::exception& e) {
            LOG_ERROR("Task %llu execution failed: %s", task->taskId, e.what());
            stats_.totalTasksCancelled++;
        }
    }
}
```

---

## 任务执行

```cpp
void AsyncComputeManager::ExecuteTask(ComputeTask* task) {
    if (!asyncComputeEnabled_) {
        if (task->recordCommands) {
            task->recordCommands(VK_NULL_HANDLE);
        }
        return;
    }

    VkCommandBuffer cmdBuffer;
    VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, &cmdBuffer);

    VkFence fence = fencePool_.Acquire(device_);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkBeginCommandBuffer(cmdBuffer, &beginInfo);

    if (task->recordCommands) {
        task->recordCommands(cmdBuffer);
    }

    vkEndCommandBuffer(cmdBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    vkQueueSubmit(computeQueue_, 1, &submitInfo, fence);

    vkWaitForFences(device_, 1, &fence, VK_TRUE, FENCE_TIMEOUT_NS);

    vkResetFences(device_, 1, &fence);
    fencePool_.Release(device_, fence);
    vkFreeCommandBuffers(device_, commandPool_, 1, &cmdBuffer);
}
```

---

## Fence 池

```cpp
VkFence AsyncComputeManager::FencePool::Acquire(VkDevice device) {
    std::lock_guard<std::mutex> lock(mutex);

    if (availableFences.empty()) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        VkFence fence;
        if (vkCreateFence(device, &fenceInfo, nullptr, &fence) == VK_SUCCESS) {
            availableFences.push_back(fence);
        }
    }

    if (availableFences.empty()) {
        return VK_NULL_HANDLE;
    }

    VkFence fence = availableFences.back();
    availableFences.pop_back();
    inUseFences.push_back(fence);

    return fence;
}

void AsyncComputeManager::FencePool::Release(VkDevice device, VkFence fence) {
    std::lock_guard<std::mutex> lock(mutex);

    auto it = std::find(inUseFences.begin(), inUseFences.end(), fence);
    if (it != inUseFences.end()) {
        inUseFences.erase(it);
    }

    availableFences.push_back(fence);
}
```

---

## Timeline 信号量管理

```cpp
TimelineSemaphoreManager::TimelineSemaphoreManager(VkDevice device)
    : device_(device) {
}

bool TimelineSemaphoreManager::Initialize() {
    vkGetSemaphoreCounterValue_ = (PFN_vkGetSemaphoreCounterValueKHR)
        vkGetDeviceProcAddr(device_, "vkGetSemaphoreCounterValueKHR");
    vkSignalSemaphore_ = (PFN_vkSignalSemaphoreKHR)
        vkGetDeviceProcAddr(device_, "vkSignalSemaphoreKHR");
    vkWaitSemaphores_ = (PFN_vkWaitSemaphoresKHR)
        vkGetDeviceProcAddr(device_, "vkWaitSemaphoresKHR");

    VkSemaphoreTypeCreateInfo timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    timelineInfo.initialValue = 0;

    VkSemaphoreCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    createInfo.pNext = &timelineInfo;

    vkCreateSemaphore(device_, &createInfo, nullptr, &semaphore_);

    return true;
}

void TimelineSemaphoreManager::Signal(uint64_t value) {
    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = semaphore_;
    signalInfo.value = value;

    vkSignalSemaphore_(device_, &signalInfo);
    currentValue_ = value;
}

void TimelineSemaphoreManager::Wait(uint64_t value, uint64_t timeoutNs) {
    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &semaphore_;
    waitInfo.pValues = &value;

    vkWaitSemaphores_(device_, &waitInfo, timeoutNs);
}
```

---

## 管线预编译

```cpp
void ComputePipelinePrecompiler::PrecompileAllAsync() {
    for (auto& [name, info] : pipelines_) {
        if (info->isCompiled) continue;

        info->compilationFuture = std::async(std::launch::async, [this, &info]() {
            VkShaderModuleCreateInfo shaderInfo = {};
            shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
            shaderInfo.codeSize = info->spirvCode.size() * sizeof(uint32_t);
            shaderInfo.pCode = info->spirvCode.data();

            VkShaderModule shaderModule;
            vkCreateShaderModule(device_, &shaderInfo, nullptr, &shaderModule);

            VkComputePipelineCreateInfo pipelineInfo = {};
            pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            pipelineInfo.stage.module = shaderModule;
            pipelineInfo.layout = info->layout;

            VkPipeline pipeline;
            vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline);

            vkDestroyShaderModule(device_, shaderModule, nullptr);
            info->pipeline = pipeline;
            info->isCompiled = true;
        });
    }
}
```

---

## 统计信息

```cpp
struct ComputeQueueStats {
    uint64_t totalTasksSubmitted = 0;
    uint64_t totalTasksCompleted = 0;
    uint64_t totalTasksCancelled = 0;
    float averageExecutionTimeMs = 0.0f;
    float averageWaitTimeMs = 0.0f;
};
```

---

## 相关文档

- [异步帧同步器](async-frame-sync.md)
- [自旋锁](spinlock.md)
- [Timeline 信号量](async-frame-sync.md)
