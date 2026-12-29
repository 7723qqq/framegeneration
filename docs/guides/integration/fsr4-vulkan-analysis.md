# FSR4 vs FSR3 API 差异分析

> **历史分析（2026-11-04 标注）**：下文 SDK 路径是分析时的本地布局，不是当前构建配置。当前 SDK 版本唯一来源为 `gradle.properties:fidelityfx_sdk_version`；实际 native 输入与签名 DLL 迁移状态见 `src/main/cpp/NATIVE_STATUS.md`。

**分析日期**: 2026-04-05
**分析范围**: FSR4 Vulkan Backend 开发准备

---

## 0. SDK 集成状态

### 已集成的 SDK

| SDK | 路径 | 版本 |
|-----|------|------|
| SDK 2.2.0 | `amdsdk/amdsdk/FidelityFX-SDK-2.2.0/` | FSR3 3.1.5 |
| FSR4 SDK | `amdsdk/amdsdk/FidelityFX-SDK-FSR4-SOURCE-CODE/` | FSR4 4.1.0 |
| Legacy SDK | `amdsdk/amdsdk/FidelityFX-SDK-release-FSR3-3.0.4/` | FSR3 3.0.4 |

### CMake 配置更新
```cmake
FIDELITYFX_SDK_ROOT_2_2 = .../FidelityFX-SDK-2.2.0/Kits/FidelityFX
FIDELITYFX_SDK_FSR4_ROOT = .../FidelityFX-SDK-FSR4-SOURCE-CODE/Kits/FidelityFX
```

---

## 1. 核心架构对比

### FSR3 架构
```
FSR3Context (C++ Wrapper)
    ↓
FfxFsr3UpscalerContext (FFX API)
    ↓
VulkanBackend (fsr3_vulkan_backend.cpp)
    ↓
VkCommandBuffer / VkImage
```

### FSR4 架构
```
FSR4Context (C++ Wrapper) ← 当前实现
    ↓
FfxFsr4Context (FFX API) ← 仅有 DX12 Provider
    ↓
??? (Vulkan Backend 不存在)
```

### 关键差异

| 组件 | FSR3 | FSR4 |
|------|------|------|
| Provider | `ffxProvider_FSR3` (VK + DX12) | `ffxProvider_FSR4` (仅 DX12) |
| Context | `FfxFsr3UpscalerContext` | `FfxFsr4Context` |
| 资源数量 | ~20 个 Resource Identifiers | ~25 个 Resource Identifiers |
| ML 推理 | 无 | MLSR (Multi-Layer Super Resolution) |
| 模型格式 | 无 | FP8 (RDNA4), INT8 (其他) |

---

## 2. API 接口差异

### 2.1 创建参数 (CreateParams)

**FSR3:**
```cpp
struct ContextConfig {
    uint32_t renderWidth, renderHeight;
    uint32_t displayWidth, displayHeight;
    float sharpness;
    bool enableFrameGeneration;
    bool enableDepthInverted;
    bool enableHDR;
    QualityMode qualityMode;
    // ...
};
```

**FSR4:**
```cpp
struct CreateParams {
    uint32_t maxRenderWidth, maxRenderHeight;  // 注意: max vs actual
    uint32_t displayWidth, displayHeight;
    Flags flags;              // 新增: 大量标志位
    void* device;
};

enum class Flags : uint32_t {
    None = 0,
    HighDynamicRange = 1 << 0,
    DisplayResolutionMotionVectors = 1 << 1,
    MotionVectorsJitterCancellation = 1 << 2,
    DepthInverted = 1 << 3,
    DepthInfinite = 1 << 4,
    AutoExposure = 1 << 5,
    DynamicResolution = 1 << 6,      // 新增
    DebugChecking = 1 << 7,
    NonLinearColorspace = 1 << 8,    // 新增
    DebugVisualization = 1 << 9
};
```

**FSR4 新增字段:**
- `maxRenderWidth/maxRenderHeight` (预分配最大尺寸)
- `Flags` (位掩码标志)
- 移除 `enableFrameGeneration` (帧生成独立)

### 2.2 分发参数 (DispatchParams)

**FSR3:**
```cpp
struct FrameData {
    VkImage colorImage, depthImage;
    VkImage motionVectorImage, reactiveMaskImage;
    VkImage outputImage;
    float jitterX, jitterY;
    float deltaTime;
    bool resetHistory;
    // ...
};
```

