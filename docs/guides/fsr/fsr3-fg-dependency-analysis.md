# FSR3 帧生成模块依赖分析与完善计划

## 一、项目架构总览

```
FSR3IntegrationManager (单例 - 顶层集成入口)
├── MotionVectorGenerator       [运动矢量生成器]
├── ReactiveMaskGenerator       [.reactive mask生成]
├── UISeparation               [UI分离]
├── DepthManager               [深度缓冲管理]
└── CameraJitter               [相机抖动控制]
        │
        └── OfficialFrameGenerationManager (AMD官方FFX API实现)
                │
                └── Custom FrameGenerationManager (自定义实现 - 当前重构目标)
```

## 二、现有两种帧生成实现对比

### 1. Custom FrameGenerationManager (当前项目自研实现)

**优势**:
- 可控性更高，代码透明
- 不依赖AMD官方库

**劣势**:
- 光流算法需要自己实现
- Shader需要自己编写
- 缺少官方的高级特性（如遮挡处理）

**依赖**:
- VulkanDevice (静态工具类)
- ShaderCompiler (glslang GLSL→SPIR-V)
- SPIR-V Shader: `fsr3_optical_flow_compute.spv`, `fsr3_frame_interpolation.spv`

### 2. OfficialFrameGenerationManager (AMD FidelityFX官方API)

**优势**:
- AMD官方维护，算法成熟
- 包含完整的遮挡处理、遮挡物插值等高级特性
- 持续更新

**劣势**:
- 需要加载 `ffx_fsr3upscaler.dll` / `ffx_fsr3frameinterpolation.dll`
- 接口复杂
- 依赖官方SDK

**依赖**:
- FidelityFX SDK (ffx_fsr3upscaler.h, ffx_frameinterpolation.h)
- Vulkan backend (ffx_vulkan_backend.cpp)

## 三、缺失的依赖和未完成模块

### A. 必须修复的编译错误

| 错误位置 | 错误类型 | 解决方案 |
|---------|---------|---------|
| `fsr3_core_implementation.cpp:472` | `FfxVkGetInstanceProcAddrFunction` 未声明 | 需要包含正确的FFX头文件 |
| `fsr3_render_pipeline.cpp:479` | `GetInstance` 找不到 | `FSR3ContextManager::getInstance()` |
| `fsr_missing_native_methods.cpp` | 多处 `getInstance` 未声明 | 引用 `fsr3::FSR3ContextManager::getInstance()` |

### B. SPIR-V Shader 加载路径问题

当前代码中 Shader 加载路径:
```cpp
ShaderCompiler::getInstance().loadFromSPIRV("shaders/spirv/fsr3_optical_flow_compute.comp.spv");
```

**检查项**:
- [x] `bin/main/shaders/spirv/fsr3_optical_flow_compute.spv` 存在 ✓
- [x] `bin/main/shaders/spirv/fsr3_frame_interpolation.spv` 存在 ✓
- [ ] 运行时路径是否正确加载？

### C. VulkanDevice 依赖注入

`FrameGenerationManager::initialize()` 需要 `VulkanDevice*` 参数：

```cpp
bool FrameGenerationManager::initialize(VulkanDevice* device, const CustomFrameGenConfig& config);
```

需要确保 `VulkanDevice` 已经被正确初始化并传递给 `FrameGenerationManager`。

## 四、完善计划

### 阶段1: 修复编译错误 (优先级: 高)

1. 修复 `fsr3_render_pipeline.cpp` 中 `GetInstance` 调用
2. 修复 `fsr_missing_native_methods.cpp` 中 `getInstance` 引用
3. 确保 FFX SDK 头文件正确包含

### 阶段2: 完善FrameGenerationManager (优先级: 高)

1. **补充初始化流程**
   - 添加与 VulkanDevice 的绑定
   - 添加 ShaderCompiler 初始化确认
   - 添加错误状态检查

2. **补充辅助方法实现**
   - `createImageResource()` ✓ 已完成
   - `destroyImageResource()` ✓ 已完成
   - `submitAndWait()` ✓ 已完成
   - `updateDescriptorSet()` ✓ 已完成
   - `dispatchCompute()` ✓ 已完成

3. **补充运动矢量集成**
   - 与 MotionVectorGenerator 联动
   - 获取深度缓冲区信息

### 阶段3: 集成到FSR3IntegrationManager (优先级: 中)

在 `FSR3IntegrationManager` 中添加 `FrameGenerationManager` 组件:

```cpp
class FSR3IntegrationManager {
    // ... 现有组件 ...
    std::unique_ptr<FrameGenerationManager> frameGenManager_;
};
```

### 阶段4: Shader路径修复 (优先级: 中)

确保运行时 Shader 路径正确:
```cpp
// 使用绝对路径或资源路径
std::string shaderPath = getShaderBasePath() + "fsr3_optical_flow_compute.comp.spv";
```

