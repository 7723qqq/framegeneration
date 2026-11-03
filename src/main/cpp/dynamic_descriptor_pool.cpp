#include "dynamic_descriptor_pool.h"
#include "fsr3_logging.h"
#include <algorithm>
#include <cstring>
#include <cmath>

namespace framegen {
namespace descriptor {

bool DynamicDescriptorPoolManager::Initialize(VkDevice device, const DynamicDescriptorPoolConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_) {
        LOG_WARNING("");
        return true;
    }
    
    device_ = device;
    config_ = config;

    VkDescriptorPool initialPool = CreateNewPool(1);
    if (initialPool != VK_NULL_HANDLE) {
        activePools_.push_back(initialPool);
    }
    
    LOG_INFO("Initializing descriptor pool");
    LOG_INFO("  Capacities - UBO=%u, SSBO=%u, Sampler=%u, Storage=%u, Uniform=%u",
             config_.initialCapacity[static_cast<size_t>(DescriptorType::UniformBuffer)],
             config_.initialCapacity[static_cast<size_t>(DescriptorType::StorageBuffer)],
             config_.initialCapacity[static_cast<size_t>(DescriptorType::CombinedImageSampler)],
             config_.initialCapacity[static_cast<size_t>(DescriptorType::StorageImage)],
             config_.initialCapacity[static_cast<size_t>(DescriptorType::Sampler)]);
    
    initialized_ = true;
    return true;
}

void DynamicDescriptorPoolManager::Destroy() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!initialized_) return;
    
    LOG_INFO("Destroying descriptor pool");

    for (VkDescriptorPool pool : activePools_) {
        if (pool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device_, pool, nullptr);
        }
    }
    activePools_.clear();

    recycleLists_.clear();
    activeAllocations_.clear();
    
    stats_ = DescriptorPoolStats();
    initialized_ = false;
    
    PrintStats();
}

DescriptorAllocation 
DynamicDescriptorPoolManager::AllocateDescriptorSet(
    VkDescriptorSetLayout layout,
    const DescriptorType* descriptorTypes,
    uint32_t count,
    uint64_t currentFrame
) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    DescriptorAllocation allocation;
    
    if (!initialized_) {
        LOG_ERROR("Pool not initialized");
        return allocation;
    }
    
    if (config_.enableRecycling && GetFromRecycleList(layout, allocation, currentFrame)) {
        allocation.useCount++;
        allocation.lastUsedFrame = currentFrame;
        
        stats_.activeAllocations++;
        stats_.poolHits++;
        
        LOG_DEBUG("Reused from recycle list");
        
        return allocation;
    }
    
    if (FindAvailableSetInPool(layout, descriptorTypes, count, allocation)) {
        allocation.allocationFrame = currentFrame;
        allocation.lastUsedFrame = currentFrame;
        allocation.useCount = 1;
        allocation.isValid = true;
        
        activeAllocations_.push_back(allocation);
        stats_.activeAllocations++;
        stats_.poolHits++;
        
        LOG_DEBUG("[OK] Allocated from pool");
        
        return allocation;
    }
    
    stats_.poolMisses++;
    
    uint32_t capacityMultiplier = 1;
    if (!activePools_.empty()) {

        capacityMultiplier = static_cast<uint32_t>(
            std::ceil(static_cast<float>(count) / config_.initialCapacity[0])
        );
    }
    
    VkDescriptorPool newPool = CreateNewPool(capacityMultiplier);
    if (newPool == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to create new pool");
        return allocation;
    }
    
    activePools_.push_back(newPool);
    stats_.totalPools++;

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = newPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &layout;
    
    VkResult result = vkAllocateDescriptorSets(device_, &allocInfo, &allocation.set);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Allocation failed: %d", result);
        return allocation;
    }
    
    allocation.pool = newPool;
    allocation.allocationFrame = currentFrame;
    allocation.lastUsedFrame = currentFrame;
    allocation.useCount = 1;
    allocation.isValid = true;
    
    activeAllocations_.push_back(allocation);
    stats_.activeAllocations++;

    for (uint32_t i = 0; i < count; i++) {
        size_t typeIndex = static_cast<size_t>(descriptorTypes[i]);
        stats_.allocationsByType[typeIndex]++;
        stats_.peakUsageByType[typeIndex] = std::max(
            stats_.peakUsageByType[typeIndex],
            stats_.allocationsByType[typeIndex]
        );
    }
    
    LOG_INFO("[NEW] Created new pool (multiplier: %u)", capacityMultiplier);
    
    return allocation;
}

void DynamicDescriptorPoolManager::FreeDescriptorSet(
    DescriptorAllocation& allocation, 
    uint64_t currentFrame
) {
    (void)currentFrame;  // unused when recycling is disabled
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!allocation.isValid || allocation.set == VK_NULL_HANDLE) {
        return;
    }
    
    if (config_.enableRecycling) {
        recycleLists_[allocation.layout].push_back(allocation);
        
        stats_.recycledAllocations++;
        stats_.activeAllocations--;
        
        LOG_DEBUG("Recycle descriptor set");
    } else {
        vkFreeDescriptorSets(device_, allocation.pool, 1, &allocation.set);
        stats_.activeAllocations--;
    }
    
    allocation.isValid = false;
    allocation.set = VK_NULL_HANDLE;
}

