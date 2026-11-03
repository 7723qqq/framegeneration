#ifdef _WIN32
#ifndef NOMINMAX

#endif
#endif

#include "fsr3_async_compute_manager.h"
#include "fsr3_logging.h"
#include <algorithm>
#include <stdexcept>

namespace FSR3 {

constexpr uint32_t FENCE_POOL_SIZE_MULTIPLIER = 2;
constexpr float STATS_SMOOTHING_FACTOR = 0.1f;
constexpr uint64_t FENCE_TIMEOUT_NS = 10000000000ULL;
constexpr uint32_t DEFAULT_MAX_CONCURRENT_TASKS = 4;

AsyncComputeManager::AsyncComputeManager(VkDevice device, VkPhysicalDevice physicalDevice)
    : device_(device) {
    (void)physicalDevice;  // reserved for future use
}

AsyncComputeManager::~AsyncComputeManager() {
    Shutdown();
}

bool AsyncComputeManager::Initialize(uint32_t computeQueueFamilyIndex) {
    vkGetDeviceQueue(device_, computeQueueFamilyIndex, 0, &computeQueue_);

    if (computeQueue_ == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to get compute queue from family index %u", computeQueueFamilyIndex);
        return false;
    }

    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = computeQueueFamilyIndex;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    VkResult result = vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to create command pool: %d", result);
        return false;
    }

    for (uint32_t i = 0; i < maxConcurrentTasks_.load() * FENCE_POOL_SIZE_MULTIPLIER; i++) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        VkFence fence;
        result = vkCreateFence(device_, &fenceInfo, nullptr, &fence);
        if (result != VK_SUCCESS) {
            LOG_ERROR("Failed to create fence %u: %d", i, result);
            fencePool_.Cleanup(device_);
            vkDestroyCommandPool(device_, commandPool_, nullptr);
            commandPool_ = VK_NULL_HANDLE;
            return false;
        }
        fencePool_.availableFences.push_back(fence);
    }

    isRunning_ = true;
    uint32_t threadCount = (std::min)(maxConcurrentTasks_.load(),
                                    std::thread::hardware_concurrency());

    for (uint32_t i = 0; i < threadCount; i++) {
        workerThreads_.emplace_back(&AsyncComputeManager::WorkerThread, this);
    }

    LOG_INFO("AsyncComputeManager initialized with %u worker threads", threadCount);
    return true;
}

void AsyncComputeManager::Shutdown() {
    isRunning_ = false;
    taskAvailable_.notify_all();

    for (auto& thread : workerThreads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    workerThreads_.clear();

    fencePool_.Cleanup(device_);

    if (commandPool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, commandPool_, nullptr);
        commandPool_ = VK_NULL_HANDLE;
    }

    LOG_INFO("AsyncComputeManager shutdown complete");
}

std::future<void> AsyncComputeManager::SubmitTask(
    ComputeTaskType type,
    TaskPriority priority,
    std::function<void(VkCommandBuffer)> recordCommands,
    std::chrono::milliseconds timeout) {

    ComputeTask task;
    task.taskId = nextTaskId_++;
    task.type = type;
    task.priority = priority;
    task.recordCommands = std::move(recordCommands);
    task.submitTime = std::chrono::steady_clock::now();

    if (timeout.count() > 0) {
        task.deadline = task.submitTime + timeout;
    } else {
        task.deadline = std::chrono::steady_clock::time_point::max();
    }

    std::future<void> future = task.completionPromise->get_future();

    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        pendingTasks_.push(std::move(task));

        std::lock_guard<std::mutex> statsLock(statsMutex_);
        stats_.totalTasksSubmitted++;
    }

    taskAvailable_.notify_one();
    return future;
}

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

        std::lock_guard<std::mutex> statsLock(statsMutex_);
        stats_.totalTasksSubmitted += tasks.size();
    }

    taskAvailable_.notify_all();
    return futures;
}

void AsyncComputeManager::CancelTasks(ComputeTaskType type) {
    std::lock_guard<std::mutex> lock(queueMutex_);

    std::vector<ComputeTask> remainingTasks;

    while (!pendingTasks_.empty()) {
        ComputeTask task = pendingTasks_.top();
        pendingTasks_.pop();

        if (task.type == type) {
            if (task.completionPromise) {
                try {
                    task.completionPromise->set_exception(
                        std::make_exception_ptr(std::runtime_error("Task cancelled"))
                    );
                } catch (const std::future_error&) {
                }
            }

            std::lock_guard<std::mutex> statsLock(statsMutex_);
            stats_.totalTasksCancelled++;
        } else {
            remainingTasks.push_back(std::move(task));
        }
    }

    for (auto& task : remainingTasks) {
        pendingTasks_.push(std::move(task));
    }
}

