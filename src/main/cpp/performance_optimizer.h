#pragma once

#include <vulkan/vulkan.h>
#include <chrono>
#include <string>
#include <map>
#include <vector>
#include <mutex>
#include <atomic>
#include <memory>
#include <functional>
#include <thread>
#include <queue>
#include <condition_variable>
#include <algorithm>
#include <stdexcept>
#include <cstring>
#include <cstdlib>
#if defined(__SSE__) || defined(_M_IX86) || defined(_M_X64)
#include <xmmintrin.h>
#define FG_HAS_SSE 1
#else
#define FG_HAS_SSE 0
#endif

namespace framegen {
namespace performance {

struct ProfileData {
    std::string name;
    double cpuTimeMs = 0.0;
    double gpuTimeMs = 0.0;
    uint64_t callCount = 0;
    double totalTimeMs = 0.0;
    double minTimeMs = std::numeric_limits<double>::max();
    double maxTimeMs = 0.0;
    double averageTimeMs() const {
        return callCount > 0 ? totalTimeMs / callCount : 0.0;
    }
};

class PerformanceProfiler {
public:
    class ScopedTimer {
    public:
        ScopedTimer(const std::string& name, PerformanceProfiler* profiler)
            : name_(name), profiler_(profiler) {
            start_ = std::chrono::high_resolution_clock::now();
        }
        ~ScopedTimer() {
            auto end = std::chrono::high_resolution_clock::now();
            double ms = std::chrono::duration<double, std::milli>(end - start_).count();
            profiler_->record(name_, ms);
        }
    private:
        std::string name_;
        std::chrono::high_resolution_clock::time_point start_;
        PerformanceProfiler* profiler_;
    };
    static PerformanceProfiler& Instance() {
        static PerformanceProfiler instance;
        return instance;
    }
    ScopedTimer profile(const std::string& name) {
        return ScopedTimer(name, this);
    }
    void record(const std::string& name, double timeMs) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& data = profiles_[name];
        data.name = name;
        data.cpuTimeMs = timeMs;
        data.callCount++;
        data.totalTimeMs += timeMs;
        data.minTimeMs = std::min(data.minTimeMs, timeMs);
        data.maxTimeMs = std::max(data.maxTimeMs, timeMs);
    }
    void printReport() {
        std::lock_guard<std::mutex> lock(mutex_);
        printf("\n=== Performance Profile Report ===\n\n");
        printf("%-30s %10s %10s %10s %10s %10s\n", 
               "Function", "Avg(ms)", "Min(ms)", "Max(ms)", "Calls", "Total(ms)");
        printf("%-30s %10s %10s %10s %10s %10s\n",
               "--------", "-------", "-------", "-------", "-----", "---------");
        double grandTotal = 0.0;
        for (const auto& [name, data] : profiles_) {
            grandTotal += data.totalTimeMs;
        }
        std::vector<std::pair<std::string, ProfileData>> sorted(
            profiles_.begin(), profiles_.end());
        std::sort(sorted.begin(), sorted.end(),
            [](const auto& a, const auto& b) {
                return a.second.totalTimeMs > b.second.totalTimeMs;
            });
        for (const auto& [name, data] : sorted) {
            printf("%-30s %10.3f %10.3f %10.3f %10llu %10.3f\n",
                   name.c_str(), data.averageTimeMs(), data.minTimeMs, data.maxTimeMs,
                   data.callCount, data.totalTimeMs);
        }
        printf("\nGrand Total: %.3f ms\n", grandTotal);
    }
    void reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        profiles_.clear();
    }
    const ProfileData* getData(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = profiles_.find(name);
        return it != profiles_.end() ? &it->second : nullptr;
    }
private:
    PerformanceProfiler() = default;
    mutable std::mutex mutex_;
    std::map<std::string, ProfileData> profiles_;
};

// MSVC's __LINE__ is an int literal; ## token-pasting with a literal
// produces the literal "__LINE__" instead of the numeric line number, so
// the timer variable name collides on adjacent lines. The double-indirection
// CONCAT/CONCAT_INNER forces re-expansion of __LINE__ before pasting.
#define CONCAT_INNER(a, b) a##b
#define CONCAT(a, b) CONCAT_INNER(a, b)

#define PROFILE_SCOPE(name) \
    auto CONCAT(_timer_, __LINE__) = ::framegen::performance::PerformanceProfiler::Instance().profile(name)

#define PROFILE_FUNCTION() PROFILE_SCOPE(__FUNCTION__)