**FSR4:**
```cpp
struct DispatchParams {
    void* commandList;                    // 新增: 显式命令列表
    void* colorTexture, *depthTexture;
    void* motionVectorsTexture, *exposureTexture;
    void* reactiveMaskTexture, *transparencyMaskTexture;  // 新增 transparency
    void* outputTexture;

    float jitterX, jitterY;
    float motionVectorScaleX, motionVectorScaleY;  // 新增: MV 缩放
    uint32_t renderWidth, renderHeight;

    bool enableSharpening;
    float sharpness;
    float frameTimeDelta;
    float preExposure;                    // 新增: 前置曝光
    bool reset;

    float cameraNear, cameraFar;
    float cameraFovVertical;
    float viewSpaceToMetersFactor;       // 新增
};
```

### 2.3 质量模式 (QualityMode)

**FSR3:**
```cpp
enum class QualityMode {
    Quality = 1,
    Balanced = 2,
    Performance = 3,
    UltraPerformance = 4
};
```

**FSR4:**
```cpp
enum class QualityMode {
    NativeAA = 0,      // 新增: 原生 AA
    Quality = 1,
    Balanced = 2,
    Performance = 3,
    UltraPerformance = 4
};
```

**FSR4 上采样比率:**
```cpp
static const UpscaleRatio s_UpscaleRatios[] = {
    {1.0f, "NativeAA", "Native anti-aliasing (1.0x)"},    // 新增
    {1.5f, "Quality", "1.5x per dimension"},
    {1.7f, "Balanced", "1.7x per dimension"},
    {2.0f, "Performance", "2.0x per dimension"},
    {3.0f, "UltraPerformance", "3.0x per dimension"}
};
```

---

## 3. 资源标识符差异

### FSR3 (约 20 个)
```
INPUT_COLOR, INPUT_MOTION_VECTORS, INPUT_DEPTH,
LUMA_0, LUMA_1,
OUTPUT, REACTIVE_MASK,
HISTORY, HISTORY_1, ...
```

### FSR4 (约 25 个) - 新增 MLSR 相关
```
// FSR3 基础资源 (~15个)
INPUT_COLOR, INPUT_MOTION_VECTORS, INPUT_DEPTH, INPUT_EXPOSURE,
LUMA_0, LUMA_1,
OUTPUT, REACTIVE_MASK,
HISTORY, HISTORY_REPROJECTED,

// MLSR 专用资源 (新增 ~8个)
FFX_MLSR_BIND_SRV_BUFFER_NHWC_INPUTS,       // 量化输入
FFX_MLSR_BIND_SRV_BUFFER_FUSED_QUANTIZED_NHWC_OUTPUT,  // 量化输出
FFX_MLSR_BIND_SRV_INITIALIZER_BUFFER,        // 初始化器
FFX_MLSR_BIND_SRV_INITIALIZER_STAGING_BUFFER,
FFX_MLSR_BIND_SRV_SCRATCH_BUFFER,           // 临时缓冲区

// 新增
MLSR_OUTPUT,
DEBUG_INFORMATION,
RESULT_COLOR
```

---

## 4. 着色器/Compute Pass 差异

### FSR3 Passes
1. PREPARE_INPUTS
2. LUMA_PYRAMID
3. SHADING_CHANGE (新增)
4. SHADING_CHANGE_PYRAMID (新增)
5. PREPARE_REACTIVITY
6. LUMA_INSTABILITY (新增)
7. ACCUMULATE
8. ACCUMULATE_SHARPEN
9. RCAS (锐化)
10. DEBUG_VIEW

### FSR4 Passes (MLSR 替换部分)

**核心区别**: FSR4 使用 MLSR (Machine Learning Super Resolution) 替代传统上采样

**新 Pass:**
1. **MLSR Inference Pass** - 核心 ML 推理
2. **FP8/INT8 量化/反量化** - 模型数据格式处理
3. **颜色空间转换** - 新增 Colorspace enum
4. **Tone Mapping** - 更高级的色调映射

---

## 5. 颜色空间支持

### FSR3
- Linear (默认)
- sRGB

### FSR4 (新增多种)
```cpp
enum Colorspace : int32_t {
    Colorspace_Default,
    Colorspace_Linear,
    Colorspace_PQ,           // HDR PQ
    Colorspace_sRGB,
    Colorspace_Reinhard,
    Colorspace_ReinhardSq,
    Colorspace_ACES,         // 新增
    Colorspace_OKlab,        // 新增
    Colorspace_MuLaw,       // 新增
};
```

---

## 6. 硬件支持差异