void AsyncComputeManager::CancelAllPendingTasks() {
    std::lock_guard<std::mutex> lock(queueMutex_);

    while (!pendingTasks_.empty()) {
        ComputeTask task = pendingTasks_.top();
        pendingTasks_.pop();

        if (task.completionPromise) {
            try {
                task.completionPromise->set_exception(
                    std::make_exception_ptr(std::runtime_error("Task cancelled"))
                );
            } catch (const std::future_error&) {
            }
        }

        std::lock_guard<std::mutex> statsLock(statsMutex_);
        stats_.totalTasksCancelled++;
    }
}

void AsyncComputeManager::WaitForAllTasks() {
    std::unique_lock<std::mutex> lock(queueMutex_);

    taskCompleted_.wait(lock, [this]() {
        return pendingTasks_.empty() && executingTasks_.empty();
    });
}

void AsyncComputeManager::WaitForTasks(ComputeTaskType type) {
    std::unique_lock<std::mutex> lock(queueMutex_);

    taskCompleted_.wait(lock, [this, type]() {
        bool hasPending = false;
        auto tempQueue = pendingTasks_;
        while (!tempQueue.empty()) {
            if (tempQueue.top().type == type) {
                hasPending = true;
                break;
            }
            tempQueue.pop();
        }

        bool hasExecuting = std::any_of(executingTasks_.begin(), executingTasks_.end(),
            [type](const auto& task) { return task->type == type; });

        return !hasPending && !hasExecuting;
    });
}

void AsyncComputeManager::Update() {
    CleanupCompletedTasks();
}

ComputeQueueStats AsyncComputeManager::GetStats() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    return stats_;
}

void AsyncComputeManager::SetMaxConcurrentTasks(uint32_t maxTasks) {
    maxConcurrentTasks_ = maxTasks;
}

void AsyncComputeManager::SetAsyncComputeEnabled(bool enabled) {
    asyncComputeEnabled_ = enabled;
}

bool AsyncComputeManager::IsAsyncComputeEnabled() const {
    return asyncComputeEnabled_;
}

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

            if (pendingTasks_.empty()) {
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
            task->isCompleted = true;

            {
                std::lock_guard<std::mutex> lock(queueMutex_);

                executingTasks_.erase(
                    std::remove_if(executingTasks_.begin(), executingTasks_.end(),
                        [&task](const auto& t) { return t->taskId == task->taskId; }),
                    executingTasks_.end()
                );

                completedTasks_.push_back(std::move(task));
            }

            UpdateStats(*completedTasks_.back(), executionTimeMs);
            taskCompleted_.notify_all();

        } catch (const std::exception& e) {
            LOG_ERROR("Task %llu execution failed: %s", task->taskId, e.what());

            if (task->completionPromise) {
                try {
                    task->completionPromise->set_exception(std::current_exception());
                } catch (const std::future_error&) {
                }
            }

            {
                std::lock_guard<std::mutex> lock(queueMutex_);
                executingTasks_.erase(
                    std::remove_if(executingTasks_.begin(), executingTasks_.end(),
                        [&task](const auto& t) { return t->taskId == task->taskId; }),
                    executingTasks_.end()
                );

                std::lock_guard<std::mutex> statsLock(statsMutex_);
                stats_.totalTasksCancelled++;
            }

            taskCompleted_.notify_all();

        } catch (...) {
            LOG_ERROR("Task %llu execution failed with unknown exception", task->taskId);

            if (task->completionPromise) {
                try {
                    task->completionPromise->set_exception(
                        std::make_exception_ptr(std::runtime_error("Unknown exception"))
                    );
                } catch (const std::future_error&) {
                }
            }

            {
                std::lock_guard<std::mutex> lock(queueMutex_);
                executingTasks_.erase(
                    std::remove_if(executingTasks_.begin(), executingTasks_.end(),
                        [&task](const auto& t) { return t->taskId == task->taskId; }),
                    executingTasks_.end()
                );

                std::lock_guard<std::mutex> statsLock(statsMutex_);
                stats_.totalTasksCancelled++;
            }

            taskCompleted_.notify_all();
        }
    }
}