void DynamicDescriptorPoolManager::GarbageCollect(uint64_t currentFrame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!config_.enableRecycling) return;
    
    uint32_t recycledCount = 0;

    for (auto& pair : recycleLists_) {
        auto& list = pair.second;

        list.erase(
            std::remove_if(list.begin(), list.end(),
                [this, currentFrame, &recycledCount](const DescriptorAllocation& alloc) {
                    if (alloc.IsRecyclable(currentFrame, config_.recycleDelayFrames)) {
                        vkFreeDescriptorSets(device_, alloc.pool, 1, 
                                           const_cast<VkDescriptorSet*>(&alloc.set));
                        recycledCount++;
                        return true;
                    }
                    return false;
                }),
            list.end()
        );
    }
    
    if (recycledCount > 0) {
        LOG_INFO("Recycled: %u sets", recycledCount);
    }
}

void DynamicDescriptorPoolManager::TouchAllocation(
    DescriptorAllocation& allocation, 
    uint64_t currentFrame
) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (allocation.isValid) {
        allocation.lastUsedFrame = currentFrame;
        allocation.useCount++;
    }
}

void DynamicDescriptorPoolManager::PrintStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    LOG_INFO("=== Descriptor Pool Stats ===");
    LOG_INFO("   Total Pools: %u", stats_.totalPools);
    LOG_INFO("   Active Allocations: %u", stats_.activeAllocations);
    LOG_INFO("   Recycled Allocations: %u", stats_.recycledAllocations);
    LOG_INFO("   Recycle Rate: %.1f%%", stats_.GetRecycleRate() * 100.0f);
    
    const char* typeNames[] = {"UBO", "SSBO", "Sampler", "Storage", "Uniform"};
    for (size_t i = 0; i < static_cast<size_t>(DescriptorType::Count); i++) {
        LOG_INFO("   %s: alloc=%u, peak=%u", 
                 typeNames[i], 
                 stats_.allocationsByType[i],
                 stats_.peakUsageByType[i]);
    }
}

VkDescriptorType DynamicDescriptorPoolManager::ConvertToVulkanType(DescriptorType type) const {
    switch (type) {
        case DescriptorType::UniformBuffer:
            return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        case DescriptorType::StorageBuffer:
            return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        case DescriptorType::CombinedImageSampler:
            return VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        case DescriptorType::StorageImage:
            return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        case DescriptorType::Sampler:
            return VK_DESCRIPTOR_TYPE_SAMPLER;
        default:
            return VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }
}

VkDescriptorPool DynamicDescriptorPoolManager::CreateNewPool(uint32_t capacityMultiplier) {

    std::vector<VkDescriptorPoolSize> poolSizes;
    
    for (size_t i = 0; i < static_cast<size_t>(DescriptorType::Count); i++) {
        uint32_t capacity = config_.initialCapacity[i] * capacityMultiplier;

        if (stats_.currentCapacity[i] + capacity > config_.maxCapacity[i]) {
            capacity = config_.maxCapacity[i] - stats_.currentCapacity[i];
            if (capacity == 0) continue;  // 
        }
        
        VkDescriptorPoolSize poolSize = {};
        poolSize.type = ConvertToVulkanType(static_cast<DescriptorType>(i));
        poolSize.descriptorCount = capacity;
        
        poolSizes.push_back(poolSize);
        stats_.currentCapacity[i] += capacity;
    }
    
    if (poolSizes.empty()) {
        LOG_ERROR("No pool sizes configured");
        return VK_NULL_HANDLE;
    }
    
    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    uint32_t totalDescriptors = 0;
    for (const auto& ps : poolSizes) {
        totalDescriptors += ps.descriptorCount;
    }
    poolInfo.maxSets = std::max(totalDescriptors, 1u);
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkResult result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &pool);
    
    if (result != VK_SUCCESS) {
        LOG_ERROR("Create pool failed: %d", result);
        return VK_NULL_HANDLE;
    }
    
    return pool;
}

bool DynamicDescriptorPoolManager::FindAvailableSetInPool(
    VkDescriptorSetLayout layout,
    const DescriptorType* types,
    uint32_t count,
    DescriptorAllocation& outAllocation
) {

    for (VkDescriptorPool pool : activePools_) {
        VkDescriptorSetAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = pool;
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = &layout;
        
        VkResult result = vkAllocateDescriptorSets(device_, &allocInfo, &outAllocation.set);
        
        if (result == VK_SUCCESS) {
            outAllocation.pool = pool;
            outAllocation.isValid = true;
            return true;
        }
        
        if (result == VK_ERROR_OUT_OF_POOL_MEMORY || result == VK_ERROR_FRAGMENTED_POOL) {
            continue;
        }
        
        break;
    }
    
    return false;
}

bool DynamicDescriptorPoolManager::GetFromRecycleList(
    VkDescriptorSetLayout layout,
    DescriptorAllocation& outAllocation,
    uint64_t currentFrame
) {
    auto it = recycleLists_.find(layout);
    if (it == recycleLists_.end() || it->second.empty()) {
        return false;
    }

    auto& list = it->second;

    for (auto allocIt = list.begin(); allocIt != list.end(); ++allocIt) {
        if (allocIt->isValid && allocIt->IsRecyclable(currentFrame, config_.recycleDelayFrames)) {
            outAllocation = *allocIt;
            list.erase(allocIt);
            return true;
        }
    }

    return false;
}

} // namespace descriptor
} // namespace framegen