## 五、关键文件清单

### 帧生成核心文件
| 文件 | 用途 |
|------|------|
| `fsr3_frame_generation_manager.h/cpp` | 自定义帧生成管理器 (已重构) |
| `fsr3_official_framegen.h/cpp` | AMD官方帧生成管理器 |
| `fsr3_integration_manager.h/cpp` | 集成管理器 |

### Vulkan后端
| 文件 | 用途 |
|------|------|
| `fsr3_vulkan_device.h/cpp` | Vulkan设备封装 |
| `fsr3_shader_compiler.h/cpp` | GLSL编译器 |
| `ffx_vulkan_backend.cpp/h` | FFX Vulkan后端 |

### Shader文件
| 文件 | 用途 |
|------|------|
| `fsr3_optical_flow_compute.spv` | 光流计算 |
| `fsr3_optical_flow_advanced.spv` | 高级光流 |
| `fsr3_frame_interpolation.spv` | 帧插值 |
| `fsr3_frame_generation.spv` | 帧生成 |
| `fsr3_motion_vector.spv` | 运动矢量 |

### 支持模块
| 文件 | 用途 |
|------|------|
| `fsr3_motion_vector_generator.h/cpp` | 运动矢量生成 |
| `fsr3_depth_manager.h/cpp` | 深度缓冲管理 |
| `fsr3_reactive_mask.h/cpp` | .reactive mask生成 |
| `fsr3_ui_separation.h/cpp` | UI分离 |
| `fsr3_camera_jitter.h/cpp` | 相机抖动 |

## 六、依赖关系图

```
                    ┌─────────────────────┐
                    │ FSR3Integration     │
                    │ Manager            │
                    └─────────┬───────────┘
                              │
        ┌─────────────────────┼─────────────────────┐
        │                     │                     │
        ▼                     ▼                     ▼
┌───────────────┐    ┌───────────────┐    ┌───────────────┐
│ MotionVector  │    │ DepthManager  │    │ OfficialFG    │
│ Generator     │    │               │    │ Manager       │
└───────┬───────┘    └───────────────┘    └───────┬───────┘
        │                                        │
        └──────────┬─────────────────────────────┘
                   │
                   ▼
          ┌─────────────────┐
          │ FrameGeneration │
          │ Manager         │
          └────────┬────────┘
                   │
       ┌───────────┼───────────┐
       ▼           ▼           ▼
┌────────────┐ ┌────────────┐ ┌────────────┐
│ VulkanDevice│ │ShaderComp- │ │  SPIR-V    │
│            │ │iler       │ │  Shaders   │
└────────────┘ └────────────┘ └────────────┘
```

## 七、运行流程

```
1. 初始化阶段:
   FSR3IntegrationManager::Initialize()
       ↓
   VulkanDevice 初始化
       ↓
   ShaderCompiler 初始化
       ↓
   MotionVectorGenerator 初始化
       ↓
   OfficialFrameGenerationManager 初始化 (或 FrameGenerationManager)

2. 每帧流程:
   a) 获取当前帧和上一帧的颜色缓冲
   b) 获取深度缓冲
   c) 获取/生成运动矢量
   d) 调用 computeOpticalFlow() 计算光流
   e) 调用 generateInterpolatedFrame() 生成中间帧
   f) 输出到显示缓冲
```

## 八、待完善的具体任务

| # | 任务 | 状态 | 备注 |
|---|------|------|------|
| 1 | 修复 `GetInstance` 编译错误 | ⏳ | `fsr3_render_pipeline.cpp` |
| 2 | 完善 `FrameGenerationManager::initialize()` 与 VulkanDevice 绑定 | ⏳ | 确保 device 有效 |
| 3 | 在 `FSR3IntegrationManager` 中集成 `FrameGenerationManager` | ⏳ | 添加组件 |
| 4 | 修复 Shader 路径加载问题 | ⏳ | 确保运行时找到 SPIR-V |
| 5 | 添加运动矢量到帧生成的集成 | ⏳ | `generateInterpolatedFrame()` 需要 motionVectors |
| 6 | 添加深度缓冲到光流计算的集成 | ⏳ | `computeOpticalFlow()` 需要 depthBuffer |
| 7 | 修复 `fsr_missing_native_methods.cpp` | ⏳ | 多个 `getInstance` 错误 |
| 8 | 添加错误日志和调试信息 | ⏳ | 提升可调试性 |
| 9 | 验证完整的帧生成流程 | ⏳ | 端到端测试 |
| 10 | 清理未使用的全局变量 | ⏳ | `fsr3_globals.h` 中大量deprecated全局变量 |

---

**最后更新**: 2026-05-20
**维护者**: AI Assistant
**版本**: 1.0