### FSR3
| GPU | 支持 |
|-----|------|
| AMD (RDNA2+) | 原生 |
| NVIDIA (RTX 20+) | 原生 |
| Intel Arc | 原生 |
| 其他 Vulkan 1.2+ | 软件回退 |

### FSR4
| Tier | GPU | 格式 | 说明 |
|------|-----|------|------|
| 1 | RX 9000 (RDNA4) | FP8 | 驱动内置模型 |
| 2 | RX 6000/7000 | INT8 | SDK 嵌入式 |
| 3 | NVIDIA RTX 20+ | INT8 | SDK 嵌入式 |
| 4 | 其他 | FSR 3.1 | 计算着色器回退 |

---

## 7. 内存需求差异

### FSR3 内存占用 (典型 4K)
- 内部缓冲: ~50-80 MB
- History: ~50 MB

### FSR4 内存占用 (典型 4K)
- MLSR Scratch Buffer: ~100-200 MB (取决于模型)
- 量化临时区: ~50 MB
- History: ~50 MB
- **总计: ~200-350 MB** (约 3-4x FSR3)

---

## 8. Vulkan Backend 移植要点

### 8.1 需新增的 Vulkan 特性

1. **Pipeline 特性**
   - `VK_EXT_pipeline_robustness` (必需)
   - `VK_KHR_cooperative_matrix` (FP8 优化)
   - `VK_KHR_shader_float16_int8` (INT8 支持)

2. **Descriptor Set 布局**
   - 新增 MLSR 资源绑定 (约 8 个额外绑定)
   - 新的 UBO 布局 (FSR4UPSCALER_CONSTANTBUFFER_COUNT = 5)

3. **Compute Pipeline**
   - MLSR 推理 Pipeline
   - FP8/INT8 转换 Pipeline
   - 新增 SPD (收缩) Pass

### 8.2 需新增的资源类型

```cpp
// MLSR 专用资源
struct MLSRBuffer {
    VkBuffer nhwcInput;      // NHWC 格式输入
    VkBuffer quantizedOutput;// 量化输出
    VkBuffer scratch;        // 临时缓冲区
    VkBuffer initializer;    // 初始化数据
    // ...
};
```

### 8.3 关键移植接口

```cpp
// 新增接口
class FSR4VulkanBackend {
public:
    // FSR4 特有
    bool loadMLModel(MLModelType type, const void* data, size_t size);
    bool dispatchMLSR(const MLSRParams& params);
    bool convertColorspace(VkImage image, Colorspace from, Colorspace to);

    // 资源管理
    MLSRBuffer createMLSRBuffer(uint32_t width, uint32_t height);
    void destroyMLSRBuffer(MLSRBuffer& buffer);

    // 工具
    uint32_t calculateMLSRScratchSize(uint32_t displayWidth, uint32_t displayHeight);
};
```

---

## 9. 总结

### 主要工作量
1. **Vulkan Backend 基础结构** - 约 500-800 行
2. **MLSR 推理 Pipeline** - 约 1000-1500 行
3. **FP8/INT8 模型加载** - 约 500-800 行
4. **命令缓冲管理** - 约 300-500 行
5. **与现有 Manager 集成** - 约 500 行

### 预计总工作量
- 基础架构: 1-2 周
- 核心功能: 2-3 周
- 集成测试: 1 周
- **总计: 4-6 周**

---

## 10. 参考文件

### 项目内
- `src/main/cpp/fsr4/fsr4_context.h/cpp` - FSR4 封装
- `src/main/cpp/fsr3_vulkan_backend.h/cpp` - FSR3 Vulkan 实现参考
- `src/main/cpp/fsr3_vulkan_base.h/cpp` - Vulkan 基础框架

### SDK (需复制到项目)
- `FidelityFX-SDK-FSR4-SOURCE-CODE-main/Kits/FidelityFX/upscalers/fsr4/include/` - FSR4 头文件
- `FidelityFX-SDK-FSR4-SOURCE-CODE-main/Kits/FidelityFX/upscalers/fsr4/internal/` - 内部实现

---

## 11. 已实现内容 (2026-04-05)

### 新增文件
- `src/main/cpp/fsr4/fsr4_vulkan_backend.h` - Vulkan Backend 头文件 (246 行)
- `src/main/cpp/fsr4/fsr4_vulkan_backend.cpp` - Vulkan Backend 实现 (1167 行)
- `src/main/cpp/fsr4/fsr4_log.h` - 日志宏定义

