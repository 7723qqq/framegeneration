# 帧同步器

## AsyncFrameSync

三缓冲帧同步，实现 GL 和 VK 的异步渲染。

### 类结构

```cpp
class AsyncFrameSync {
public:
    AsyncFrameSync(std::shared_ptr<VulkanBackend> backend);
    ~AsyncFrameSync();

    bool initialize(uint32_t width, uint32_t height, VkFormat format);
    void shutdown();

    // 获取缓冲
    struct SyncFrame {
        VkImage         image;
        VkSemaphore     renderCompleteSem;
        VkSemaphore     fsrCompleteSem;
        uint32_t        frameIndex;
        bool            isGenerated;  // 是否是生成的帧
    };

    SyncFrame getAvailableFrame();

    // 提交帧
    void submitOriginalFrame(
        VkImage image,
        uint64_t waitValue,
        uint64_t signalValue
    );

    void submitGeneratedFrame(
        VkImage image,
        uint64_t waitValue,
        uint64_t signalValue
    );

    // 同步控制
    uint64_t getCurrentFrameIndex() const { return currentFrameIndex_.load(); }
    uint64_t getPresentedFrameIndex() const { return presentedFrameIndex_.load(); }

    void waitForFrame(uint64_t frameIndex);
    void setEnabled(bool enabled);

private:
    // 三缓冲结构
    static constexpr size_t NUM_BUFFERS = 3;

    struct BufferSlot {
        VkImage         image = VK_NULL_HANDLE;
        VkDeviceMemory   memory = VK_NULL_HANDLE;
        VkSemaphore     renderSem = VK_NULL_HANDLE;
        VkSemaphore     fsrSem = VK_NULL_HANDLE;
        VkFence         fence = VK_NULL_HANDLE;
        bool            inUse = false;
        bool            isGenerated = false;
        uint64_t        frameIndex = 0;
    };

    BufferSlot       buffers_[NUM_BUFFERS];
    size_t           currentBuffer_ = 0;
    size_t           nextBuffer_ = 1;

    std::shared_ptr<VulkanBackend> backend_;

    // Timeline Semaphore
    VkSemaphore      timelineSemaphore_ = VK_NULL_HANDLE;
    std::atomic<uint64_t> timelineValue_{0};
    std::atomic<uint64_t> currentFrameIndex_{0};
    std::atomic<uint64_t> presentedFrameIndex_{0};

    bool             enabled_ = true;
    std::mutex       mutex_;
    std::condition_variable cv_;
};
```

---

## TimelineSemaphoreHelper

Timeline Semaphore 辅助类。

```cpp
class TimelineSemaphoreHelper {
public:
    TimelineSemaphoreHelper(VkDevice device, VkSemaphore semaphore);

    uint64_t getCurrentValue();
    uint64_t getCompletedValue();

    bool wait(uint64_t waitValue, uint64_t timeoutNs);
    bool signal(uint64_t signalValue);

private:
    VkDevice   device_;
    VkSemaphore semaphore_;
};
```
