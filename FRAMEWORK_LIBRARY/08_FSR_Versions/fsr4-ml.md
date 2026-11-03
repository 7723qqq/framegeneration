# FSR4 ML 推理

## FSR4MLInference

实现 FSR4 的 ML (Machine Learning) 推理超分。

### 类结构

```cpp
class FSR4MLInference {
public:
    FSR4MLInference(
        std::shared_ptr<VulkanBackend> backend,
        const FsrConfiguration& config
    );
    ~FSR4MLInference();

    // 初始化
    bool initialize(
        const char* modelPath,
        bool useFP16 = true,
        bool useINT8 = false
    );

    void shutdown();

    // 推理
    bool infer(
        VkImage inputImage,
        VkImage outputImage,
        const float* transformMatrix,
        uint32_t frameIndex
    );

    // 预热
    bool warmUp(int iterations = 10);

    // 状态
    bool isReady() const { return ready_; }
    const char* getErrorMessage() const { return errorMessage_; }

    // 统计
    float getLastInferenceTimeMs() const { return lastInferenceMs_; }
    float getAverageInferenceTimeMs() const;

    // 配置
    void setSharpness(float sharpness);
    void setTemporalMode(bool enabled);

private:
    bool loadModel(const char* modelPath);
    bool createInferencePipeline();
    bool createInputOutputBuffers();
    bool createTensorDescriptors();

    // ONNX Runtime 相关
    bool createONNXSession(const char* modelPath);
    bool allocateONNXBuffers();

    // 推理执行
    bool runONNXInference();
    bool copyOutputToVulkan();

    // 成员
    std::shared_ptr<VulkanBackend> backend_;
    FsrConfiguration config_;
    std::string modelPath_;

    // 内存
    VkBuffer        inputBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory  inputMemory_ = VK_NULL_HANDLE;
    VkBuffer        outputBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory  outputMemory_ = VK_NULL_HANDLE;

    // 临时缓冲
    VkBuffer        tempBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory  tempMemory_ = VK_NULL_HANDLE;

    // 管线
    VkPipeline        transferPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout  transferLayout_ = VK_NULL_HANDLE;

    // 描述符
    VkDescriptorSet   descriptorSet_ = VK_NULL_HANDLE;

    // 采样器
    VkSampler         linearSampler_ = VK_NULL_HANDLE;

    // 命令缓冲
    VkCommandBuffer   commandBuffer_ = VK_NULL_HANDLE;

    // 统计
    std::atomic<float> lastInferenceMs_ = 0.0f;
    std::vector<float> inferenceTimes_;
    std::mutex         statsMutex_;

    // 状态
    std::atomic<bool> ready_ = false;
    std::atomic<bool> initialized_ = false;
    char              errorMessage_[256] = {};

    // ML 参数
    float             sharpness_ = 0.8f;
    bool              temporalMode_ = true;
};
```

---

## 硬件要求

| 硬件 | 最低要求 | 推荐 |
|------|---------|------|
| **AMD GPU** | RDNA 3+ | RDNA 3+ |
| **NVIDIA GPU** | RTX 20 系列 | RTX 30/40 系列 |
| **VRAM** | 8 GB | 12 GB+ |
| **支持特性** | Float16, ONNX Runtime | Float16, INT8, CoopMatrix |
