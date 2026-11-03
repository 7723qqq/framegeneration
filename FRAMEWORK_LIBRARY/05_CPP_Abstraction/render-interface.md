# 渲染后端接口

## IRenderBackend

渲染后端的抽象接口。

### 接口定义

```cpp
class IRenderBackend {
public:
    virtual ~IRenderBackend() = default;

    // ===== 生命周期 =====
    virtual bool initialize(const FsrConfiguration& config) = 0;
    virtual void shutdown() = 0;

    // ===== 资源管理 =====
    virtual bool createImage(
        uint32_t width,
        uint32_t height,
        VkFormat format,
        VkImageUsageFlags usage,
        VkImageLayout initialLayout,
        VkImage* outImage,
        VkDeviceMemory* outMemory
    ) = 0;

    virtual void destroyImage(VkImage image, VkDeviceMemory memory) = 0;

    virtual bool createBuffer(
        VkDeviceSize size,
        VkBufferUsageFlags usage,
        VkBuffer* outBuffer,
        VkDeviceMemory* outMemory
    ) = 0;

    virtual void destroyBuffer(VkBuffer buffer, VkDeviceMemory memory) = 0;

    // ===== 导入/导出 (GL-VK 互操作) =====
    virtual bool importGLTexture(
        GLuint glTexture,
        VkImage* outImage,
        VkDeviceMemory* outMemory,
        VkImageLayout* outLayout
    ) = 0;

    virtual bool exportToGL(
        VkImage vkImage,
        GLuint* outGlTexture
    ) = 0;

    // ===== 命令执行 =====
    virtual bool beginCommandBuffer(VkCommandBuffer buffer) = 0;
    virtual bool endCommandBuffer(VkCommandBuffer buffer) = 0;
    virtual bool submitCommandBuffer(
        VkCommandBuffer buffer,
        VkSemaphore waitSemaphore,
        VkSemaphore signalSemaphore,
        VkFence fence
    ) = 0;

    // ===== 同步 =====
    virtual bool createSemaphore(
        VkSemaphore* outSemaphore,
        uint64_t initialValue = 0
    ) = 0;

    virtual bool createFence(VkFence* outFence, bool signaled = false) = 0;
    virtual bool waitForFence(VkFence fence, uint64_t timeoutNs) = 0;
    virtual void resetFence(VkFence fence) = 0;

    // ===== 布局转换 =====
    virtual bool transitionImageLayout(
        VkCommandBuffer cmdBuffer,
        VkImage image,
        VkImageLayout oldLayout,
        VkImageLayout newLayout,
        VkPipelineStageFlags srcStage,
        VkPipelineStageFlags dstStage
    ) = 0;

    // ===== 信息查询 =====
    virtual RenderBackendType getType() const = 0;
    virtual RenderBackendCapabilities getCapabilities() const = 0;
    virtual VkDevice getDevice() const = 0;
    virtual VkPhysicalDevice getPhysicalDevice() const = 0;
    virtual VkInstance getInstance() const = 0;
};
```

---

## 后端能力

```cpp
struct RenderBackendCapabilities {
    bool supportsExternalMemory       : 1;
    bool supportsTimelineSemaphore    : 1;
    bool supportsDedicatedAllocation  : 1;
    bool supportsCooperativeMatrix    : 1;
    bool supportsDeviceGeneratedCommands : 1;
    bool supportsASyncCompute         : 1;
    uint32_t maxSamplerLodBias;
    uint32_t maxComputeWorkgroupSize[3];
    uint64_t timestampPeriod;
};
```
