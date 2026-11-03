# FSR3 帧生成

## FSR3TemporalFramegen

实现 FSR3 的时域帧生成功能，通过插值生成中间帧。

### 类完整定义

```cpp
class FSR3TemporalFramegen {
public:
    // 构造函数
    FSR3TemporalFramegen(
        std::shared_ptr<VulkanBackend> backend,
        const FsrConfiguration& config
    );

    // 析构函数
    ~FSR3TemporalFramegen();

    // ===== 生命周期 =====
    bool initialize();
    void shutdown();

    // ===== 帧生成 =====
    // 主要生成函数
    bool generateFrame(
        const FsrFrameData& currentFrame,      // 当前帧
        const std::array<FsrFrameData*, 3>& histories, // 历史帧
        FsrFrameData& outputFrame,             // 输出帧
        float motionVectorScale = 1.0f        // MV 缩放
    );

    // 异步生成版本
    bool generateFrameAsync(
        const FsrFrameData& currentFrame,
        const std::array<FsrFrameData*, 3>& histories,
        FsrFrameData& outputFrame,
        std::function<void(bool)> callback
    );

    // ===== 决策 =====
    bool shouldGenerateFrame(
        float frameDelta,    // 帧间隔 (秒)
        float avgMotion      // 平均运动量
    ) const;

    // ===== 状态查询 =====
    bool isActive() const { return state_ == State::ACTIVE; }
    u32 getGeneratedCount() const { return generatedCount_; }
    u32 getDroppedCount() const { return droppedCount_; }
    u32 getConsecutiveCount() const { return consecutiveGen_; }

    // ===== 控制 =====
    void setEnabled(bool enabled);
    void reset();  // 场景切换时调用
    void updateConfig(const FsrConfiguration& config);

private:
    // ===== 内部状态 =====
    enum class State {
        UNINITIALIZED,
        INITIALIZING,
        READY,
        ACTIVE,
        WARMING_UP,
        ERROR,
        DISPOSED
    };

    State state_ = State::UNINITIALIZED;

    // ===== 核心方法 =====
    bool createPipelines();
    bool createDescriptorSets();
    bool createAccumulationBuffer();
    bool createSyncObjects();

    bool recordCommandBuffer(
        const FsrFrameData& currentFrame,
        const std::array<FsrFrameData*, 3>& histories,
        const FsrFrameData& outputFrame
    );

    bool submitAndWait();

    // ===== 资源 =====
    std::shared_ptr<VulkanBackend> backend_;

    FsrConfiguration config_;

    // 累积缓冲 (用于时域混合)
    VkImage        accumulationBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory accumulationMemory_ = VK_NULL_HANDLE;
    VkImageView    accumulationView_ = VK_NULL_HANDLE;

    // 描述符
    VkDescriptorSetLayout  descriptorSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool       descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet        descriptorSet_ = VK_NULL_HANDLE;

    // 管线
    VkPipeline        computePipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout  computeLayout_ = VK_NULL_HANDLE;

    // 采样器
    VkSampler         linearSampler_ = VK_NULL_HANDLE;
    VkSampler         clampSampler_ = VK_NULL_HANDLE;

    // 命令缓冲
    VkCommandBuffer   commandBuffer_ = VK_NULL_HANDLE;
    VkCommandPool    commandPool_ = VK_NULL_HANDLE;

    // 同步
    VkFence          fence_ = VK_NULL_HANDLE;
    VkSemaphore      waitSemaphore_ = VK_NULL_HANDLE;
    VkSemaphore      signalSemaphore_ = VK_NULL_HANDLE;

    // ===== 统计 =====
    std::atomic<u32> generatedCount_{0};
    std::atomic<u32> droppedCount_{0};
    std::atomic<u32> consecutiveGen_{0};

    // ===== 互斥锁 =====
    std::mutex mutex_;
};
```

---

## 帧生成决策算法

### shouldGenerateFrame

