#include "command_buffer_pool.h"
#include "fsr3_logging.h"
#include <algorithm>

namespace framegen {
namespace vulkan {

bool CommandBufferPoolManager::Initialize(VkDevice device, VkCommandPool commandPool,
                                          const CommandBufferPoolConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_) {
        LOG_WARNING("Already initialized");
        return true;
    }
    
    device_ = device;
    commandPool_ = commandPool;
    config_ = config;
    
    LOG_INFO("Initializing command buffer pool");
    LOG_INFO("  Initial Count: %u", config_.initialCount);
    LOG_INFO("  Max Count: %u", config_.maxCount);
    LOG_INFO("  Queue Family: %u", config_.queueFamilyIndex);

    if (!AllocateNewBuffers(config_.initialCount)) {
        LOG_ERROR("Initial allocation failed");
        return false;
    }
    
    initialized_ = true;
    LOG_INFO("[OK] Pool initialized");
    
    return true;
}

void CommandBufferPoolManager::Destroy() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!initialized_) return;
    
    LOG_INFO("Destroying command buffer pool");

    if (!buffers_.empty()) {
        std::vector<VkCommandBuffer> allBuffers;
        allBuffers.reserve(buffers_.size());
        
        for (auto& wrapped : buffers_) {
            allBuffers.push_back(wrapped.buffer);
        }
        
        vkFreeCommandBuffers(device_, commandPool_, 
                            static_cast<uint32_t>(allBuffers.size()), 
                            allBuffers.data());
        
        LOG_INFO("Freed %zu command buffers", buffers_.size());
    }
    
    buffers_.clear();
    device_ = VK_NULL_HANDLE;
    commandPool_ = VK_NULL_HANDLE;
    initialized_ = false;
    
    LOG_INFO("[OK] Pool destroyed");
}

VkCommandBuffer CommandBufferPoolManager::Acquire(uint64_t currentFrame) {
    if (!initialized_) {
        LOG_ERROR("Pool not initialized");
        return VK_NULL_HANDLE;
    }
    
    std::unique_lock<std::mutex> lock(mutex_);

    totalAcquires_++;

    int availableIndex = FindAvailableBuffer(currentFrame);
    
    if (availableIndex != -1) {

        auto& wrapped = buffers_[availableIndex];
        wrapped.isInUse = true;
        wrapped.lastUsedFrame = currentFrame;
        wrapped.usageCount++;
        
        LOG_DEBUG("Reused buffer #%d (uses: %u)", 
                 availableIndex, wrapped.usageCount);

        VkResult result = vkResetCommandBuffer(wrapped.buffer, 0);
        if (result != VK_SUCCESS) {
            LOG_WARNING("vkResetCommandBuffer failed: %d", result);
        }
        
        return wrapped.buffer;
    }
    
    if (buffers_.size() >= config_.maxCount) {
        LOG_ERROR("Pool exhausted (%zu/%u), no buffers available",
                 buffers_.size(), config_.maxCount);
        return VK_NULL_HANDLE;
    }
    
    uint32_t batchSize = std::min(4u, config_.maxCount - static_cast<uint32_t>(buffers_.size()));
    LOG_INFO("Allocating %u buffers (current: %zu)",
             batchSize, buffers_.size());

    if (!AllocateNewBuffers(batchSize)) {
        LOG_ERROR("Allocation failed");
        return VK_NULL_HANDLE;
    }

    auto& newWrapped = buffers_.back();
    newWrapped.isInUse = true;
    newWrapped.lastUsedFrame = currentFrame;
    newWrapped.usageCount = 1;
    
    return newWrapped.buffer;
}

void CommandBufferPoolManager::Release(VkCommandBuffer cmd) {
    if (cmd == VK_NULL_HANDLE) return;
    if (!initialized_) return;
    
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& wrapped : buffers_) {
        if (wrapped.buffer == cmd) {
            if (!wrapped.isInUse) {
                LOG_WARNING("Buffer already released");
            }
            wrapped.isInUse = false;
            LOG_DEBUG("Released buffer");
            return;
        }
    }
    
    LOG_WARNING("Buffer not found in pool");
}

void CommandBufferPoolManager::GarbageCollect(uint64_t currentFrame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    uint32_t recycledCount = 0;
    
    for (auto& wrapped : buffers_) {
        if (wrapped.isInUse) {
            if (currentFrame - wrapped.lastUsedFrame > 10) {
                LOG_WARNING("[WARN] Force recycling stale command buffer (%zu frames not returned)",
                           currentFrame - wrapped.lastUsedFrame);
                wrapped.isInUse = false;
                recycledCount++;
            }
        }
    }
    
    if (recycledCount > 0) {
        LOG_INFO("Recycled %u stale buffers", recycledCount);
    }
}

void CommandBufferPoolManager::PrintStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    Stats stats = GetStats();
    
    LOG_INFO("=== Command Buffer Pool Stats ===");
    LOG_INFO("   Total Buffers: %u", stats.totalBuffers);
    LOG_INFO("   Available: %u", stats.availableBuffers);
    LOG_INFO("   In Use: %u", stats.inUseBuffers);
    LOG_INFO("   Recycled: %u", stats.recycledBuffers);
    LOG_INFO("   Total Allocations: %llu", stats.totalAllocations);
    LOG_INFO("   Total Acquires: %llu", stats.totalAcquires);
    
    if (stats.totalAcquires > 0 && stats.totalAllocations > 0) {
        float reuseRatio = static_cast<float>(stats.totalAcquires) / 
                          static_cast<float>(stats.totalAllocations);
        LOG_INFO("   Reuse Ratio: %.2fx", reuseRatio);
    }
}

bool CommandBufferPoolManager::AllocateNewBuffers(uint32_t count) {

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = count;
    
    std::vector<VkCommandBuffer> newBuffers(count);
    
    VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, newBuffers.data());
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkAllocateCommandBuffers failed: %d", result);
        return false;
    }

    size_t startIndex = buffers_.size();
    buffers_.reserve(startIndex + count);
    
    for (uint32_t i = 0; i < count; i++) {
        WrappedCommandBuffer wrapped;
        wrapped.buffer = newBuffers[i];
        wrapped.isInUse = false;
        wrapped.lastUsedFrame = 0;
        wrapped.usageCount = 0;
        
        buffers_.push_back(wrapped);
    }
    
    totalAllocations_ += count;
    
    LOG_DEBUG("Allocated %u buffers (indices %zu-%zu)", 
             count, startIndex, buffers_.size() - 1);
    
    return true;
}

int CommandBufferPoolManager::FindAvailableBuffer(uint64_t currentFrame) const {

    int firstRecyclableIndex = -1;
    uint32_t bestUsageCount = 0;

    for (size_t i = 0; i < buffers_.size(); i++) {
        const auto& wrapped = buffers_[i];

        if (wrapped.IsRecyclable(currentFrame)) {
            if (firstRecyclableIndex == -1 || wrapped.usageCount <= bestUsageCount) {
                firstRecyclableIndex = static_cast<int>(i);
                bestUsageCount = wrapped.usageCount;
                if (wrapped.usageCount == bestUsageCount) break;
            }
        }
    }

    return firstRecyclableIndex;
}

} // namespace vulkan
} // namespace framegen
