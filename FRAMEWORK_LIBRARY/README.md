# FSR3 Frame Generation 框架图书馆

> **版本**: v1.0 | **创建日期**: 2026-04-20 | **项目**: `{PROJECT_ROOT}`

---

## 图书馆结构

```
FRAMEWORK_LIBRARY/
├── 01_Overview/                  # 概览
├── 02_Core_Types/                # 核心类型定义
├── 03_Java_Layer/                # Java 层
├── 04_JNI_Bridge/                # JNI 桥接层
├── 05_CPP_Abstraction/            # C++ 抽象层
├── 06_Vulkan_Backend/             # Vulkan 后端
├── 07_OpenGL_Backend/             # OpenGL 后端
├── 08_FSR_Versions/               # FSR 版本实现
├── 09_GL_VK_Interop/             # GL-VK 互操作
├── 10_Resource_Management/        # 资源管理
├── 11_Sync_Threading/             # 同步与线程
├── 12_Error_Handling/             # 错误处理
├── 13_Performance/               # 性能分析
└── 14_Call_Flows/                # 完整调用流程
```

---

## 快速导航

### 架构概览
- [整体架构](01_Overview/architecture.md) - 系统分层架构图
- [目录结构](01_Overview/directory-structure.md) - 项目文件组织
- [模块映射](01_Overview/module-mapping.md) - Java/C++ 组件对应关系（含 Runtime/Layer 索引维度）

### 核心类型
- [枚举定义](02_Core_Types/enums.md) - FsrVersion、UpscaleQuality 等
- [结构体定义](02_Core_Types/structs.md) - FsrConfiguration、FsrFrameData 等
- [常量定义](02_Core_Types/constants.md) - 阈值、限制值

### Java 层
- [主入口](03_Java_Layer/entry-point.md) - FrameGenerationMod
- [配置系统](03_Java_Layer/config.md) - FSR3Config
- [统一管理器](03_Java_Layer/unified-manager.md) - FSRUnifiedManager
- [FSR3Manager 详解](03_Java_Layer/fsr3-manager-detailed.md) - FSR3Manager 完整文档
- [FSR3Native JNI 绑定](03_Java_Layer/fsr3-native.md) - 原生绑定完整文档
- [FSR3ContextManager](03_Java_Layer/fsr3-context-manager.md) - 上下文管理器
- [FSR3Context](03_Java_Layer/fsr3-context.md) - FSR3 原生上下文
- [FSR3 渲染协调器](03_Java_Layer/fsr3-render-coordinator.md) - FSR3RenderCoordinator
- [UpscaleManager](03_Java_Layer/upscale-manager.md) - 上采样管理器
- [SyncManager](03_Java_Layer/sync-manager.md) - 同步管理器
- [SyncManager Java](03_Java_Layer/sync-manager-java.md) - 同步管理器完整文档
- [GLInterop](03_Java_Layer/gl-interop.md) - GL 互操作
- [FSR3GLVulkanInterop](03_Java_Layer/fsr3-glvk-interop.md) - GL-VK 互操作管理器
- [VulkanBackend](03_Java_Layer/vulkan-backend-java.md) - Vulkan 后端 Java 封装
- [运动矢量管理器](03_Java_Layer/motion-vector-manager.md) - FSR3MotionVectorManager
- [深度缓冲管理器](03_Java_Layer/depth-buffer.md) - FSR3DepthBuffer
- [反应性掩码管理器](03_Java_Layer/reactive-mask.md) - FSR3ReactiveMask
- [版本适配器](03_Java_Layer/adapter.md) - FSRAdapter
- [帧生成器](03_Java_Layer/frame-generator.md) - FrameGenerator
- [AFMF 管理器](03_Java_Layer/afmf-manager.md) - AMD Fluid Motion Frames
- [抖动系统](03_Java_Layer/jitter-system.md) - FSR3JitterSystem
- [零拷贝 FSR 渲染器](03_Java_Layer/zero-copy-fsr-renderer.md) - ZeroCopyFSRRenderer
- [零拷贝帧同步](03_Java_Layer/zero-copy-frame-sync.md) - ZeroCopyFrameSync
- [混合 FSR4 管理器](03_Java_Layer/hybrid-fsr4-manager.md) - HybridFSR4Manager
- [性能监控器](03_Java_Layer/performance-monitor.md) - PerformanceMonitor
- [智能降级管理器](03_Java_Layer/smart-fallback-manager.md) - SmartFallbackManager
- [资源管理器](03_Java_Layer/resource-manager.md) - ResourceManager
- [优化 GL-VK FSR](03_Java_Layer/optimized-gl-vulkan-fsr.md) - OptimizedGLVulkanFSR
- [自适应帧节奏控制器](03_Java_Layer/adaptive-frame-pacing-controller.md) - AdaptiveFramePacingController
- [帧节奏分析器](03_Java_Layer/frame-pacing-analyzer.md) - FramePacingAnalyzer
- [相机抖动](03_Java_Layer/camera-jitter.md) - FSR3CameraJitter

