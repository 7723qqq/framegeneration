# 命令缓冲池

## CommandBufferPool

高效管理 Vulkan 命令缓冲的池化分配器。

### 类结构

```cpp
class CommandBufferPool {
public:
    CommandBufferPool(
        VkDevice device,
        uint32_t queueFamily,
        VkCommandPoolCreateFlags flags = 0
    );
    ~CommandBufferPool();

    // 不可拷贝
    CommandBufferPool(const CommandBufferPool&) = delete;
    CommandBufferPool& operator=(const CommandBufferPool&) = delete;

    // 不可移动
    CommandBufferPool(CommandBufferPool&&) = delete;
    CommandBufferPool& operator=(CommandBufferPool&&) = delete;

    // 获取命令缓冲
    VkCommandBuffer acquire();
    void release(VkCommandBuffer buffer);

    // 重置
    void reset();

    // 批量获取
    std::vector<VkCommandBuffer> acquireMultiple(size_t count);

private:
    VkDevice         device_;
    VkCommandPool    pool_;
    uint32_t         queueFamily_;
    std::vector<VkCommandBuffer> availableBuffers_;
    std::mutex       mutex_;
};
```

---

## OneTimeCommandBuffer

用于一次性命令的 RAII 包装器。

### 类结构

```cpp
class OneTimeCommandBuffer {
public:
    explicit OneTimeCommandBuffer(VkDevice device, VkCommandPool pool);
    ~OneTimeCommandBuffer();

    VkCommandBuffer get() const { return commandBuffer_; }
    VkCommandBuffer* operator&() { return &commandBuffer_; }

    bool begin();
    bool end();
    bool submitAndWait(VkQueue queue);

private:
    VkDevice         device_;
    VkCommandPool    pool_;
    VkCommandBuffer  commandBuffer_;
    bool             began_ = false;
    bool             ended_ = false;
};
```

---

### 使用示例

```cpp
// 方式1: 自动管理
{
    OneTimeCommandBuffer cmd(device, pool);
    cmd.begin();
    // ... 录制命令 ...
    cmd.end();
    cmd.submitAndWait(queue);
}

// 方式2: 手动获取/释放
VkCommandBuffer cmd = pool.acquire();
// ... 使用命令缓冲 ...
pool.release(cmd);
```
