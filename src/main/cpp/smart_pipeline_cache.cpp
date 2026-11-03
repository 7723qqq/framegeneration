#include "smart_pipeline_cache.h"
#include "fsr3_logging.h"
#include <thread>
#include <chrono>
#include <algorithm>
#include <cmath>

namespace framegen {
namespace vulkan {

bool SmartPipelineCache::Initialize(VkDevice device, const PipelineCacheConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_) {
        LOG_WARNING("Pipeline Cache already initialized");
        return true;
    }
    
    device_ = device;
    config_ = config;
    
    cache_.reserve(config_.initialCapacity);
    
    compilationThreadRunning_ = true;
    compilationThread_ = std::thread(&SmartPipelineCache::AsyncCompilationWorker, this);
    
    LOG_INFO("Smart Pipeline Cache initialization completed");
    LOG_INFO("  Max cache size: %u", config_.maxCachedPipelines);
    LOG_INFO("  LRU weight: %.2f", config_.lruWeight);
    LOG_INFO("  LFU weight: %.2f", config_.lfuWeight);
    LOG_INFO("  Async compilation: %s", config_.enableAsyncCompilation ? "enabled" : "disabled");
    
    initialized_ = true;
    return true;
}

void SmartPipelineCache::Destroy() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        
        if (!initialized_) return;

        LOG_INFO("Cleaning up Pipeline Cache...");

        for (auto& pair : cache_) {
            if (pair.second->pipeline != VK_NULL_HANDLE) {
                vkDestroyPipeline(device_, pair.second->pipeline, nullptr);
            }
        }

        cache_.clear();
        cachedCount_ = 0;
        initialized_ = false;
    }

    compilationThreadRunning_ = false;
    compilationCv_.notify_all();
    if (compilationThread_.joinable()) {
        compilationThread_.join();
    }

    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        compilationQueue_.clear();
        pendingCompilations_ = 0;
    }

    PrintStats();
}

VkPipeline SmartPipelineCache::GetOrCreatePipeline(
    size_t shaderHash,
    VkShaderModule shaderModule,
    VkPipelineLayout layout,
    uint64_t currentFrame
) {
    if (!initialized_) {
        LOG_ERROR("Pipeline Cache not initialized");
        return VK_NULL_HANDLE;
    }
    
    std::unique_lock<std::mutex> lock(mutex_);
    
    auto it = cache_.find(shaderHash);
    if (it != cache_.end()) {
        auto& entry = it->second;
        entry->useCount++;
        entry->lastUsedFrame = currentFrame;
        
        cacheHits_++;
        
        LOG_DEBUG("[OK] Cache hit: %zu (usage count: %u)", shaderHash, entry->useCount);
        
        return entry->pipeline;
    }
    
    cacheMisses_++;
    
    if (cache_.size() >= config_.maxCachedPipelines) {
        EvictLowestPriority(currentFrame);
    }
    
    VkPipeline pipeline = CreateNewPipeline(shaderHash, shaderModule, layout);
    if (pipeline == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to create pipeline: %zu", shaderHash);
        return VK_NULL_HANDLE;
    }
    
    auto entry = std::make_shared<PipelineCacheEntry>();
    entry->pipeline = pipeline;
    entry->shaderHash = shaderHash;
    entry->useCount = 1;
    entry->lastUsedFrame = currentFrame;
    entry->creationFrame = currentFrame;
    
    cache_[shaderHash] = entry;
    cachedCount_++;
    
    LOG_INFO("[NEW] Created new pipeline: %zu (current cache size: %zu)", shaderHash, cache_.size());
    
    return pipeline;
}

void SmartPipelineCache::MarkPipelineUsed(size_t shaderHash, uint64_t currentFrame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = cache_.find(shaderHash);
    if (it != cache_.end()) {
        it->second->useCount++;
        it->second->lastUsedFrame = currentFrame;
    }
}

void SmartPipelineCache::GarbageCollect(uint64_t currentFrame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::vector<size_t> toEvict;
    
    for (const auto& pair : cache_) {
        if (currentFrame - pair.second->lastUsedFrame > 1000) {
            toEvict.push_back(pair.first);
        }
    }
    
    if (!toEvict.empty()) {
        LOG_INFO("[RECYCLE] Reclaimed %zu expired pipelines", toEvict.size());
        
        for (size_t hash : toEvict) {
            auto it = cache_.find(hash);
            if (it != cache_.end()) {
                if (it->second->pipeline != VK_NULL_HANDLE) {
                    vkDestroyPipeline(device_, it->second->pipeline, nullptr);
                }
                cache_.erase(it);
                cachedCount_--;
            }
        }
    }
}

void SmartPipelineCache::PrecompilePipeline(size_t shaderHash, VkShaderModule shaderModule, VkPipelineLayout pipelineLayout) {
    if (!config_.enableAsyncCompilation) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(queueMutex_);
    compilationQueue_.push_back({shaderHash, shaderModule, pipelineLayout});
    pendingCompilations_++;
    
    compilationCv_.notify_one();
    
    LOG_DEBUG("Added to pre-compilation queue: %zu", shaderHash);
}