```cpp
bool FSR3TemporalFramegen::shouldGenerateFrame(
    float frameDelta,
    float avgMotion
) const {
    // 1. 帧间隔太大不生成 (防止运动模糊)
    // 阈值: 50ms (20 FPS)
    if (frameDelta > 0.05f) {
        LOG_DEBUG("[FSR3] 帧间隔太大: {:.2f}ms", frameDelta * 1000);
        return false;
    }

    // 2. 运动量太小不生成 (静止区域不需要插值)
    // 使用运动向量平均值判断
    if (avgMotion < config_.motionThreshold) {
        LOG_DEBUG("[FSR3] 运动量太小: {:.4f}", avgMotion);
        return false;
    }

    // 3. 连续生成帧数超限不生成
    // 防止过度依赖生成的帧
    if (consecutiveGen_ >= config_.maxFramesToGenerate) {
        LOG_DEBUG("[FSR3] 连续生成帧数超限: {}", consecutiveGen_);
        return false;
    }

    // 4. 检查 GPU 负载 (可选)
    // if (isGPUOverloaded()) return false;

    return true;
}
```

---

## 帧生成完整流程

### generateFrame 时序

```
1. 输入验证
   ├── 检查帧数据有效性
   ├── 检查图像尺寸匹配
   └── 检查格式兼容

2. 决策阶段
   ├── 计算帧间隔 (deltaTime)
   ├── 分析运动向量 (avgMotion)
   ├── shouldGenerateFrame() → bool
   └── 若返回 false，增加 droppedCount，返回 false

3. 资源准备
   ├── 获取累积缓冲 (accumulationBuffer)
   ├── 绑定描述符集
   │   ├── set=0: 当前帧颜色 (inputImage)
   │   ├── set=1: 历史帧 [0-2] (historyImages[3])
   │   ├── set=2: 累积缓冲 (accumulationImage)
   │   └── set=3: 输出缓冲 (outputImage)
   └── 绑定采样器 (linearSampler)

4. 上传常量
   ├── 设置 Shader 常量
   │   ├── c0: 比例参数 (1/w, 1/h, w, h)
   │   ├── c1: 缩放参数 (1/ow, 1/oh, ow, oh)
   │   ├── c2: 时间参数 (deltaTime, jitterX, jitterY)
   │   └── c3: 运动参数 (motionVectorScale)
   └── 上传到常量缓冲 (pushConstants 或 uniform buffer)

5. 命令录制
   ├── vkCmdBindPipeline(PIPELINE_COMPUTE)
   ├── vkCmdBindDescriptorSets()
   ├── vkCmdPushConstants()
   └── vkCmdDispatch(groupsX, groupsY, 1)

6. 提交执行
   ├── vkQueueSubmit()
   └── vkQueueWaitIdle() 或使用 fence

7. 更新累积缓冲
   ├── 将输出写入 accumulationBuffer
   └── 用于下一帧的时域混合

8. 更新统计
   ├── generatedCount_++
   ├── consecutiveGen_++
   └── 返回 true
```

---

## Shader 常量结构

### Compute Shader 使用的常量

```cpp
// 上传到 GPU 的常量
struct Fsr3Constants {
    // 尺寸参数
    float c0[4];  // {1/inputWidth, 1/inputHeight, inputWidth, inputHeight}

    // 输出参数
    float c1[4];  // {1/outputWidth, 1/outputHeight, outputWidth, outputHeight}

    // 时间参数
    float c2[4];  // {deltaTime, jitterX, jitterY, 0}

    // 运动参数
    float c3[4];  // {motionVectorScale, 0, 0, 0}

    // 阈值
    float c4[4];  // {motionThreshold, 0, 0, 0}
};
```

### 计算 Dispatch 尺寸

```cpp
void calculateDispatchSize(
    u32 inputWidth, u32 inputHeight,
    u32& dispatchX, u32& dispatchY
) {
    // 每个工作组处理 16x16 像素
    constexpr u32 LOCAL_SIZE = 16;

    dispatchX = (inputWidth + LOCAL_SIZE - 1) / LOCAL_SIZE;
    dispatchY = (inputHeight + LOCAL_SIZE - 1) / LOCAL_SIZE;
}
```

---

## 错误处理

### 错误码和恢复

