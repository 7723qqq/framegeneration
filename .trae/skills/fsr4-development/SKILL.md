---
name: "fsr4-development"
description: "FSR4图形渲染开发助手。提供ML推理优化、Vulkan后端开发、错误恢复、性能优化等服务。适用于FSR4/ML/MLIR开发、代码审查、性能调优等场景。"
---

# FSR4图形渲染开发助手

这是一个专业的FSR4/AMD图形渲染技术开发技能，涵盖ML推理优化、Vulkan后端开发、性能调优等核心领域。

## 核心能力

### 1. FSR4 ML推理优化
- MLSRBuffer缓冲区管理（staging buffer、persistent mapping）
- ONNX推理引擎优化（预热、批处理、异步推理）
- 张量格式转换（NHWC ↔ NCHW、量化/反量化）
- 性能统计（P50/P95/P99延迟、吞吐量监控）

### 2. Vulkan后端开发
- Pipeline Cache优化加速
- Descriptor Set管理
- Command Buffer池化
- 异步Compute队列利用
- Cooperative Matrix支持检测

### 3. 错误恢复与降级
- 多级降级策略：EASU Classic → Bilinear → CopyOnly
- 自动恢复机制（Pipeline重建重试）
- 错误状态机：OK → SoftError → HardError → Recovering
- 回调通知系统

### 4. 硬件适配
- AMD GPU检测（RDNA3/RDNA4特性识别）
- FP8 vs INT8模型自动选择
- Float16/Int8/CoopMatrix特性检测
- 设备选择优化

### 5. V劫持O转FSR零帧同步架构

#### 5.1 核心架构

```
OpenGL 渲染 → GL Hijack 拦截 → GL-VK Interop 传输 → Vulkan FSR 处理 → 输出
```

#### 5.2 关键组件

| 组件 | 文件 | 功能 |
|------|------|------|
| **GL Hijack Layer** | `src/main/native/src/gl_hijack_layer.cpp` | 透明拦截 OpenGL 帧缓冲 |
| **Zero Frame Sync** | `src/main/native/src/zero_frame_sync.cpp` | 三缓冲 + Timeline Semaphore |
| **GL-VK Interop** | `src/main/native/src/gl_vk_interop.cpp` | OpenGL/Vulkan 资源互操作 |

#### 5.3 零帧同步原理

1. **预热阶段**（应用启动时）：
   - 创建 3 个 VkImage 缓冲
   - 初始化 Timeline Semaphore
   - **不阻塞应用渲染**

2. **运行阶段**：
   - GL 渲染 → 写入 PBO
   - VK 异步传输 → PBO → VkImage
   - VK FSR 处理 → 独立 compute queue
   - **GL 和 VK 完全异步，无锁等待**

3. **切换延迟目标**：
   - 渲染分辨率切换：< 1 帧
   - FSR 开关切换：< 1 帧
   - 质量档位切换：< 2 帧

#### 5.4 同步机制

| 同步原语 | 用途 | 实现 |
|----------|------|------|
| **Timeline Semaphore** | GPU 跨队列同步 | `vkSemaphoreSignal` / `vkWaitSemaphores` |
| **Triple Buffer** | 读写缓冲分离 | 3 个 VkImage ping-pong |
| **Fence** | CPU 端完成检测 | 每帧独立 fence |

## 关键文件位置

| 模块 | 文件路径 |
|------|----------|
| Vulkan后端 | `src/main/native/src/fsr3_vulkan_backend.cpp` |
| GL劫持层 | `src/main/native/src/gl_hijack_layer.cpp` |
| 零帧同步 | `src/main/native/src/zero_frame_sync.cpp` |
| GL-VK互操作 | `src/main/native/src/gl_vk_interop.cpp` |
| FSR核心 | `src/main/native/src/fsr3_*.cpp` |
| JNI桥接 | `src/main/native/src/fsr3_jni_bridge.cpp` |

## 常用开发模式

### GL劫持与零帧同步

```cpp
// 1. 初始化GL劫持层
GLHijackConfig config = {};
config.enableDrawCallLogging = false;
config.enableStateTracking = true;
gl_hijack_initialize(&config);

// 2. 初始化零帧同步
ZeroFrameSyncConfig syncConfig = {};
syncConfig.syncMode = SyncMode::TIMELINE_SEMAPHORE;
syncConfig.frameCount = 3;
manager->initialize(device, physicalDevice, syncConfig);

// 3. 在GL帧完成时触发FSR处理
void onFrameComplete(GLbyte* pboData, int width, int height) {
    // 异步传输到Vulkan
    interop_->uploadAsync(pboData, vkImage_);
    // FSR处理
    fsr_->dispatch(input_, output_);
    // 提交显示
    zeroFrameSync_->present();
}
```

### ML推理优化

```cpp
// 1. 优化缓冲区创建
MLSRBuffer::create(device, physicalDevice, width, height, isFP8);

// 2. 启用预热
inferenceEngine->warmup(3);

// 3. 使用批处理推理
inferenceEngine->runInferenceBatch(inputBatch, batchSize, outputBatch);
```

### 错误恢复

```cpp
// 1. 注册错误回调
backend->setErrorCallback([](const char* msg, ErrorState state) {
    printf("Error: %s\n", msg);
});

// 2. 检查状态
if (backend->shouldRecover()) {
    backend->attemptRecovery();
}

// 3. 手动切换降级模式
backend->setFallbackMode(VulkanBackendImpl::FallbackMode::EASUClassic);
```

### 性能监控

```cpp
// 获取统计信息
InferenceStats stats = inferenceEngine->getStats();
printf("Avg: %.2fms, P95: %.2fms\n", stats.avgTimeMs, stats.p95TimeMs);

// 获取诊断信息
DiagnosticInfo diag = backend->getDiagnosticInfo();
```