void SmartPipelineCache::PrintStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    Stats stats = GetStats();
    
    LOG_INFO("=== Smart Pipeline Cache Statistics ===");
    LOG_INFO("   Total pipelines: %u", stats.totalPipelines);
    LOG_INFO("   Cached pipelines: %u", stats.cachedPipelines);
    LOG_INFO("   Cache hits: %u", stats.cacheHits);
    LOG_INFO("   Cache misses: %u", stats.cacheMisses);
    LOG_INFO("   Hit rate: %.1f%%", stats.hitRate * 100.0f);
    LOG_INFO("   Async compilations: %u", stats.asyncCompilations);
    LOG_INFO("   Pending compilations: %u", stats.pendingCompilations);
}

VkPipeline SmartPipelineCache::CreateNewPipeline(
    size_t shaderHash,
    VkShaderModule shaderModule,
    VkPipelineLayout layout
) {
    if (shaderModule == VK_NULL_HANDLE) {
        LOG_ERROR("Invalid shader module for pipeline creation: %zu", shaderHash);
        return VK_NULL_HANDLE;
    }
    
    if (layout == VK_NULL_HANDLE) {
        LOG_ERROR("Invalid pipeline layout for pipeline creation: %zu", shaderHash);
        return VK_NULL_HANDLE;
    }
    
    VkComputePipelineCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    createInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    createInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    createInfo.stage.module = shaderModule;
    createInfo.stage.pName = "main";
    createInfo.layout = layout;
    
    std::vector<VkSpecializationMapEntry> specializationEntries;
    std::vector<uint32_t> specializationData;
    
    if (shaderHash & 0x1) {
        specializationEntries.push_back({0, 0, sizeof(uint32_t)});
        specializationData.push_back(1);
    }
    
    if (!specializationEntries.empty()) {
        VkSpecializationInfo specializationInfo = {};
        specializationInfo.mapEntryCount = static_cast<uint32_t>(specializationEntries.size());
        specializationInfo.pMapEntries = specializationEntries.data();
        specializationInfo.dataSize = specializationData.size() * sizeof(uint32_t);
        specializationInfo.pData = specializationData.data();
        createInfo.stage.pSpecializationInfo = &specializationInfo;
    }
    
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkResult result = vkCreateComputePipelines(
        device_, 
        VK_NULL_HANDLE, 
        1, 
        &createInfo, 
        nullptr, 
        &pipeline
    );
    
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkCreateComputePipelines failed for shader %zu: %d", shaderHash, result);
        return VK_NULL_HANDLE;
    }
    
    LOG_DEBUG("Successfully created pipeline for shader %zu", shaderHash);
    return pipeline;
}

void SmartPipelineCache::EvictLowestPriority(uint64_t currentFrame) {
    float lruWeight = config_.lruWeight;
    float lfuWeight = config_.lfuWeight;
    size_t evictedCount = 0;

    while (cache_.size() >= config_.maxCachedPipelines) {
        size_t lowestPriorityHash = 0;
        double lowestPriority = std::numeric_limits<double>::max();

        for (const auto& pair : cache_) {
            double priority = pair.second->CalculatePriority(currentFrame, lruWeight, lfuWeight);
            if (priority < lowestPriority) {
                lowestPriority = priority;
                lowestPriorityHash = pair.first;
            }
        }

        if (lowestPriorityHash == 0) break;

        auto it = cache_.find(lowestPriorityHash);
        if (it != cache_.end()) {
            if (it->second->pipeline != VK_NULL_HANDLE) {
                vkDestroyPipeline(device_, it->second->pipeline, nullptr);
            }
            cache_.erase(it);
            cachedCount_--;
            evictedCount++;
        }
    }

    if (evictedCount > 0) {
        LOG_DEBUG("Evicted %zu lowest priority pipelines", evictedCount);
    }
}

void SmartPipelineCache::AsyncCompilationWorker(SmartPipelineCache* instance) {
    while (true) {
        CompilationTask task{};  // Default-init all fields; safe to read even if hasTask is false
        bool hasTask = false;

        {
            std::unique_lock<std::mutex> lock(instance->queueMutex_);
            instance->compilationCv_.wait_for(lock, std::chrono::milliseconds(100), [&]() {
                return !instance->compilationQueue_.empty() || !instance->compilationThreadRunning_.load(std::memory_order_acquire);
            });

            if (!instance->compilationThreadRunning_.load(std::memory_order_acquire) &&
                instance->compilationQueue_.empty()) {
                break;
            }

            if (!instance->compilationQueue_.empty()) {
                task = instance->compilationQueue_.front();
                instance->compilationQueue_.pop_front();
                hasTask = true;
            }
        }

        if (!hasTask) continue;

        VkPipeline pipeline = instance->CreateNewPipeline(task.shaderHash, task.shaderModule, task.pipelineLayout);
        
        if (pipeline != VK_NULL_HANDLE) {
            std::lock_guard<std::mutex> lock(instance->mutex_);
            auto it = instance->cache_.find(task.shaderHash);
            if (it != instance->cache_.end()) {
                it->second->pipeline = pipeline;
                it->second->isCompiled = true;
                it->second->isCompiling = false;
            } else {
                vkDestroyPipeline(instance->device_, pipeline, nullptr);
            }
            instance->asyncCompilations_++;
        } else {
            std::lock_guard<std::mutex> lock(instance->mutex_);
            auto it = instance->cache_.find(task.shaderHash);
            if (it != instance->cache_.end()) {
                it->second->isCompiling = false;
            }
        }
        instance->pendingCompilations_--;
    }
}

} // namespace vulkan
} // namespace framegen
