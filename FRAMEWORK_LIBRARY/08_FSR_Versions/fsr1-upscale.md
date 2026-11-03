# FSR1 上采样器

## FSR1Upscaler

实现 FSR1 的 EASU (Edge-Adaptive Spatial Upsampling) 和 RCAS (Robust Contrast-Adaptive Sharpening)。

### 类结构

```cpp
class FSR1Upscaler {
public:
    FSR1Upscaler(
        std::shared_ptr<VulkanBackend> backend,
        const FsrConfiguration& config
    );
    ~FSR1Upscaler();

    // 初始化
    bool initialize();
    void shutdown();

    // 处理
    bool processFrame(
        VkImage inputImage,
        VkImage outputImage,
        float sharpness
    );

    // 信息
    uint32_t getOutputWidth() const { return outputWidth_; }
    uint32_t getOutputHeight() const { return outputHeight_; }

private:
    // EASU
    bool createEASUPipeline();
    bool runEASU(VkCommandBuffer cmd, VkImage input, VkImage output);

    // RCAS
    bool createRCASPipeline();
    bool runRCAS(VkCommandBuffer cmd, VkImage input, VkImage output, float sharpness);

    // 辅助
    bool createConstBuffers();
    bool createSamplers();
    bool createDescriptorSet();

    // 成员
    std::shared_ptr<VulkanBackend> backend_;
    FsrConfiguration config_;

    uint32_t inputWidth_ = 0;
    uint32_t inputHeight_ = 0;
    uint32_t outputWidth_ = 0;
    uint32_t outputHeight_ = 0;

    // EASU
    VkPipeline        easuPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout  easuPipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSet   easuDescriptorSet_ = VK_NULL_HANDLE;

    // RCAS
    VkPipeline        rcasPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout  rcasPipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSet   rcasDescriptorSet_ = VK_NULL_HANDLE;

    // 常量缓冲
    VkBuffer          easuConstBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory    easuConstMemory_ = VK_NULL_HANDLE;
    VkBuffer          rcasConstBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory    rcasConstMemory_ = VK_NULL_HANDLE;

    // 采样器
    VkSampler         linearSampler_ = VK_NULL_HANDLE;

    // 命令缓冲
    VkCommandBuffer   commandBuffer_ = VK_NULL_HANDLE;
};
```

---

## Shader 文件

| Shader | 文件 | 用途 |
|--------|------|------|
| EASU | `fsr1_easu_compute.glsl` | 边缘自适应空间上采样 |
| RCAS | `fsr1_rcas_compute.glsl` | 对比度自适应锐化 |