class GPUProfiler {
public:
    static GPUProfiler& Instance() {
        static GPUProfiler instance;
        return instance;
    }
    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice) {
        device_ = device;
        vkGetPhysicalDeviceProperties(physicalDevice, &props_);

        VkPhysicalDeviceFeatures features;
        vkGetPhysicalDeviceFeatures(physicalDevice, &features);
        if (!features.pipelineStatisticsQuery) {

            printf("[GPUProfiler] Pipeline statistics queries not supported\n");
        }
        VkQueryPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        poolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
        poolInfo.queryCount = 256;
        VkResult result = vkCreateQueryPool(device, &poolInfo, nullptr, &queryPool_);
        if (result != VK_SUCCESS) {
            printf("[GPUProfiler Error] Failed to create query pool: %d\n", result);
            return false;
        }
        initialized_ = true;
        return true;
    }
    void shutdown() {
        if (queryPool_ != VK_NULL_HANDLE) {
            vkDestroyQueryPool(device_, queryPool_, nullptr);
            queryPool_ = VK_NULL_HANDLE;
        }
        initialized_ = false;
    }
    void beginSection(VkCommandBuffer cmd, const std::string& name) {
        if (!initialized_) return;
        uint32_t queryIndex = static_cast<uint32_t>(activeQueries_.size() * 2);
        if (queryIndex >= 254) return;
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 
                           queryPool_, queryIndex);
        QueryRange range;
        range.startQuery = queryIndex;
        range.name = name;
        activeQueries_.push_back(range);
    }
    void endSection(VkCommandBuffer cmd) {
        if (!initialized_ || activeQueries_.empty()) return;
        uint32_t queryIndex = activeQueries_.back().startQuery + 1;
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                           queryPool_, queryIndex);
        activeQueries_.back().endQuery = queryIndex;
    }
    void resolveQueries() {
        if (!initialized_) return;
        for (const auto& query : activeQueries_) {
            uint64_t timestamps[2];
            VkResult result = vkGetQueryPoolResults(
                device_, queryPool_, query.startQuery, 2,
                sizeof(timestamps), timestamps,
                sizeof(uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT
            );
            if (result == VK_SUCCESS) {
                uint64_t delta = timestamps[1] - timestamps[0];
                double ms = (delta * props_.limits.timestampPeriod) / 1000000.0;
                timingData_[query.name] = ms;
            }
        }
        activeQueries_.clear();
    }
    double getTiming(const std::string& name) const {
        auto it = timingData_.find(name);
        return it != timingData_.end() ? it->second : 0.0;
    }
private:
    GPUProfiler() = default;
    struct QueryRange {
        uint32_t startQuery;
        uint32_t endQuery;
        std::string name;
    };
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueryPool queryPool_ = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties props_ = {};
    bool initialized_ = false;
    std::vector<QueryRange> activeQueries_;
    std::map<std::string, double> timingData_;
};

template<typename T, size_t BlockSize = 4096>
class MemoryPool {
public:
    MemoryPool() {
        objectSize_ = (sizeof(T) + alignof(T) - 1) & ~(alignof(T) - 1);
        allocateBlock();
    }
    ~MemoryPool() {
        for (auto* block : blocks_) {
            ::free(block);
        }
    }
    T* allocate() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (currentBlock_->used + objectSize_ > BlockSize) {
            if (!freeList_.empty()) {
                currentBlock_ = freeList_.back();
                freeList_.pop_back();
                currentBlock_->used = 0;
            } else {
                allocateBlock();
            }
        }
        T* obj = reinterpret_cast<T*>(currentBlock_->data + currentBlock_->used);
        currentBlock_->used += objectSize_;
        return new(obj) T();
    }
    void deallocate(T* obj) {
        obj->~T();
    }
    void reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto* block : blocks_) {
            block->used = 0;
            freeList_.push_back(block);
        }
        if (!blocks_.empty()) {
            currentBlock_ = blocks_.back();
            freeList_.pop_back();
        }
    }
    size_t getBlockCount() const { return blocks_.size(); }
    size_t getObjectSize() const { return objectSize_; }
private:
    struct Block {
        alignas(alignof(T)) char data[BlockSize];
        size_t used;
    };
    void allocateBlock() {
        Block* block = static_cast<Block*>(::malloc(sizeof(Block)));
        if (!block) {
            throw std::bad_alloc();
        }
        block->used = 0;
        blocks_.push_back(block);
        currentBlock_ = block;
    }
    std::vector<Block*> blocks_;
    std::vector<Block*> freeList_;
    Block* currentBlock_ = nullptr;
    size_t objectSize_;
    std::mutex mutex_;
};