void AsyncComputeManager::ExecuteTask(ComputeTask* task) {
    if (!task) {
        LOG_ERROR("Null task pointer");
        return;
    }

    if (!asyncComputeEnabled_) {
        return;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer;
    VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to allocate command buffer for task %llu: %d", task->taskId, result);
        return;
    }

    VkFence fence = fencePool_.Acquire(device_);
    if (fence == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to acquire fence for task %llu", task->taskId);
        vkFreeCommandBuffers(device_, commandPool_, 1, &cmdBuffer);
        return;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to begin command buffer for task %llu: %d", task->taskId, result);
        fencePool_.Release(device_, fence);
        vkFreeCommandBuffers(device_, commandPool_, 1, &cmdBuffer);
        return;
    }

    if (task->recordCommands) {
        task->recordCommands(cmdBuffer);
    }

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to end command buffer for task %llu: %d", task->taskId, result);
        fencePool_.Release(device_, fence);
        vkFreeCommandBuffers(device_, commandPool_, 1, &cmdBuffer);
        return;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    result = vkQueueSubmit(computeQueue_, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to submit compute task %llu: %d", task->taskId, result);
        fencePool_.Release(device_, fence);
        vkFreeCommandBuffers(device_, commandPool_, 1, &cmdBuffer);
        return;
    }

    result = vkWaitForFences(device_, 1, &fence, VK_TRUE, FENCE_TIMEOUT_NS);
    if (result == VK_TIMEOUT) {
        LOG_ERROR("Timeout waiting for compute task %llu to complete (%.1fs)", 
                 task->taskId, FENCE_TIMEOUT_NS / 1000000000.0);
    } else if (result != VK_SUCCESS) {
        LOG_ERROR("Error waiting for compute task %llu: %d", task->taskId, result);
    }

    result = vkResetFences(device_, 1, &fence);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to reset fence for task %llu: %d", task->taskId, result);
    }

    fencePool_.Release(device_, fence);
    vkFreeCommandBuffers(device_, commandPool_, 1, &cmdBuffer);
}

void AsyncComputeManager::CleanupCompletedTasks() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    completedTasks_.clear();
}

void AsyncComputeManager::UpdateStats(const ComputeTask& task, float executionTimeMs) {
    std::lock_guard<std::mutex> lock(statsMutex_);

    auto now = std::chrono::steady_clock::now();
    float waitTimeMs = std::chrono::duration<float, std::milli>(now - task.submitTime).count();
    waitTimeMs -= executionTimeMs;

    stats_.averageExecutionTimeMs = STATS_SMOOTHING_FACTOR * executionTimeMs + 
                                     (1.0f - STATS_SMOOTHING_FACTOR) * stats_.averageExecutionTimeMs;
    stats_.averageWaitTimeMs = STATS_SMOOTHING_FACTOR * waitTimeMs + 
                               (1.0f - STATS_SMOOTHING_FACTOR) * stats_.averageWaitTimeMs;

    stats_.totalTasksCompleted++;
}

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

void AsyncComputeManager::FencePool::Cleanup(VkDevice device) {
    std::lock_guard<std::mutex> lock(mutex);

    for (auto fence : availableFences) {
        vkDestroyFence(device, fence, nullptr);
    }
    for (auto fence : inUseFences) {
        vkDestroyFence(device, fence, nullptr);
    }

    availableFences.clear();
    inUseFences.clear();
}

ComputePipelinePrecompiler::ComputePipelinePrecompiler(VkDevice device)
    : device_(device) {
}

ComputePipelinePrecompiler::~ComputePipelinePrecompiler() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& [name, info] : pipelines_) {
        if (info->pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device_, info->pipeline, nullptr);
        }
    }
}

void ComputePipelinePrecompiler::RegisterPipeline(
    const std::string& name,
    const std::vector<uint32_t>& spirvCode,
    VkPipelineLayout layout) {

    std::lock_guard<std::mutex> lock(mutex_);

    auto info = std::make_unique<PipelineInfo>();
    info->name = name;
    info->spirvCode = spirvCode;
    info->layout = layout;
    info->isCompiled = false;

    pipelines_[name] = std::move(info);
}