## FSR 技术要点

### FSR vs AI超分的本质区别

| 特性 | FSR (EASU/RCAS) | AI超分 (FSR3/FSR4 ML) |
|------|-----------------|------------------------|
| **类型** | 纯空间上采样 | 时序/AI上采样 |
| **depth-buffer** | **不需要** | 需要 |
| **motion-vector** | 可选 | 必须 |
| **PSNR目标** | 30-35 dB | 35-40 dB |
| **SSIM目标** | 0.90-0.94 | 0.94-0.98 |

### FSR EASU + RCAS 管线

- **EASU**：Edge-Adaptive Spatial Upsampling
  - 输入：低分辨率颜色缓冲 (如 1080p)
  - 输出：高分辨率上采样帧 (如 4K)
  - **无需 depth-buffer**（FSR 是纯空间上采样）
  - **无需 motion-vector**（除非使用 FSR3/FSR3.1 temporal 模式）

- **RCAS**：Robust Contrast-Adaptive Sharpening
  - 可选后处理锐化
  - 输入：EASU 输出帧
  - 参数：锐度档位 0.0 ~ 2.0

### 支持的输入格式

| 格式 | 支持 | 说明 |
|------|------|------|
| HDR10 (RGBA16F) | ✓ | 推荐 |
| HLG (RGBA16F) | ✓ | 需设置正确的 color range |
| SDR (RGBA8) | ✓ | 降级支持 |
| R11G11B10F | ✓ | 性能最优 |

### 动态分辨率缩放 (DRS)

- 支持运行时切换渲染分辨率
- 范围：50% ~ 100%（渲染分辨率 / 显示器分辨率）
- 切换延迟：< 1 帧

### 性能指标

| 指标 | 目标 | 说明 |
|------|------|------|
| 1080p→4K PSNR | 30-35 dB | FSR 空间上采样，无法达到 AI 超分水平 |
| 1080p→4K SSIM | 0.90-0.94 | 典型值 |
| RCAS 边缘提升 | 5-10% | 主观感知改善 |
| FSR 处理延迟 | < 1ms | 纯 compute pass |

## 触发条件

当用户提问涉及以下内容时，自动使用此技能：

1. **ML推理优化**：推理缓冲区、预热、批处理、异步推理、张量重排
2. **Vulkan开发**：Pipeline、Descriptor、Command Buffer、内存管理
3. **错误处理**：降级策略、恢复机制、异常处理
4. **性能调优**：延迟优化、吞吐量、缓存优化
5. **硬件适配**：GPU检测、特性检测、设备选择
6. **代码审查**：FSR4/Vulkan相关代码审查和优化建议
7. **GL-VK互操作**：OpenGL劫持、Vulkan传输、零帧同步
8. **FSR集成**：EASU/RCAS管线、DRS、格式转换

## 代码规范

- 使用Vulkan错误检查宏：`VK_CHECKRESULT()`
- 日志前缀：`[FSR4 Vulkan]` / `[FSR4 ONNX]` / `[GL-VK Interop]`
- 内存分配使用Memory Property Flags组合
- Pipeline创建使用Pipeline Cache加速
- 持续监控errorState和consecutiveErrors
- GL劫持回调使用线程安全设计（mutex保护）

## 常见问题处理

| 问题 | 解决方案 |
|------|----------|
| Pipeline创建失败 | 检查shader编译错误，启用pipeline cache |
| 推理延迟过高 | 启用warmup，使用persistent mapping，检查GPU利用率 |
| 连续错误触发降级 | 检查error callback，分析错误日志，调整maxConsecutiveErrors |
| 内存分配失败 | 检查memory properties，确保device local + host visible |
| GL帧传输卡顿 | 检查Timeline Semaphore状态，确保异步传输 |
| 零帧切换不生效 | 检查三缓冲状态，验证ping-pong索引更新 |

## 平台支持

| 平台 | API 版本 | 最低驱动 |
|------|----------|----------|
| NVIDIA | Vulkan 1.2+ | 512.15 |
| AMD | Vulkan 1.2+ | 22.5.1 |
| Intel | Vulkan 1.2+ | 30.0.101.x |
| Windows | OpenGL 4.6 | - |
| Ubuntu | OpenGL 4.6 | - |

## 测试标准

| 测试 | 方法 | 通过标准 |
|------|------|----------|
| 帧时间 | Microbenchmark | p99 帧时间波动 < 15% |
| 切换延迟 | 帧计数 | 分辨率切换 < 1 帧卡顿 |
| 内存泄漏 | 长时间运行 | 24h VRAM 不增长 |

## 文件修改记录

### 2024-xx-xx 更新
- 新增 V劫持O转FSR零帧同步架构
- 新增 GL Hijack Layer 使用指南
- 新增 Zero Frame Sync 同步机制说明
- 修正 FSR vs AI超分的技术区别
- 修正 FSR EASU/RCAS 性能指标

### 历史记录
- `fsr4_vulkan_backend.h`: Vulkan后端结构定义，添加了pipeline cache、错误恢复、性能统计
- `fsr4_vulkan_backend.cpp`: 后端实现，包含MLSRBuffer、错误恢复方法
- `fsr4_onnx_inference.h`: ONNX推理引擎接口，添加了预热、批处理、张量重排
- `fsr4_onnx_inference.cpp`: ONNX推理实现，包含完整优化方法

## 安全注意事项

- 不要硬编码路径，使用Vulkan设备属性检测
- Pipeline cache路径使用相对于用户目录的位置
- 错误消息不要包含敏感信息
- 内存释放遵循Vulkan规范（先buffer后memory）
- GL劫持层使用线程安全的回调机制