### JNI 桥接
- [函数注册表](04_JNI_Bridge/functions.md) - 所有 JNI 函数签名
- [完整函数参考](04_JNI_Bridge/jni-functions-full.md) - JNI 函数完整文档
- [实现模板](04_JNI_Bridge/implementation.md) - JNI 实现示例
- [辅助函数](04_JNI_Bridge/helpers.md) - jni_helpers

### C++ 抽象
- [渲染接口](05_CPP_Abstraction/render-interface.md) - IRenderBackend
- [工厂模式](05_CPP_Abstraction/factory.md) - RenderBackendFactory

### Vulkan 后端
- [上下文](06_Vulkan_Backend/context.md) - VulkanContext
- [FSR3 上下文](06_Vulkan_Backend/fsr3-context.md) - FSR3Context
- [命令缓冲池](06_Vulkan_Backend/command-pool.md) - CommandBufferPool
- [命令缓冲](06_Vulkan_Backend/command-buffer.md) - 命令缓冲管理
- [描述符池](06_Vulkan_Backend/descriptor-pool.md) - DynamicDescriptorPool
- [后端实现详解](06_Vulkan_Backend/vulkan-backend-impl.md) - 完整实现代码
- [VulkanBackend Java 封装](06_Vulkan_Backend/vulkan-backend-java.md) - Java 封装
- [硬件检测](06_Vulkan_Backend/hardware-detection.md) - GPU 架构识别

### OpenGL 后端
- [后端接口](07_OpenGL_Backend/backend.md) - OpenGLBackend
- [纹理操作](07_OpenGL_Backend/textures.md) - 纹理/PBO 操作

### FSR 版本
- [FSR1 上采样](08_FSR_Versions/fsr1-upscale.md)
- [FSR2 时域上采样](08_FSR_Versions/fsr2-temporal.md)
- [FSR2 Vulkan 后端](08_FSR_Versions/fsr2-vulkan.md) - FSR2 Vulkan 实现
- [FSR3 帧生成](08_FSR_Versions/fsr3-framegen.md)
- [FSR3 核心管理器](08_FSR_Versions/fsr3-core-manager.md) - FSR3CoreManager
- [FSR3 调度实现](08_FSR_Versions/fsr3-dispatch-impl.md) - 完整调度代码
- [FSR4 ML 推理](08_FSR_Versions/fsr4-ml.md)

### GL-VK 互操作
- [互操作核心](09_GL_VK_Interop/core.md) - GLVKResourceMapper
- [零拷贝](09_GL_VK_Interop/zero-copy.md) - ZeroCopyImporter
- [异步布局转换](09_GL_VK_Interop/async-layout-transition.md) - AsyncLayoutTransitionManager

### 资源管理
- [资源追踪](10_Resource_Management/tracker.md) - ResourceTracker
- [内存池](10_Resource_Management/memory-pool.md) - MemoryPool

### 同步与线程
- [帧同步](11_Sync_Threading/frame-sync.md) - AsyncFrameSync
- [自旋锁](11_Sync_Threading/spinlock.md) - HybridSpinlock
- [异步计算管理器](11_Sync_Threading/async-compute-manager.md) - AsyncComputeManager
- [帧预测](11_Sync_Threading/frame-prediction.md) - FramePredictor