void ComputePipelinePrecompiler::PrecompileAllAsync() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& [name, info] : pipelines_) {
        if (info->isCompiled) continue;

        info->compilationFuture = std::async(std::launch::async,
            [this, name = info->name, spirvCode = info->spirvCode,
             layout = info->layout, pipelinePtr = &info->pipeline,
             compiledPtr = &info->isCompiled]() mutable {
            VkShaderModuleCreateInfo shaderInfo = {};
            shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
            shaderInfo.codeSize = spirvCode.size() * sizeof(uint32_t);
            shaderInfo.pCode = spirvCode.data();

            VkShaderModule shaderModule;
            if (vkCreateShaderModule(device_, &shaderInfo, nullptr, &shaderModule) != VK_SUCCESS) {
                LOG_ERROR("Failed to create shader module for pipeline %s", name.c_str());
                return;
            }

            VkComputePipelineCreateInfo pipelineInfo = {};
            pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            pipelineInfo.stage.module = shaderModule;
            pipelineInfo.stage.pName = "main";
            pipelineInfo.layout = layout;

            VkPipeline pipeline;
            if (vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) != VK_SUCCESS) {
                LOG_ERROR("Failed to create compute pipeline %s", name.c_str());
                vkDestroyShaderModule(device_, shaderModule, nullptr);
                return;
            }

            vkDestroyShaderModule(device_, shaderModule, nullptr);

            *pipelinePtr = pipeline;
            *compiledPtr = true;

            LOG_INFO("Precompiled pipeline: %s", name.c_str());
        });
    }
}

void ComputePipelinePrecompiler::WaitForPrecompilation() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& [name, info] : pipelines_) {
        if (info->compilationFuture.valid()) {
            info->compilationFuture.wait();
        }
    }
}

VkPipeline ComputePipelinePrecompiler::GetPipeline(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = pipelines_.find(name);
    if (it != pipelines_.end() && it->second->isCompiled) {
        return it->second->pipeline;
    }

    return VK_NULL_HANDLE;
}

bool ComputePipelinePrecompiler::IsPipelineReady(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = pipelines_.find(name);
    if (it != pipelines_.end()) {
        return it->second->isCompiled;
    }

    return false;
}

TimelineSemaphoreManager::TimelineSemaphoreManager(VkDevice device)
    : device_(device) {
}

TimelineSemaphoreManager::~TimelineSemaphoreManager() {
    if (semaphore_ != VK_NULL_HANDLE) {
        vkDestroySemaphore(device_, semaphore_, nullptr);
    }
}

bool TimelineSemaphoreManager::Initialize() {
    vkGetSemaphoreCounterValue_ = (PFN_vkGetSemaphoreCounterValueKHR)
        vkGetDeviceProcAddr(device_, "vkGetSemaphoreCounterValueKHR");
    vkSignalSemaphore_ = (PFN_vkSignalSemaphoreKHR)
        vkGetDeviceProcAddr(device_, "vkSignalSemaphoreKHR");
    vkWaitSemaphores_ = (PFN_vkWaitSemaphoresKHR)
        vkGetDeviceProcAddr(device_, "vkWaitSemaphoresKHR");

    if (!vkGetSemaphoreCounterValue_ || !vkSignalSemaphore_ || !vkWaitSemaphores_) {
        LOG_ERROR("Timeline semaphore functions not available");
        return false;
    }

    VkSemaphoreTypeCreateInfo timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    timelineInfo.initialValue = 0;

    VkSemaphoreCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    createInfo.pNext = &timelineInfo;

    if (vkCreateSemaphore(device_, &createInfo, nullptr, &semaphore_) != VK_SUCCESS) {
        LOG_ERROR("Failed to create timeline semaphore");
        return false;
    }

    return true;
}

uint64_t TimelineSemaphoreManager::GetCurrentValue() const {
    uint64_t value = 0;
    if (vkGetSemaphoreCounterValue_) {
        VkResult result = vkGetSemaphoreCounterValue_(device_, semaphore_, &value);
        if (result != VK_SUCCESS) {
            LOG_ERROR("vkGetSemaphoreCounterValue failed: %d", result);
            return 0;
        }
    }
    return value;
}

void TimelineSemaphoreManager::Signal(uint64_t value) {
    if (!vkSignalSemaphore_) return;

    std::lock_guard<std::mutex> lock(semaphoreMutex_);
    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = semaphore_;
    signalInfo.value = value;

    VkResult result = vkSignalSemaphore_(device_, &signalInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkSignalSemaphore failed: %d", result);
        return;
    }
    currentValue_ = value;
}

void TimelineSemaphoreManager::Wait(uint64_t value, uint64_t timeoutNs) {
    if (!vkWaitSemaphores_) return;

    std::lock_guard<std::mutex> lock(semaphoreMutex_);
    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &semaphore_;
    waitInfo.pValues = &value;

    VkResult result = vkWaitSemaphores_(device_, &waitInfo, timeoutNs);
    if (result != VK_SUCCESS && result != VK_TIMEOUT) {
        LOG_ERROR("vkWaitSemaphores failed: %d", result);
    }
}

}
