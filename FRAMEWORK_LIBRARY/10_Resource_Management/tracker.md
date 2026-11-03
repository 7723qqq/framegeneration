# 资源追踪器

## ResourceTracker

追踪所有 Vulkan 资源的使用情况，用于调试内存泄漏。

### 类结构

```cpp
class ResourceTracker {
public:
    enum class ResourceType {
        IMAGE,
        BUFFER,
        MEMORY,
        SEMAPHORE,
        FENCE,
        PIPELINE,
        SHADER_MODULE,
        DESCRIPTOR_SET
    };

    struct ResourceInfo {
        uint64_t        id;
        ResourceType    type;
        void*           handle;
        size_t          size;
        const char*     tag;        // 用于调试的标签
        const char*     allocator;   // 分配者
        uint64_t        createFrame;
        uint64_t        lastUsedFrame;
        uint64_t        destroyFrame;
        bool            isExternal;  // 是否是外部导入的
    };

    // 注册资源
    uint64_t registerImage(VkImage image, size_t size, const char* tag = nullptr);
    uint64_t registerBuffer(VkBuffer buffer, size_t size, const char* tag = nullptr);
    uint64_t registerMemory(VkDeviceMemory memory, size_t size, const char* tag = nullptr);

    // 查询资源
    const ResourceInfo* getInfo(uint64_t id) const;
    size_t getTotalAllocatedSize() const;
    size_t getTotalExternalSize() const;

    // 帧更新
    void onFrameComplete(uint64_t frameIndex);

    // 报告
    void printLiveResources() const;
    void printMemoryUsage() const;

private:
    std::unordered_map<uint64_t, ResourceInfo> resources_;
    std::atomic<uint64_t> nextId_{1};

    size_t totalAllocatedBytes_ = 0;
    size_t totalExternalBytes_ = 0;

    mutable std::mutex mutex_;
};
```
