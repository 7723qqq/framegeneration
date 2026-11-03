#pragma once

#include <vulkan/vulkan.h>
#include <vector>
#include <queue>
#include <map>
#include <mutex>
#include <unordered_map>
#include <memory>
#include <algorithm>

namespace FSR3 {

class BufferPool {
public:
    struct BufferInfo {
        VkBuffer buffer;
        VkDeviceMemory memory;
        VkDeviceSize size;
        uint64_t lastUsedFrame;
        bool inUse;
    };

    BufferPool(VkDevice device, uint32_t memoryTypeIndex, VkBufferUsageFlags usage);
    ~BufferPool();

    BufferInfo* AcquireBuffer(VkDeviceSize minSize);

    void ReleaseBuffer(BufferInfo* buffer);

    void CleanupUnused(uint64_t currentFrame, uint64_t maxAge);

    struct Stats {
        size_t totalBuffers;
        size_t inUseBuffers;
        size_t availableBuffers;
        VkDeviceSize totalMemory;
        size_t cacheHits;
        size_t cacheMisses;
        size_t allocations;
    };
    Stats GetStats() const;

private:
    VkDevice device_;
    uint32_t memoryTypeIndex_;
    VkBufferUsageFlags usage_;
    std::vector<std::unique_ptr<BufferInfo>> buffers_;
    std::map<VkDeviceSize, BufferInfo*> availableBuffersBySize_;
    mutable std::mutex mutex_;
    VkDeviceMemory AllocateMemory(VkDeviceSize size);
    BufferInfo* CreateBuffer(VkDeviceSize size);
    void cleanupUnusedLocked(uint64_t currentFrame, uint64_t maxAge);

    mutable Stats stats_{};
};

class StagingBufferPool {
public:
    explicit StagingBufferPool(VkDevice device);
    ~StagingBufferPool();

    bool Initialize(VkPhysicalDevice physicalDevice);

    VkBuffer AcquireStagingBuffer(VkDeviceSize size, VkDeviceMemory* outMemory);

    void ReleaseStagingBuffer(VkBuffer buffer);

    void UpdateFrame(uint64_t frameNumber);

    void Cleanup();

    struct Stats {
        size_t totalBuffers;
        size_t inUseBuffers;
        size_t cacheHits;
        size_t cacheMisses;
        size_t allocations;
    };
    Stats GetStats() const;

private:
    struct StagingBuffer {
        VkBuffer buffer;
        VkDeviceMemory memory;
        VkDeviceSize size;
        uint64_t releaseFrame;
        bool inUse;
    };

    VkDevice device_;
    uint32_t memoryTypeIndex_ = UINT32_MAX;
    VkDeviceSize minBufferSize_ = 4 * 1024 * 1024;
    std::vector<std::unique_ptr<StagingBuffer>> buffers_;
    std::unordered_map<VkBuffer, size_t> bufferLookup_;
    std::map<VkDeviceSize, StagingBuffer*> availableBuffersBySize_;
    mutable std::mutex mutex_;
    uint64_t currentFrame_ = 0;
    static constexpr uint64_t BUFFER_RELEASE_DELAY = 3;

    mutable Stats stats_{};
};

class CommandBufferPool {
public:
    CommandBufferPool(VkDevice device, uint32_t queueFamilyIndex);
    ~CommandBufferPool();

    bool Initialize(uint32_t bufferCount = 16);

    VkCommandBuffer AcquireCommandBuffer();

    void SubmitAndRelease(VkCommandBuffer cmdBuffer, VkQueue queue, VkFence fence = VK_NULL_HANDLE);

    void ResetPool();

private:
    VkDevice device_;
    VkCommandPool commandPool_;
    uint32_t queueFamilyIndex_;
    std::vector<VkCommandBuffer> availableBuffers_;
    std::vector<VkCommandBuffer> inUseBuffers_;
    mutable std::mutex mutex_;
};

class MemoryPoolManager {
public:
    static MemoryPoolManager& GetInstance();

    bool Initialize(VkDevice device, VkPhysicalDevice physicalDevice);

    StagingBufferPool* GetStagingBufferPool() { return stagingPool_.get(); }
    CommandBufferPool* GetCommandBufferPool() { return commandPool_.get(); }

    void UpdateFrame(uint64_t frameNumber);

    void Cleanup();

private:
    MemoryPoolManager() = default;
    ~MemoryPoolManager() = default;
    VkDevice device_ = VK_NULL_HANDLE;
    std::unique_ptr<StagingBufferPool> stagingPool_;
    std::unique_ptr<CommandBufferPool> commandPool_;
};

}
