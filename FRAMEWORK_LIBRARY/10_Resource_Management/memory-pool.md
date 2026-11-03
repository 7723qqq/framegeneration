# 内存池

## MemoryPool

内存池化管理，减少频繁的小内存分配。

### 类结构

```cpp
// 内存块
struct MemoryBlock {
    VkDeviceMemory   memory;
    VkMemoryPropertyFlags properties;
    size_t           size;
    size_t           offset;
    void*            mappedPtr;  // 如果可映射
    bool             isFree;
    uint32_t         memoryTypeIndex;
    MemoryBlock*     next;
};

// 内存池
class MemoryPool {
public:
    MemoryPool(
        VkDevice device,
        uint32_t memoryTypeIndex,
        VkMemoryPropertyFlags properties,
        size_t blockSize
    );
    ~MemoryPool();

    // 分配
    bool allocate(size_t size, size_t alignment, MemoryBlock** outBlock);

    // 释放
    void free(MemoryBlock* block);

    // 同步
    void waitIdle();

    // 统计
    size_t getTotalSize() const { return totalSize_; }
    size_t getAllocatedSize() const { return allocatedSize_; }
    size_t getFreeSize() const { return totalSize_ - allocatedSize_; }

private:
    VkDevice         device_;
    uint32_t         memoryTypeIndex_;
    VkMemoryPropertyFlags properties_;
    size_t           blockSize_;
    size_t           totalSize_;
    size_t           allocatedSize_;

    std::vector<MemoryBlock*> blocks_;
    std::mutex       mutex_;
};
```

---

## DedicatedMemoryAllocator

专用内存分配器，用于大块内存分配。

```cpp
class DedicatedMemoryAllocator {
public:
    DedicatedMemoryAllocator(VkDevice device);
    ~DedicatedMemoryAllocator();

    bool allocateForImage(
        VkImage image,
        VkMemoryPropertyFlags properties,
        VkDeviceMemory* outMemory,
        void** outMappedPtr = nullptr
    );

    bool allocateForBuffer(
        VkBuffer buffer,
        VkMemoryPropertyFlags properties,
        VkDeviceMemory* outMemory,
        void** outMappedPtr = nullptr
    );

    void free(VkDeviceMemory memory);

    // 统计
    size_t getTotalAllocatedBytes() const;

private:
    VkDevice device_;
    std::mutex mutex_;
    size_t totalAllocatedBytes_ = 0;
};
```
