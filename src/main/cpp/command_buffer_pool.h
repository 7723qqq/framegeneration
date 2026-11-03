#pragma once

#include <vulkan/vulkan.h>
#include <vector>
#include <mutex>
#include <atomic>

/**
 * Command buffer pool manager for Vulkan
 * 
 * Purpose: Reduces vkAllocateCommandBuffers/vkFreeCommandBuffers overhead
 * Purpose: Reuses command buffers, tracks usage, enables garbage collection
 * 
 * Benefits:
 * - CPU overhead reduction: ~5-10% savings
 * - Reduced allocation churn
 * - Statistics: vkAllocate/vkFree counts
 */

namespace framegen {
namespace vulkan {

/**
 * Command buffer pool configuration
 */
struct CommandBufferPoolConfig {

    uint32_t initialCount = 16;
    
    // Maximum number of buffers to keep
    uint32_t maxCount = 64;

    bool enableSecondaryBuffers = false;

    uint32_t queueFamilyIndex = 0;
};

/**
 * Wrapped command buffer with tracking info
 */
struct WrappedCommandBuffer {
    VkCommandBuffer buffer = VK_NULL_HANDLE;
    bool isInUse = false;
    uint64_t lastUsedFrame = 0;  // Last frame used
    uint32_t usageCount = 0;     // Total usage count
    
    /**
     * Check if buffer can be recycled
     */
    bool IsRecyclable(uint64_t currentFrame, uint64_t framesDelay = 2) const {
        return !isInUse && (currentFrame - lastUsedFrame >= framesDelay);
    }
};

/**
 * Command buffer pool manager
 */
class CommandBufferPoolManager {
public:
    /**
     * Get singleton instance
     */
    static CommandBufferPoolManager& Instance() {
        static CommandBufferPoolManager instance;
        return instance;
    }
    
    /**
     * Initialize the pool
     * @param device Vulkan device
     * @param commandPool Command pool
     * @param config Configuration
     * @return true if successful
     */
    bool Initialize(VkDevice device, VkCommandPool commandPool, 
                   const CommandBufferPoolConfig& config = CommandBufferPoolConfig());
    
    /**
     * Destroy all buffers
     */
    void Destroy();
    
    /**
     * Acquire a command buffer
     * @param currentFrame Current frame index
     * @return Command buffer
     */
    VkCommandBuffer Acquire(uint64_t currentFrame);
    
    /**
     * Release a command buffer
     * @param cmd Command buffer to release
     */
    void Release(VkCommandBuffer cmd);
    
    /**
     * Garbage collect old buffers
     * @param currentFrame Current frame index
     */
    void GarbageCollect(uint64_t currentFrame);
    
    /**
     * Statistics structure
     */
    struct Stats {
        uint32_t totalBuffers = 0;
        uint32_t availableBuffers = 0;
        uint32_t inUseBuffers = 0;
        uint32_t recycledBuffers = 0;
        uint64_t totalAllocations = 0;
        uint64_t totalAcquires = 0;
    };
    
    Stats GetStats() const {
        std::lock_guard<std::mutex> lock(mutex_);
        Stats stats = {};
        stats.totalBuffers = static_cast<uint32_t>(buffers_.size());
        
        for (const auto& wrapped : buffers_) {
            if (wrapped.isInUse) {
                stats.inUseBuffers++;
            } else {
                stats.availableBuffers++;
            }
            if (wrapped.usageCount > 1) {
                stats.recycledBuffers++;
            }
        }
        stats.totalAllocations = totalAllocations_.load();
        stats.totalAcquires = totalAcquires_.load();
        return stats;
    }
    
    /**
     * Print statistics to console
     */
    void PrintStats() const;
    
    /**
     * Check if initialized
     */
    bool IsInitialized() const { return initialized_; }
    
private:
    CommandBufferPoolManager() = default;
    ~CommandBufferPoolManager() = default;

    CommandBufferPoolManager(const CommandBufferPoolManager&) = delete;
    CommandBufferPoolManager& operator=(const CommandBufferPoolManager&) = delete;
    
    /**
     * 
     * @param count 
     * @return 
     */
    bool AllocateNewBuffers(uint32_t count);
    
    /**
     * Find an available command buffer
     * @param currentFrame Current frame number
     * @return Buffer index, -1 if not found
     */
    int FindAvailableBuffer(uint64_t currentFrame) const;

    mutable std::mutex mutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    CommandBufferPoolConfig config_;
    std::vector<WrappedCommandBuffer> buffers_;
    bool initialized_ = false;
    std::atomic<uint64_t> totalAllocations_{0};
    std::atomic<uint64_t> totalAcquires_{0};
};

} // namespace vulkan
} // namespace framegen
