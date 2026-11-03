#pragma once

#include <vulkan/vulkan.h>
#include <unordered_map>
#include <memory>
#include <mutex>
#include <atomic>
#include <deque>
#include <thread>
#include <condition_variable>
#include <chrono>
#include <cmath>

/**
 * Smart Vulkan Pipeline Cache System
 * 
 * Implements LRU + LFU hybrid cache with asynchronous pre-compilation.
 */

namespace framegen {
namespace vulkan {

/**
 * Pipeline Cache Configuration
 */
struct PipelineCacheConfig {
    uint32_t maxCachedPipelines = 512;
    uint32_t initialCapacity = 64;
    
    float lruWeight = 0.5f;
    float lfuWeight = 0.5f;
    
    bool enableAsyncCompilation = true;
    uint32_t compilationThreadCount = 1;
    
    bool enableVariantGeneration = false;
};

/**
 * Pipeline Cache Entry
 */
struct PipelineCacheEntry {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    
    size_t shaderHash = 0;
    uint32_t blendStatePacked = 0;
    uint32_t depthStatePacked = 0;
    uint32_t rasterStatePacked = 0;
    
    uint64_t lastUsedFrame = 0;
    uint32_t useCount = 0;
    uint64_t creationFrame = 0;
    
    bool isCompiled = false;
    bool isCompiling = false;
    
    double CalculatePriority(uint64_t currentFrame, float lruWeight, float lfuWeight) const {
        double lruScore = 1.0 / (1.0 + static_cast<double>(currentFrame - lastUsedFrame));
        double lfuScore = std::log2(1.0 + static_cast<double>(useCount));
        return lruScore * lruWeight + lfuScore * lfuWeight;
    }
};

/**
 * Smart Pipeline Cache Manager (Singleton)
 */
class SmartPipelineCache {
public:
    static SmartPipelineCache& Instance() {
        static SmartPipelineCache instance;
        return instance;
    }
    
    bool Initialize(VkDevice device, const PipelineCacheConfig& config = PipelineCacheConfig());
    
    void Destroy();
    
    VkPipeline GetOrCreatePipeline(
        size_t shaderHash,
        VkShaderModule shaderModule,
        VkPipelineLayout layout,
        uint64_t currentFrame
    );
    
    void MarkPipelineUsed(size_t shaderHash, uint64_t currentFrame);
    
    void GarbageCollect(uint64_t currentFrame);
    
    void PrecompilePipeline(size_t shaderHash, VkShaderModule shaderModule, VkPipelineLayout pipelineLayout = VK_NULL_HANDLE);
    
    struct Stats {
        uint32_t totalPipelines = 0;
        uint32_t cachedPipelines = 0;
        uint32_t cacheHits = 0;
        uint32_t cacheMisses = 0;
        float hitRate = 0.0f;
        uint32_t asyncCompilations = 0;
        uint32_t pendingCompilations = 0;
    };
    
    Stats GetStats() const {
        Stats stats = {};
        stats.totalPipelines = static_cast<uint32_t>(cache_.size());
        stats.cachedPipelines = cachedCount_.load();
        stats.cacheHits = cacheHits_.load();
        stats.cacheMisses = cacheMisses_.load();
        
        if (stats.cacheHits + stats.cacheMisses > 0) {
            stats.hitRate = static_cast<float>(stats.cacheHits) / 
                           (stats.cacheHits + stats.cacheMisses);
        }
        
        stats.asyncCompilations = asyncCompilations_.load();
        stats.pendingCompilations = pendingCompilations_.load();
        return stats;
    }
    
    void PrintStats() const;
    
    bool IsInitialized() const { return initialized_; }
    
private:
    SmartPipelineCache() = default;
    ~SmartPipelineCache() = default;
    
    SmartPipelineCache(const SmartPipelineCache&) = delete;
    SmartPipelineCache& operator=(const SmartPipelineCache&) = delete;
    
    VkPipeline CreateNewPipeline(
        size_t shaderHash,
        VkShaderModule shaderModule,
        VkPipelineLayout layout
    );
    
    void EvictLowestPriority(uint64_t currentFrame);
    
    static void AsyncCompilationWorker(SmartPipelineCache* instance);
    
    mutable std::mutex mutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    PipelineCacheConfig config_;
    
    std::unordered_map<size_t, std::shared_ptr<PipelineCacheEntry>> cache_;
    std::atomic<uint32_t> cachedCount_{0};
    std::atomic<uint32_t> cacheHits_{0};
    std::atomic<uint32_t> cacheMisses_{0};
    std::atomic<uint32_t> asyncCompilations_{0};
    std::atomic<uint32_t> pendingCompilations_{0};
    
    bool initialized_ = false;
    
    struct CompilationTask {
        size_t shaderHash;
        VkShaderModule shaderModule;
        VkPipelineLayout pipelineLayout;
    };
    std::deque<CompilationTask> compilationQueue_;
    std::mutex queueMutex_;
    std::thread compilationThread_;
    std::atomic<bool> compilationThreadRunning_{false};
    std::condition_variable compilationCv_;
};

} // namespace vulkan
} // namespace framegen
