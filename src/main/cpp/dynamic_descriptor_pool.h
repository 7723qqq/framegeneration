#pragma once

#include <vulkan/vulkan.h>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include <memory>

/**
 * Dynamic descriptor pool manager for Vulkan
 * 
 * Features:
 * Features: Automatic pool management + recycling
 * 
 * Algorithm:
 * 1. Descriptor set pooling
 * 2. Automatic garbage collection
 * 3. Performance statistics
 * 4. Adaptive capacity growth
 */

namespace framegen {
namespace descriptor {

/**
 * Descriptor type enumeration
 */
enum class DescriptorType {
    UniformBuffer = 0,
    StorageBuffer,
    CombinedImageSampler,
    StorageImage,
    Sampler,
    Count
};

/**
 * Dynamic descriptor pool configuration
 */
struct DynamicDescriptorPoolConfig {
    // Initial capacity for each descriptor type
    uint32_t initialCapacity[static_cast<size_t>(DescriptorType::Count)] = {64, 64, 128, 64, 32};
    
    // Maximum capacity for each descriptor type
    uint32_t maxCapacity[static_cast<size_t>(DescriptorType::Count)] = {1024, 1024, 2048, 1024, 512};

    float growthFactor = 2.0f;

    bool enableRecycling = true;

    uint64_t recycleDelayFrames = 30;

    bool enableStats = true;
};

/**
 * Descriptor allocation info
 */
struct DescriptorAllocation {
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    uint64_t allocationFrame = 0;
    uint64_t lastUsedFrame = 0;
    uint32_t useCount = 0;
    bool isValid = false;
    
    bool IsRecyclable(uint64_t currentFrame, uint64_t delayFrames) const {
        return (currentFrame - lastUsedFrame >= delayFrames);
    }
};

/**
 * Descriptor pool statistics
 */
struct DescriptorPoolStats {
    uint32_t totalPools = 0;
    uint32_t activeAllocations = 0;
    uint32_t recycledAllocations = 0;

    uint32_t allocationsByType[static_cast<size_t>(DescriptorType::Count)] = {0};
    uint32_t peakUsageByType[static_cast<size_t>(DescriptorType::Count)] = {0};

    uint32_t currentCapacity[static_cast<size_t>(DescriptorType::Count)] = {0};
    uint32_t usedCapacity[static_cast<size_t>(DescriptorType::Count)] = {0};

    uint32_t poolHits = 0;
    uint32_t poolMisses = 0;
    
    float GetRecycleRate() const {
        if (recycledAllocations + activeAllocations == 0) return 0.0f;
        return static_cast<float>(recycledAllocations) / (recycledAllocations + activeAllocations);
    }
};

/**
 * Dynamic descriptor pool manager
 */
class DynamicDescriptorPoolManager {
public:
    /**
     * Get singleton instance
     */
    static DynamicDescriptorPoolManager& Instance() {
        static DynamicDescriptorPoolManager instance;
        return instance;
    }
    
    /**
     * Initialize the manager
     * @param device Vulkan device
     * @param config Configuration
     * @return true if successful
     */
    bool Initialize(VkDevice device, const DynamicDescriptorPoolConfig& config = DynamicDescriptorPoolConfig());
    
    /**
     * Destroy all pools
     */
    void Destroy();
    
    /**
     * Allocate a descriptor set
     * @param layout Descriptor set layout
     * @param descriptorTypes Types of descriptors needed
     * @param count Number of descriptors
     * @param currentFrame Current frame index
     * @return Allocation info
     */
    DescriptorAllocation AllocateDescriptorSet(
        VkDescriptorSetLayout layout,
        const DescriptorType* descriptorTypes,
        uint32_t count,
        uint64_t currentFrame
    );
    
    /**
     * Free a descriptor set (marks for recycling)
     * @param allocation Allocation to free
     * @param currentFrame Current frame index
     */
    void FreeDescriptorSet(DescriptorAllocation& allocation, uint64_t currentFrame);
    
    /**
     * Garbage collect old allocations
     * @param currentFrame Current frame index
     */
    void GarbageCollect(uint64_t currentFrame);
    
    /**
     * Mark allocation as used
     * @param allocation Allocation to touch
     * @param currentFrame Current frame index
     */
    void TouchAllocation(DescriptorAllocation& allocation, uint64_t currentFrame);
    
    /**
     * Get statistics
     */
    const DescriptorPoolStats& GetStats() const { return stats_; }
    
    /**
     * Get configuration
     */
    const DynamicDescriptorPoolConfig& GetConfig() const { return config_; }
    
    /**
     * Print statistics to console
     */
    void PrintStats() const;
    
    /**
     * Check if initialized
     */
    bool IsInitialized() const { return initialized_; }
    
private:
    DynamicDescriptorPoolManager() = default;
    ~DynamicDescriptorPoolManager() = default;

    DynamicDescriptorPoolManager(const DynamicDescriptorPoolManager&) = delete;
    DynamicDescriptorPoolManager& operator=(const DynamicDescriptorPoolManager&) = delete;
    
    /**
     * Convert to Vulkan descriptor type
     */
    VkDescriptorType ConvertToVulkanType(DescriptorType type) const;
    
    /**
     * Create a new descriptor pool
     */
    VkDescriptorPool CreateNewPool(uint32_t capacityMultiplier = 1);
    
    /**
     * Find available set in pool
     */
    bool FindAvailableSetInPool(
        VkDescriptorSetLayout layout,
        const DescriptorType* types,
        uint32_t count,
        DescriptorAllocation& outAllocation
    );
    
    /**
     * 
     */
    bool GetFromRecycleList(
        VkDescriptorSetLayout layout,
        DescriptorAllocation& outAllocation,
        uint64_t currentFrame
    );

    mutable std::mutex mutex_;
    VkDevice device_ = VK_NULL_HANDLE;
    DynamicDescriptorPoolConfig config_;
    DescriptorPoolStats stats_;

    std::vector<VkDescriptorPool> activePools_;
    
    // Recycle lists for deferred deallocation
    std::unordered_map<VkDescriptorSetLayout, std::vector<DescriptorAllocation>> recycleLists_;

    std::vector<DescriptorAllocation> activeAllocations_;
    
    bool initialized_ = false;
};

} // namespace descriptor
} // namespace framegen