### 已实现结构
- `VulkanBackendImpl` - Backend 主结构，包含 GPU 检测、命令池、Descriptor 管理
- `FSR4InputResources` - 输入资源管理 (Color/Depth/MV/Reactive/Output)
- `FSR4InternalResources` - 内部资源管理 (History/LUMA/SPD/MLSR)
- `MLSRBuffer` - MLSR 推理缓冲区 (NHWC/量化输出/ scratch/initializer)

### 已实现功能
- `createBackend()` / `destroyBackend()` - Backend 创建/销毁
- `isSupported()` - 硬件支持检测 (Vulkan 1.2+/Compute Shader)
- `getRequiredFeatures()` / `getRequiredExtensions()` - 特性查询
- `createDescriptorSetLayout()` - **完整 SRV/UAV/CBV 绑定** (25 个 SRV + 12 个 UAV + 5 个 CBV)
- `createPipelines()` - Pipeline 创建框架
- `allocateDescriptorSets()` - Descriptor Set 分配
- `updateDescriptorSet()` - **完整资源绑定更新** (所有 SRV/UAV/Buffer)
- 资源创建/销毁函数
- 命令缓冲管理函数

### Descriptor Set 绑定表 (已完成)

**SRV Bindings (t1-t24):**
| Binding | Resource | Type |
|---------|----------|------|
| t1 | INPUT_COLOR | SAMPLED_IMAGE |
| t2 | INPUT_MOTION_VECTORS | SAMPLED_IMAGE |
| t3 | INPUT_DEPTH | SAMPLED_IMAGE |
| t4 | INPUT_EXPOSURE | SAMPLED_IMAGE |
| t5 | AUTO_EXPOSURE | SAMPLED_IMAGE |
| t8 | LUMA_0 | SAMPLED_IMAGE |
| t9 | LUMA_1 | SAMPLED_IMAGE |
| t13 | RECURRENT | SAMPLED_IMAGE |
| t14 | HISTORY | SAMPLED_IMAGE |
| t15 | HISTORY_REPROJECTED | SAMPLED_IMAGE |
| t16 | RCAS_TEMP | SAMPLED_IMAGE |
| t17 | INTERNAL_DEFAULT_EXPOSURE | SAMPLED_IMAGE |
| t18 | MLSR_BIND_SRV_BUFFER_NHWC_INPUTS | STORAGE_BUFFER |
| t19 | MLSR_BIND_SRV_BUFFER_FUSED_QUANTIZED | STORAGE_BUFFER |
| t20 | MLSR_BIND_SRV_INITIALIZER_BUFFER | STORAGE_BUFFER |
| t22 | MLSR_BIND_SRV_SCRATCH_BUFFER | STORAGE_BUFFER |
| t23 | DEBUG_INFORMATION | SAMPLED_IMAGE |
| t24 | RESULT_COLOR | SAMPLED_IMAGE |

**UAV Bindings (u0-u11):**
| Binding | Resource | Type |
|---------|----------|------|
| u0 | RCAS_TEMP | STORAGE_IMAGE |
| u1 | MLSR_OUTPUT | STORAGE_IMAGE |
| u2 | FINAL_OUTPUT | STORAGE_IMAGE |
| u3 | RCAS_OUTPUT | STORAGE_IMAGE |
| u4 | RECURRENT | STORAGE_IMAGE |
| u5 | HISTORY | STORAGE_IMAGE |
| u6 | HISTORY_REPROJECTED | STORAGE_IMAGE |
| u7 | AUTO_EXPOSURE | STORAGE_IMAGE |
| u8 | SPD_ATOMIC_COUNT | STORAGE_IMAGE |
| u9 | SPD_MIP5 | STORAGE_IMAGE |
| u11 | ScratchBuffer | STORAGE_BUFFER |

### 待完成 (TODO)
- [x] SPIR-V Shader 加载基础设施 (ShaderCompiler, ShaderManager)
- [x] VkShaderModule 加载和 pipeline 框架
- [x] MLSR 推理调度框架 (Dispatcher 类)
- [x] 与 VulkanBackendImpl 集成
- [x] 硬件检测 (RDNA4 FP8 / INT8 fallback)
- [x] Dispatch 参数和常量缓冲区管理
- [ ] SPIR-V Shader 文件准备 (fsr4_ai_upscale.spv 等)
- [ ] MLSR dispatch 实现 (完整 vkCmdDispatch)
- [ ] 与 FSR4Context 完整集成
- [ ] 运行时测试