```cpp
enum class FrameGenError {
    OK = 0,
    NOT_INITIALIZED = 1,
    INVALID_FRAME_DATA = 2,
    PIPELINE_ERROR = 3,
    DISPATCH_ERROR = 4,
    SYNC_ERROR = 5,
    OUT_OF_MEMORY = 6,
    INTERNAL_ERROR = 99
};

// 错误恢复策略
bool FSR3TemporalFramegen::handleError(FrameGenError error) {
    switch (error) {
        case FrameGenError::PIPELINE_ERROR:
            // 重建管线
            LOG_WARN("[FSR3] 管线错误，尝试重建");
            vkDestroyPipeline(device_, computePipeline_, nullptr);
            createPipelines();
            return true;

        case FrameGenError::SYNC_ERROR:
            // 等待并重置围栏
            vkWaitForFences(device_, 1, &fence_, VK_TRUE, UINT64_MAX);
            vkResetFences(device_, 1, &fence_);
            return true;

        case FrameGenError::OUT_OF_MEMORY:
            // 降级或禁用
            LOG_ERROR("[FSR3] 内存不足，禁用帧生成");
            state_ = State::ERROR;
            return false;

        default:
            return false;
    }
}
```

---

## 配置参数

### FGConfiguration

```cpp
struct FGConfiguration {
    // 生成控制
    bool    enabled = true;                    // 启用帧生成
    u32     maxFramesToGenerate = 3;          // 最大连续生成帧数
    float   frameDeltaThreshold = 0.05f;       // 帧差阈值 (秒)
    float   motionThreshold = 0.1f;           // 运动阈值

    // 质量控制
    bool    useReactive = true;               // 使用反应性掩码
    bool    useDepth = true;                  // 使用深度缓冲
    bool    useMotionVectors = true;          // 使用运动向量
    float   sharpness = 0.8f;                 // 锐度 (用于 RCAS)

    // 时域混合
    float   temporalBlendWeight = 0.95f;     // 时域混合权重
    u32     historyLength = 4;                // 历史帧长度

    // 调试
    bool    visualizeMotionVectors = false;    // 可视化 MV
    bool    visualizeReactive = false;       // 可视化反应性
    bool    printStats = false;               // 打印统计
};
```

---

## 性能统计

### 获取统计信息

```cpp
struct FrameGenStats {
    u32 generatedFrames;   // 生成的帧数
    u32 droppedFrames;     // 丢弃的帧数
    u32 consecutiveGen;    // 当前连续生成数
    u32 maxConsecutive;    // 最大连续生成数
    float genRatio;        // 生成比率 [%]
    float avgGenTime;      // 平均生成时间 [ms]
    float maxGenTime;     // 最大生成时间 [ms]
};

FrameGenStats FSR3TemporalFramegen::getStats() const {
    FrameGenStats stats = {};
    stats.generatedFrames = generatedCount_.load();
    stats.droppedFrames = droppedCount_.load();
    stats.consecutiveGen = consecutiveGen_.load();

    u64 total = stats.generatedFrames + stats.droppedFrames;
    stats.genRatio = total > 0
        ? (float)stats.generatedFrames / total * 100.0f
        : 0.0f;

    return stats;
}
```

---

## 使用示例

```cpp
// 初始化
auto fsr3 = std::make_unique<FSR3TemporalFramegen>(vulkanBackend, config);
if (!fsr3->initialize()) {
    // 处理初始化失败
}

// 渲染循环中
void renderFrame(const FsrFrameData& currentFrame) {
    // 1. 检查是否应该生成帧
    float delta = currentFrame.timestamp - lastFrame_.timestamp;
    float avgMotion = calculateAvgMotion(currentFrame.motionVector);

    if (fsr3->shouldGenerateFrame(delta, avgMotion)) {
        // 2. 准备历史帧
        std::array<FsrFrameData*, 3> histories = {
            &history_[0], &history_[1], &history_[2]
        };

        // 3. 生成帧
        FsrFrameData output = {};
        bool success = fsr3->generateFrame(
            currentFrame,
            histories,
            output,
            1.0f
        );

        if (success) {
            // 4. 使用生成的帧
            presentFrame(output);
        } else {
            // 5. 回退到原始帧
            presentFrame(currentFrame);
        }

        // 6. 更新历史
        updateHistory(currentFrame);

    } else {
        // 不生成，直接显示当前帧
        presentFrame(currentFrame);
        fsr3->incrementDropped();
    }
}

// 场景切换时重置
void onSceneChange() {
    fsr3->reset();
    clearHistory();
}
```
