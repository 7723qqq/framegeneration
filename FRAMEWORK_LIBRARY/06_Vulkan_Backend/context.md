# Vulkan 上下文

## VulkanContext

封装 Vulkan 实例、物理设备和逻辑设备。

### 类结构

```cpp
class VulkanContext {
public:
    VulkanContext();
    ~VulkanContext();

    // ===== Getters =====
    VkInstance       instance() const { return instance_; }
    VkPhysicalDevice physicalDevice() const { return physicalDevice_; }
    VkDevice         device() const { return device_; }
    VkQueue          graphicsQueue() const { return graphicsQueue_; }
    VkQueue          computeQueue() const { return computeQueue_; }
    uint32_t         graphicsQueueFamily() const { return graphicsQueueFamily_; }
    uint32_t         computeQueueFamily() const { return computeQueueFamily_; }

    const VkPhysicalDeviceProperties& deviceProperties() const { return deviceProperties_; }
    const VkPhysicalDeviceMemoryProperties& memoryProperties() const { return memoryProperties_; }
    const VkPhysicalDeviceFeatures& deviceFeatures() const { return deviceFeatures_; }

    bool hasTimelineSemaphoreSupport() const { return timelineSemaphoreSupport_; }
    bool hasExternalMemorySupport() const { return externalMemorySupport_; }
    bool hasDedicatedAllocationSupport() const { return dedicatedAllocationSupport_; }

private:
    VkInstance       instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice         device_ = VK_NULL_HANDLE;
    VkQueue          graphicsQueue_ = VK_NULL_HANDLE;
    VkQueue          computeQueue_ = VK_NULL_HANDLE;
    uint32_t         graphicsQueueFamily_ = 0;
    uint32_t         computeQueueFamily_ = 0;

    VkPhysicalDeviceProperties deviceProperties_;
    VkPhysicalDeviceMemoryProperties memoryProperties_;
    VkPhysicalDeviceFeatures deviceFeatures_;

    bool timelineSemaphoreSupport_ = false;
    bool externalMemorySupport_ = false;
    bool dedicatedAllocationSupport_ = false;
};
```

---

## VulkanBackend 实现

### 类结构

```cpp
class VulkanBackend : public IRenderBackend {
public:
    VulkanBackend();
    ~VulkanBackend() override;

    // 生命周期
    bool initialize(const FsrConfiguration& config) override;
    void shutdown() override;

    // 资源管理
    bool createImage(...) override;
    void destroyImage(VkImage image, VkDeviceMemory memory) override;
    bool createBuffer(...) override;
    void destroyBuffer(VkBuffer buffer, VkDeviceMemory memory) override;

    // 导入/导出
    bool importGLTexture(...) override;
    bool exportToGL(...) override;

    // 命令
    bool beginCommandBuffer(VkCommandBuffer buffer) override;
    bool endCommandBuffer(VkCommandBuffer buffer) override;
    bool submitCommandBuffer(...) override;

    // 同步
    bool createSemaphore(...) override;
    bool createFence(...) override;
    bool waitForFence(VkFence fence, uint64_t timeoutNs) override;
    void resetFence(VkFence fence) override;

    // 布局转换
    bool transitionImageLayout(...) override;

    // 信息
    RenderBackendType getType() const override { return RenderBackendType::VULKAN; }
    RenderBackendCapabilities getCapabilities() const override { return capabilities_; }
    VkDevice getDevice() const override { return device_; }
    VkPhysicalDevice getPhysicalDevice() const override { return physicalDevice_; }
    VkInstance getInstance() const override { return instance_; }

private:
    VkInstance       instance_;
    VkPhysicalDevice physicalDevice_;
    VkDevice         device_;
    VkQueue          graphicsQueue_;
    VkQueue          computeQueue_;
    uint32_t         graphicsQueueFamily_;
    uint32_t         computeQueueFamily_;

    RenderBackendCapabilities capabilities_;
    VkCommandPool    graphicsCommandPool_;
    VkCommandPool    computeCommandPool_;
    VkSemaphore       timelineSemaphore_;
    std::atomic<uint64_t> timelineValue_{0};

    std::unique_ptr<GLVKResourceMapper> glVkMapper_;
    VkPhysicalDeviceMemoryProperties memoryProperties_;
};
```

---

### 初始化流程

```
createInstance()
    ↓
selectPhysicalDevice()
    ↓
createLogicalDevice()
    ↓
queryCapabilities()
    ↓
createCommandPools()
    ↓
createTimelineSemaphore()
```
