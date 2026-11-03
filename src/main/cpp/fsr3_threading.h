#pragma once

#include <mutex>
#include <shared_mutex>
#include <atomic>
#include <memory>
#include <vector>
#include <queue>
#include <thread>
#include <condition_variable>
#include <functional>
#include <future>
#include <unordered_map>
#include <chrono>
#include <deque>
#include <cstdio>

#include "fsr_logger.h"

namespace fsr3 {
namespace threading {

class ThreadPool {
public:
    static ThreadPool& Instance() {
        static ThreadPool instance;
        return instance;
    }
    void Initialize(size_t numThreads = 0) {
        if (initialized_.load()) return;
        if (numThreads == 0) {
            numThreads = std::thread::hardware_concurrency();
            if (numThreads == 0) numThreads = 4;
            numThreads = std::min(numThreads, size_t(8));
        }
        stop_ = false;
        for (size_t i = 0; i < numThreads; ++i) {
            workers_.emplace_back([this] {
                for (;;) {
                    std::function<void()> task;
                    {
                        std::unique_lock<std::mutex> lock(queueMutex_);
                        condition_.wait(lock, [this] {
                            return stop_ || !tasks_.empty();
                        });
                        if (stop_ && tasks_.empty()) return;
                        task = std::move(tasks_.front());
                        tasks_.pop();
                    }
                    task();
                }
            });
        }
        initialized_.store(true);
        LOGI("ThreadPool initialized with %zu threads", numThreads);
    }
    template<class F, class... Args>
    auto Enqueue(F&& f, Args&&... args) 
        -> std::future<typename std::invoke_result<F, Args...>::type> {
        using return_type = typename std::invoke_result<F, Args...>::type;
        auto task = std::make_shared<std::packaged_task<return_type()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...)
        );
        std::future<return_type> result = task->get_future();
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            if (stop_) {
                throw std::runtime_error("Enqueue on stopped ThreadPool");
            }
            tasks_.emplace([task]() { (*task)(); });
        }
        condition_.notify_one();
        return result;
    }
    void Shutdown() {
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            stop_ = true;
        }
        condition_.notify_all();
        for (std::thread& worker : workers_) {
            if (worker.joinable()) worker.join();
        }
        workers_.clear();
        initialized_.store(false);
    }
    ~ThreadPool() {
        Shutdown();
    }
    bool IsInitialized() const { return initialized_.load(); }
    size_t GetThreadCount() const { return workers_.size(); }

private:
    ThreadPool() = default;
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;
    std::mutex queueMutex_;
    std::condition_variable condition_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> initialized_{false};
};

template<typename Key, typename Value>
class ConcurrentHashMap {
public:
    static constexpr size_t kNumShards = 16;
    ConcurrentHashMap() : shards_(kNumShards) {}
    void Insert(const Key& key, const Value& value) {
        size_t hash = HashKey(key);
        size_t shardIdx = hash % kNumShards;
        std::unique_lock<std::shared_mutex> lock(shards_[shardIdx].mutex);
        shards_[shardIdx].data[key] = value;
    }
    bool Find(const Key& key, Value& value) const {
        size_t hash = HashKey(key);
        size_t shardIdx = hash % kNumShards;
        std::shared_lock<std::shared_mutex> lock(shards_[shardIdx].mutex);
        auto it = shards_[shardIdx].data.find(key);
        if (it != shards_[shardIdx].data.end()) {
            value = it->second;
            return true;
        }
        return false;
    }
    bool Erase(const Key& key) {
        size_t hash = HashKey(key);
        size_t shardIdx = hash % kNumShards;
        std::unique_lock<std::shared_mutex> lock(shards_[shardIdx].mutex);
        return shards_[shardIdx].data.erase(key) > 0;
    }
    size_t Size() const {
        size_t total = 0;
        for (size_t i = 0; i < kNumShards; ++i) {
            std::shared_lock<std::shared_mutex> lock(shards_[i].mutex);
            total += shards_[i].data.size();
        }
        return total;
    }
    void Clear() {
        for (size_t i = 0; i < kNumShards; ++i) {
            std::unique_lock<std::shared_mutex> lock(shards_[i].mutex);
            shards_[i].data.clear();
        }
    }

private:
    size_t HashKey(const Key& key) const {
        return std::hash<Key>{}(key);
    }
    struct Shard {
        mutable std::shared_mutex mutex;
        std::unordered_map<Key, Value> data;
    };
    mutable std::vector<Shard> shards_;
};

template<typename T>
class AtomicBuffer {
public:
    AtomicBuffer() = default;
    explicit AtomicBuffer(size_t size) : data_(size) {}
    void Resize(size_t newSize) {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        data_.resize(newSize);
    }
    void Set(size_t index, const T& value) {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        if (index < data_.size()) {
            data_[index] = value;
        }
    }
    T Get(size_t index) const {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        if (index < data_.size()) {
            return data_[index];
        }
        return T{};
    }
    void CopyTo(std::vector<T>& dest) const {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        dest = data_;
    }
    void CopyFrom(const std::vector<T>& src) {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        data_ = src;
    }
    size_t Size() const {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        return data_.size();
    }

private:
    mutable std::shared_mutex mutex_;
    std::vector<T> data_;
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
    bool try_lock() {
        return !flag_.test_and_set(std::memory_order_acquire);
    }

private:
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
};

class FrameStats {
public:
    void RecordFrame(float frameTime) {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        frameTimes_.push_back(frameTime);
        if (frameTimes_.size() > kMaxSamples) {
            frameTimes_.pop_front();
        }
        totalFrames_++;
    }
    float GetAverageFrameTime() const {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        if (frameTimes_.empty()) return 0.0f;
        float sum = 0.0f;
        for (float t : frameTimes_) sum += t;
        return sum / frameTimes_.size();
    }
    float GetFPS() const {
        float avgTime = GetAverageFrameTime();
        return avgTime > 0 ? 1000.0f / avgTime : 0.0f;
    }
    uint64_t GetTotalFrames() const {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        return totalFrames_;
    }
    void Reset() {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        frameTimes_.clear();
        totalFrames_ = 0;
    }

private:
    static constexpr size_t kMaxSamples = 60;
    mutable std::shared_mutex mutex_;
    std::deque<float> frameTimes_;
    uint64_t totalFrames_ = 0;
};

inline void InitializeThreading() {
    ThreadPool::Instance().Initialize();
    LOGI("FSR3 threading system initialized");
}

inline void ShutdownThreading() {
    ThreadPool::Instance().Shutdown();
    LOGI("FSR3 threading system shutdown");
}

}
}