### 错误处理
- [错误处理](12_Error_Handling/error-handler.md) - ErrorHandler
- [自动降级](12_Error_Handling/degradation.md) - AutoDegradation

### 性能分析
- [性能分析器](13_Performance/profiler.md) - PerformanceProfiler
- [调试可视化](13_Performance/debug-visualization.md) - DebugVisualization

### 调用流程
- [Minecraft 渲染帧流程](14_Call_Flows/render-frame.md)
- [FSR3 帧生成流程](14_Call_Flows/fsr3-framegen.md)
- [GL-VK 互操作流程](14_Call_Flows/gl-vk-interop.md)

---

## 架构分层总览

```
┌─────────────────────────────────────────────────────────────┐
│                     Minecraft Game                          │
├─────────────────────────────────────────────────────────────┤
│  03_Java_Layer                                              │
│  ┌─────────┐  ┌──────────┐  ┌─────────┐  ┌──────────┐     │
│  │ Commands │  │  Config   │  │   UI    │  │  Stats   │     │
│  └────┬────┘  └────┬─────┘  └────┬────┘  └────┬─────┘     │
├───────┼────────────┼─────────────┼────────────┼────────────┤
│       └────────────┴─────────────┴────────────┘            │
│                         │ JNI                              │
├─────────────────────────┼──────────────────────────────────┤
│  04_JNI_Bridge         │                                   │
│  ┌─────────────────────┴────────────────────────┐         │
│  │              JNI Bridge Layer                 │         │
│  └─────────────────────┬────────────────────────┘         │
├─────────────────────────┼──────────────────────────────────┤
│  05_CPP_Abstraction   │                                   │
│  ┌─────────────────────┴────────────────────────┐         │
│  │         Render Abstraction Layer              │         │
│  │              IRenderBackend                   │         │
│  └───────┬─────────────────────────────┬────────┘         │
├──────────┼─────────────────────────────┼──────────────────┤
│  06_Vulkan_Backend  │  07_OpenGL_Backend                   │
│  ┌────────┴────────┐ │  ┌────────┴────────┐               │
│  │     Vulkan      │ │  │     OpenGL      │               │
│  │     Backend     │ │  │     Backend     │               │
│  └────────┬────────┘ │  └────────┬────────┘               │
├───────────┼───────────┼───────────┼───────────────────────┤
│           └───────────┴───────────┘                       │
│                         │                                  │
│  08_FSR_Versions                                          │
│  ┌────────┬────────┬────────┬────────┐                   │
│  │ FSR1  │ FSR2   │ FSR3   │ FSR4   │                   │
│  │ EASU  │Temporal│ Frame  │   ML   │                   │
│  │ RCAS  │ Upscale│ Gen    │        │                   │
│  └────────┴────────┴────────┴────────┘                   │
│                                                             │
│  09_GL_VK_Interop                                          │
│  ┌──────────────────────────────────────┐                  │
│  │        GL-VK Resource Interop        │                  │
│  └──────────────────────────────────────┘                  │
└─────────────────────────────────────────────────────────────┘
```

---

## 实现状态

> **重要**: 查看模块实现状态请阅读 [IMPLEMENTATION_STATUS.md](IMPLEMENTATION_STATUS.md)

该文档标注了每个模块的实现情况：
- ✅ 完整实现 - 有实际代码，逻辑完整
- 🔶 部分实现 - 有代码但需完善
- 📋 框架占位 - 定义接口但实现为空
- ⏳ 待实现 - 仅有注释，需从头开发

---

## 相关文档

| 文档 | 位置 | 描述 |
|------|------|------|
| 实现状态 | [IMPLEMENTATION_STATUS.md](IMPLEMENTATION_STATUS.md) | 模块实现情况 |
| 项目规范 | `PROJECT_SPEC.md` | 完整项目规范 |
| 规则汇总 | `RULES_AND_SKILLS.md` | 开发规则速查 |

---

**维护者**: FrameGeneration Team