class SpinLock {
public:
    void lock() {
        while (flag_.test_and_set(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
    }
    void unlock() {
        flag_.clear(std::memory_order_release);
    }
private:
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
};

template<typename T>
class LockFreeQueue {
public:
    LockFreeQueue() {
        Node* dummy = new Node{};
        head_.store(dummy);
        tail_.store(dummy);
    }
    ~LockFreeQueue() {
        while (Node* node = head_.load()) {
            head_.store(node->next);
            delete node;
        }
    }
    void push(T value) {
        Node* node = new Node{std::move(value), nullptr};
        Node* oldTail = tail_.exchange(node);
        oldTail->next = node;
    }
    bool pop(T& value) {
        Node* oldHead = head_.load();
        Node* next = oldHead->next;
        if (next == nullptr) {
            return false;
        }
        value = std::move(next->value);
        head_.store(next);
        delete oldHead;
        return true;
    }
    bool empty() const {
        return head_.load()->next == nullptr;
    }
private:
    struct Node {
        T value;
        Node* next;
    };
    std::atomic<Node*> head_;
    std::atomic<Node*> tail_;
};

class ParallelTaskExecutor {
public:
    explicit ParallelTaskExecutor(size_t numThreads = std::thread::hardware_concurrency()) {
        for (size_t i = 0; i < numThreads; ++i) {
            workers_.emplace_back([this] { workerThread(); });
        }
    }
    ~ParallelTaskExecutor() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& worker : workers_) {
            if (worker.joinable()) {
                worker.join();
            }
        }
    }
    template<typename F>
    void submit(F&& task) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            tasks_.emplace(std::forward<F>(task));
        }
        cv_.notify_one();
    }
    void waitAll() {
        std::unique_lock<std::mutex> lock(mutex_);
        doneCv_.wait(lock, [this] { return tasks_.empty() && activeTasks_ == 0; });
    }
    size_t getThreadCount() const { return workers_.size(); }
private:
    void workerThread() {
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this] { return stop_ || !tasks_.empty(); });
                if (stop_ && tasks_.empty()) {
                    return;
                }
                task = std::move(tasks_.front());
                tasks_.pop();
                activeTasks_++;
            }
            task();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                activeTasks_--;
            }
            doneCv_.notify_all();
        }
    }
    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::condition_variable doneCv_;
    bool stop_ = false;
    size_t activeTasks_ = 0;
};

class FrameStats {
public:
    void beginFrame() {
        frameStart_ = std::chrono::high_resolution_clock::now();
    }
    void endFrame() {
        auto end = std::chrono::high_resolution_clock::now();
        double frameTime = std::chrono::duration<double, std::milli>(end - frameStart_).count();
        frameTimes_[frameIndex_ % FRAME_HISTORY_SIZE] = frameTime;
        frameIndex_++;
        if (frameIndex_ >= FRAME_HISTORY_SIZE) {
            double sum = 0.0;
            for (int i = 0; i < FRAME_HISTORY_SIZE; i++) {
                sum += frameTimes_[i];
            }
            avgFrameTime_ = sum / FRAME_HISTORY_SIZE;
            avgFPS_ = 1000.0 / avgFrameTime_;
        }
    }
    double getAverageFrameTime() const { return avgFrameTime_; }
    double getAverageFPS() const { return avgFPS_; }
    double getCurrentFrameTime() const { 
        return frameTimes_[(frameIndex_ - 1) % FRAME_HISTORY_SIZE]; 
    }
    void printStats() const {
        printf("Frame Stats: FPS=%.1f, FrameTime=%.2fms (avg=%.2fms)\n",
               avgFPS_, getCurrentFrameTime(), avgFrameTime_);
    }
private:
    static constexpr int FRAME_HISTORY_SIZE = 60;
    std::chrono::high_resolution_clock::time_point frameStart_;
    double frameTimes_[FRAME_HISTORY_SIZE] = {};
    uint64_t frameIndex_ = 0;
    double avgFrameTime_ = 0.0;
    double avgFPS_ = 0.0;
};

class CacheOptimizer {
public:
    static void prefetchRead(const void* addr) {
#if FG_HAS_SSE
        _mm_prefetch(static_cast<const char*>(addr), _MM_HINT_T0);
#else
        (void)addr;
#endif
    }
    static void prefetchWrite(void* addr) {
#if FG_HAS_SSE
        _mm_prefetch(static_cast<const char*>(addr), _MM_HINT_T0);
#else
        (void)addr;
#endif
    }
    template<typename T>
    static void prefetchRange(const T* data, size_t count) {
#if FG_HAS_SSE
        constexpr size_t CACHE_LINE_SIZE = 64;
        constexpr size_t ELEMENTS_PER_LINE = CACHE_LINE_SIZE / sizeof(T);
        for (size_t i = 0; i < count; i += ELEMENTS_PER_LINE) {
            prefetchRead(data + i);
        }
#else
        (void)data;
        (void)count;
#endif
    }
};

}
}
