# FSR2 时域上采样

## FSR2TemporalUpscale

实现 FSR2 的时域上采样功能。

### 类结构

```cpp
class FSR2TemporalUpscale {
public:
    FSR2TemporalUpscale(
        std::shared_ptr<VulkanBackend> backend,
        const FsrConfiguration& config
    );
    ~FSR2TemporalUpscale();

    bool initialize();
    void shutdown();

    // 帧处理
    bool processFrame(
        const FsrFrameData& input,
        FsrFrameData& output,
        const Fsr2CommonParams& common,
        const Fsr2LockParams* lock = nullptr
    );

    // 重置 (场景切换时调用)
    void reset();

    // 更新配置
    void updateConfig(const FsrConfiguration& config);

private:
    bool createPipelines();
    bool createDescriptorSets();
    bool createHistoryBuffers();
    bool updateHistory();

    // 成员
    std::shared_ptr<VulkanBackend> backend_;
    FsrConfiguration config_;

    uint32_t inputWidth_ = 0;
    uint32_t inputHeight_ = 0;
    uint32_t outputWidth_ = 0;
    uint32_t outputHeight_ = 0;

    // 资源
    VkImage        historyImage_ = VK_NULL_HANDLE;
    VkDeviceMemory historyMemory_ = VK_NULL_HANDLE;

    VkImage        reactiveImage_ = VK_NULL_HANDLE;
    VkDeviceMemory reactiveMemory_ = VK_NULL_HANDLE;

    VkImage        downscaledImage_ = VK_NULL_HANDLE;
    VkDeviceMemory downscaledMemory_ = VK_NULL_HANDLE;

    // 管线
    VkPipeline        preparePipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout  prepareLayout_ = VK_NULL_HANDLE;

    VkPipeline        computePipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout  computeLayout_ = VK_NULL_HANDLE;

    VkPipeline        resolvePipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout  resolveLayout_ = VK_NULL_HANDLE;

    // 描述符
    VkDescriptorSetLayout  descriptorSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool       descriptorPool_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> descriptorSets_;

    // 采样器
    VkSampler         linearSampler_ = VK_NULL_HANDLE;
    VkSampler         clampSampler_ = VK_NULL_HANDLE;

    // 命令缓冲
    VkCommandBuffer   commandBuffer_ = VK_NULL_HANDLE;

    std::atomic<bool> initialized_ = false;
};
```

---

## 参数结构

### Fsr2CommonParams

```cpp
struct Fsr2CommonParams {
    float   c0[4];   // 比例 (1/w, 1/h, w, h)
    float   c1[4];   // 比例 (1/ow, 1/oh, ow, oh)
    float   c2[4];   // (0.5*w, 0.5*h, ...) 用于 LANCZOS
    float   c3[4];   // HDR 相关参数
};
```

### Fsr2LockParams

```cpp
struct Fsr2LockParams {
    float   c0[4];   // 锁定输入 UV
    float   c1[4];   // 锁定输出 UV
    float   c2[4];   // 锁定半径
};
```
