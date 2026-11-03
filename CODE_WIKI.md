# FrameGeneration 项目 Code Wiki

> 本文档为 FrameGeneration FSR3 Mod 项目的完整代码文档，包含项目架构、模块职责、关键类说明、依赖关系和运行方式。

## 目录

- [1. 项目概述](#1-项目概述)
- [2. 项目架构](#2-项目架构)
- [3. Java 层模块详解](#3-java-层模块详解)
- [4. C++ 原生层模块详解](#4-c-原生层模块详解)
- [5. Mixin 注入层](#5-mixin-注入层)
- [6. JNI 桥接层](#6-jni-桥接层)
- [7. 着色器资源](#7-着色器资源)
- [8. 构建系统](#8-构建系统)
- [9. 核心渲染数据流](#9-核心渲染数据流)
- [10. 关键设计模式](#10-关键设计模式)
- [11. 性能目标](#11-性能目标)
- [12. 项目运行方式](#12-项目运行方式)

---

## 1. 项目概述

| 属性 | 值 |
|------|---|
| **Mod ID** | `framegeneration` |
| **版本** | 1.2.0 |
| **Minecraft** | 1.20.1 |
| **Forge** | 47.4.16 |
| **Java** | 17 |
| **C++ 标准** | C++17/20 |
| **许可证** | MIT |
| **目标** | 将 AMD FidelityFX Super Resolution (FSR 1-4) 集成到 Minecraft，实现 AI 超分辨率和帧生成 |

### 核心功能

- **FSR1-4 超分辨率**: 支持从 FSR 1.0 到 FSR 4.0 (AI) 的多种升级算法
- **帧生成**: 可选的帧插值功能，提升游戏流畅度
- **运动矢量生成**: 自动计算场景中物体的运动方向
- **深度缓冲集成**: 与 Minecraft 渲染管线深度集成
- **UI 分离**: 将游戏 UI 独立渲染，避免 FSR 处理导致的模糊
- **零拷贝架构**: 通过 GL-Vulkan 互操作实现零拷贝渲染

### 技术栈

```
Java 层 (Mixin + Forge)          C++ 原生层 (Vulkan + FidelityFX SDK)
├── Minecraft 1.20.1             ├── Vulkan SDK 1.4.341.1
├── Forge 47.4.16                ├── FFX SDK 3.0.4
├── Mixin 0.8.5                 ├── C++17/20
└── Log4j2                      └── JNI
```

---

## 2. 项目架构

### 高层次架构图

```
+------------------------------------------------------------------+
|                   Minecraft 1.20.1 + Forge 47                     |
+------------------------------------------------------------------+
|  Java 层 (Mixin 拦截 + 管理逻辑)                                    |
|  +----------+  +-----------+  +-----------+  +-------------+       |
|  |  Mixin    |  | FSR3Manager|  | FSR3Native|  | Config/HUD  |      |
|  | Hooks     |->|  Manager   |->|  JNI Bridge|  |  Config/UI  |     |
|  +----------+  +-----------+  +-----+-----+  +-------------+       |
|                                      | JNI                      |
+---------------------------------------+---------------------------+
|  C++ 原生层 (Vulkan + FidelityFX)                                  |
|  +--------------------------------------------------------------+ |
|  |        fsr3_vulkanmod.dll / fsr_native.dll                    |  |
|  |  +---------+ +---------+ +---------+ +--------------+         |  |
|  |  | Vulkan  | | GL/VK   | | FSR3    | | FSR4 Module  |         |  |
|  |  | Backend | | Interop | | Core    | | (AI/NN)      |         |  |
|  |  +---------+ +---------+ +---------+ +--------------+         |  |
|  |  +---------+ +---------+ +---------------------------+        |  |
|  |  |FidelityFX| |ZeroCopy| | Official SDK (FSR1-4)   |         |  |
|  |  | Official | | Impl   | | ffx_official static lib |         |  |
|  |  +---------+ +---------+ +---------------------------+       |  |
|  +--------------------------------------------------------------+ |
+------------------------------------------------------------------+
```

### 目录结构

```
framegeneration/
├── src/main/
│   ├── java/                    # Java 源代码
│   │   └── com/framegeneration/
│   │       ├── FSR3Mod.java              # @Mod 入口点
│   │       ├── config/                    # 配置模块
│   │       │   ├── FSR3Config.java       # Forge 配置注册
│   │       │   ├── FSR3ConfigScreen.java # 配置界面
│   │       │   ├── FSR3Constants.java    # 常量定义
│   │       │   └── PathConstants.java    # 路径常量
│   │       ├── fsr/                       # FSR 统一管理层
│   │       │   ├── FSRUnifiedManager.java
│   │       │   ├── FSRNative.java
│   │       │   ├── FSR2Context.java
│   │       │   ├── FSRAdapter.java
│   │       │   ├── OfficialFSRManager.java
│   │       │   └── FSRPerformanceStats.java
│   │       ├── fsr3/                      # FSR3 核心模块 (~80+ 类)
│   │       │   ├── FSR3Native.java        # JNI 桥接类 (100+ native 方法)
│   │       │   ├── FSR3Manager.java       # 全局管理器 (单例)
│   │       │   ├── SelfContainedNativeLoader.java  # 原生库加载器
│   │       │   ├── FSR3NativeBridge.java  # JNI 桥接辅助
│   │       │   ├── FSR3Renderer.java      # FSR3 渲染器
│   │       │   ├── FSR3Upscaler.java      # 超分辨率管理器
│   │       │   ├── FSR3FrameGeneration.java # 帧生成器
│   │       │   ├── FSR4Manager.java       # FSR4 管理器
│   │       │   ├── FSRHardwareManager.java # 硬件检测
│   │       │   ├── FSR3ErrorRecovery.java # 错误恢复
│   │       │   ├── FSR3FallbackManager.java # 降级管理
│   │       │   ├── ZeroCopyFSRRenderer.java # 零拷贝渲染器
│   │       │   ├── ZeroCopyFrameSync.java   # 零拷贝帧同步
│   │       │   ├── AdaptiveFramePacingController.java # 自适应帧节奏
│   │       │   ├── SemaphorePool.java     # 信号量池
│   │       │   ├── EnhancedSemaphoreManager.java # 增强信号量管理
│   │       │   ├── AsyncFrameSync.java     # 异步帧同步
│   │       │   ├── FSR4AIModelLoader.java # FSR4 AI 模型加载器
│   │       │   ├── HybridFSR4Manager.java  # 混合 FSR4 管理器
│   │       │   ├── backend/VulkanBackend.java    # Vulkan 后端
│   │       │   ├── context/FSR3ContextManager.java # 上下文管理
│   │       │   ├── coordinator/FSR3RenderCoordinator.java # 渲染协调
│   │       │   ├── debug/DebugVisualization.java # 调试可视化
│   │       │   ├── framegen/FrameGenerator.java # 帧生成
│   │       │   ├── fsr4/FSR4Pipeline.java       # FSR4 管线
│   │       │   ├── glstate/                     # GL 状态
│   │       │   ├── interop/GLInterop.java       # 互操作
│   │       │   ├── matrix/MatrixManager.java    # 矩阵管理
│   │       │   ├── official/FSR3OfficialFrameGen.java # 官方 SDK
│   │       │   ├── official/FidelityFXOfficialSDK.java
│   │       │   ├── performance/PerformanceMonitor.java # 性能监控
│   │       │   ├── resource/ResourceManager.java      # 资源管理
│   │       │   ├── sync/SyncManager.java             # 同步管理
│   │       │   ├── ui/UICompositor.java              # UI 合成
│   │       │   ├── upscale/UpscaleManager.java       # 超分辨率
│   │       │   └── fallback/SmartFallbackManager.java # 降级管理
│   │       ├── command/FSR3Commands.java     # /fsr3 命令
│   │       ├── gpu/                          # GPU 模块
│   │       │   ├── GPUProfileManager.java    # GPU 性能分析
│   │       │   ├── GPUProfileCommands.java   # GPU 配置命令
│   │       │   └── FrameGenInterceptor.java  # 帧生成拦截
│   │       ├── hud/FSR3PerformanceHUD.java   # 性能 HUD 叠加层
│   │       ├── input/                        # 输入模块
│   │       │   ├── FSR3HotkeyManager.java    # 热键管理
│   │       │   └── FSRInputHandler.java
│   │       ├── mixin/                        # Mixin 注入层 (~14 类)
│   │       │   ├── MixinGameRenderer.java   # 游戏渲染拦截
│   │       │   ├── MixinLevelRenderer.java  # 场景渲染拦截
│   │       │   ├── MixinCamera.java         # 相机矩阵捕获
│   │       │   ├── MixinGuiGraphics.java    # UI 分离
│   │       │   ├── MixinUISeparation.java   # UI 分离逻辑
│   │       │   ├── MixinBlockRenderer.java  # 方块渲染
│   │       │   ├── MixinModelBlockRenderer.java
│   │       │   ├── MixinEntityRenderer.java # 实体渲染
│   │       │   ├── MixinParticleEngine.java # 粒子渲染
│   │       │   ├── MixinMotionVectorGeneration.java
│   │       │   ├── MixinFSRRenderPipeline.java
│   │       │   ├── MixinWindowAccessor.java # 窗口访问器
│   │       │   ├── MixinMinecraftAccessor.java
│   │       │   ├── MixinUnifiedFSRRender.java
│   │       │   └── MixinOfficialFSRIntegration.java
│   │       ├── render/                       # 渲染辅助模块
│   │       │   ├── FSRRenderer.java, FSRFrameBuffer.java
│   │       │   ├── FSRRenderTarget.java, FSRShaderManager.java
│   │       │   ├── FSROpticalFlow.java, FSRMotionVectorGenerator.java
│   │       │   ├── FSRTemporalAccumulator.java
│   │       │   └── GLStateManager.java, RenderTargetHelper.java
│   │       └── util/                         # 工具模块
│   │           ├── MinecraftHelper.java
│   │           ├── MathUtils.java
│   │           └── RenderTargetHelper.java
│   ├── cpp/                         # C++ 原生源代码
│   │   ├── CMakeLists.txt            # CMake 构建配置
│   │   ├── fsr4/                     # FSR4 专用模块
│   │   │   ├── fsr4_context.cpp/h, fsr4_dispatch.cpp/h
│   │   │   ├── fsr4_vulkan_backend.cpp/h, fsr4_vulkan_adapter.cpp/h
│   │   │   ├── fsr4_shader_compiler.cpp/h, fsr4_jni.cpp
│   │   │   ├── fsr4_hardware_detection.cpp/h (RDNA tiers)
│   │   │   ├── fsr4_late_latching.cpp/h, fsr4_present_mode.cpp/h
│   │   │   ├── fsr4_dwm_bypass.cpp/h, fsr4_frame_pacing.cpp/h
│   │   │   ├── fsr4_inference_profiler.cpp/h, fsr4_error_recovery.cpp/h
│   │   │   ├── fsr4_neural_radiance_cache.cpp/h
│   │   │   ├── fsr4_ray_denoiser.cpp/h, fsr4_ml_impl.cpp
│   │   │   ├── fsr4_official_api.cpp, fsr4_ml_integration.cpp
│   │   │   ├── INTEGRATION_REPORT.md
│   │   │   └── driver/fsr4_driver_interface.cpp/h, fsr4_model_selection.cpp/h
│   │   ├── Vulkan 后端
│   │   │   ├── fsr3_vulkan_base.cpp/h, fsr3_vulkan_backend.cpp/h
│   │   │   ├── fsr3_vulkan_device.cpp/h, fsr3_vulkan_foundation.cpp/h
│   │   │   ├── fsr3_vulkan_memory.cpp/h, fsr3_vulkan_utils.cpp/h
│   │   │   ├── fsr3_vulkan_upscaler.cpp/h, fsr3_backend_vk.cpp/h
│   │   │   ├── vulkan_context_impl.cpp, vulkan_resource_manager.cpp/h
│   │   │   └── vulkan_shared_image.cpp
│   │   ├── GL-Vulkan 互操作
│   │   │   ├── gl_vulkan_interop.cpp/h, gl_vulkan_texture_manager.cpp/h
│   │   │   ├── gl_hook_manager.cpp/h, gl_vk_resource_mapper.cpp/h
│   │   │   ├── gl_shader_converter.cpp/h, gl_pipeline_manager.cpp/h
│   │   │   ├── ffx_opengl_backend.cpp/h, zero_copy_import.cpp
│   │   │   └── fsr3_cross_platform_interop.cpp/h
│   │   ├── FSR3 核心功能
│   │   │   ├── fsr3_context.cpp/h, fsr3_manager.cpp/h
│   │   │   ├── fsr3_core_manager.cpp/h, fsr3_core_functions.cpp
│   │   │   ├── fsr3_globals.cpp/h, fsr3_state_manager.cpp/h
│   │   │   ├── fsr3_command_buffer.cpp/h, fsr3_resource_manager.cpp/h
│   │   │   ├── fsr3_texture_sharing.cpp/h, fsr3_shader_compiler.cpp/h
│   │   │   └── fsr3_integration_manager.cpp/h
│   │   ├── FSR3 渲染管线
│   │   │   ├── fsr3_render_pipeline.cpp/h, fsr3_frame_generation_manager.cpp/h
│   │   │   ├── fsr3_temporal_framegen.cpp, fsr3_camera_jitter.cpp/h
│   │   │   ├── fsr3_projection_jitter.cpp/h, fsr3_motion_vector_generator.cpp/h
│   │   │   ├── fsr3_depth_manager.cpp/h, fsr3_reactive_mask.cpp/h
│   │   │   ├── fsr3_reactive_mask_impl.cpp, fsr3_reactive_mask_generator.cpp/h
│   │   │   ├── fsr3_ui_separation.cpp/h, fsr3_ui_compositor.cpp/h
│   │   │   ├── fsr3_debug_visualization.cpp/h, fsr3_performance_profiler.cpp/h
│   │   │   ├── framegen_interceptor.cpp, afmf_core.h
│   │   │   └── fsr3_anti_lag.cpp/h
│   │   ├── FSR 版本实现
│   │   │   ├── fsr1_upscale.cpp/h, fsr1_official_api.cpp
│   │   │   ├── fsr2_vulkan.cpp/h, fsr2_temporal_upscale.cpp/h
│   │   │   ├── fsr4_official_api.cpp, fsr4_ml_impl.cpp, fsr4_ml.h
│   │   │   ├── fsr4_ml_integration.cpp, fsr3_official_backend.cpp
│   │   │   ├── fsr3_official_framegen.h, fsr3_sdk_integration.cpp/h
│   │   │   └── fsr_all_versions.cpp/h, fsr3_lightweight_nn.cpp
│   │   ├── 零拷贝实现
│   │   │   ├── fsr3_zerocopy_impl.cpp/h, async_frame_sync.cpp/h
│   │   │   └── async_layout_transition.cpp/h
│   │   ├── 性能与优化
│   │   │   ├── smart_pipeline_cache.cpp/h, render_target_manager.cpp/h
│   │   │   ├── command_buffer_pool.cpp/h, dynamic_descriptor_pool.cpp/h
│   │   │   ├── fsr3_memory_pool.cpp/h, frame_prediction.cpp/h
│   │   │   ├── matrix_capture.cpp/h, amd_gpu_profile_manager.cpp/h
│   │   │   ├── fsr3_hardware_detection.cpp/h, fsr3_async_compute_manager.cpp/h
│   │   │   ├── fsr3_hybrid_spinlock.cpp/h, afmf_jni.cpp
│   │   │   └── ffx_opengl_backend.cpp/h
│   │   ├── JNI 桥接层
│   │   │   ├── fsr3_jni_bridge.cpp (100+ 方法), fsr3_jni_bridge_extended.cpp
│   │   │   ├── fsr3_jni_init.cpp, fsr_jni_impl.cpp, fsr3_native_bridge.cpp
│   │   │   └── fsr3_native_interface.h, fsr3_native.h, fsr3_common.h
│   │   ├── 通用定义头文件
│   │   │   ├── fsr3_constants.h, fsr3_state.h, fsr3_threading.h
│   │   │   ├── fsr3_error_handler.h, fsr3_error_handling.cpp/h
│   │   │   ├── fsr3_logging.h, fsr3_math_utils.h
│   │   │   ├── fsr3_vulkan_raii.h, fsr3_vulkan_scratch_buffer.h
│   │   │   ├── fsr3_opengl_helpers.cpp/h, fsr3_shared_resources.h
│   │   │   ├── fsr3_interface_impl.cpp, fsr3_real_implementation.h
│   │   │   ├── fsr3_complete_implementation.h, fsr3_context_impl.h
│   │   │   ├── fsr3_context_unified.h, fsr3_framegen_api.h
│   │   │   ├── fsr3_motion_vector_generator_impl.h
│   │   │   ├── fsr3_vulkan_interop_new.h, fsr3_command_manager.h
│   │   │   └── fence_pool.h
│   │   ├── FSR1 着色器
│   │   │   ├── fsr1_easu_compute.glsl, fsr1_rcas_compute.glsl
│   │   │   └── fsr3_anti_lag.cpp/h
│   │   └── lib/                    # 预编译 FFX 库
│   │       ├── ffx_backend_vk_x64.lib, ffx_fsr1_x64.lib
│   │       ├── ffx_fsr2_x64.lib, ffx_fsr3_x64.lib
│   │       ├── ffx_fsr3upscaler_x64.lib, ffx_frameinterpolation_x64.lib
│   │       ├── ffx_opticalflow_x64.lib, ffx_spd_x64.lib
│   └── resources/                 # 资源文件
│       ├── shaders/
│       │   ├── spirv/            # SPIR-V 预编译着色器
│       │   │   ├── fsr3_upscale.comp.spv
│       │   │   ├── fsr3_frame_generation.spv
│       │   │   ├── fsr3_optical_flow_compute.spv
│       │   │   ├── fsr4_ai_upscale.spv
│       │   │   ├── fsr1_easu_complete.spv, fsr1_rcas_complete.spv
│       │   │   ├── fsr2_temporal_accumulate.spv
│       │   │   ├── fsr3_motion_vector*.spv, fsr3_rcas.spv
│       │   │   ├── fsr3_easu.spv, fsr3_fcpg.spv, fsr3_debug_visualization.spv
│       │   │   ├── fsr3_ui_composite.spv, fsr3_vertex_motion.spv
│       │   │   ├── fsr3_temporal_accumulate.spv, fsr3_fullscreen.spv
│       │   │   ├── fsr3_reactive_mask.spv, fsr3_optical_flow_advanced.spv
│       │   │   ├── depth_linearize.spv, late_latch*.spv
│       │   │   ├── motion_vector*.spv, reactive_mask_detect.spv
│       │   │   └── ... (30+ .spv 文件)
│       │   └── GLSL 源文件 (fsr3_upscale.glsl, fsr3_frame_interpolation.glsl/comp
│       │       fsr4_ai_upscale.comp, depth_linearize.comp, 等)
│       ├── models/               # FSR4 AI 模型 (6 个变体)
│       │   ├── fsr4_model_v07_i8_quality/ (pre.hlsl, post.hlsl
│       │   │   passes_1080/2160/4320.hlsl, initializers.bin)
│       │   ├── fsr4_model_v07_i8_balanced/
│       │   ├── fsr4_model_v07_i8_performance/
│       │   ├── fsr4_model_v07_i8_ultraperf/
│       │   ├── fsr4_model_v07_i8_native/
│       │   └── fsr4_model_v07_i8_drs/
│       ├── native/windows/x64/   # 原生库
│       │   ├── fsr3_vulkanmod.dll  (主 DLL)
│       │   ├── fsr_native.dll      (备用 DLL)
│       │   ├── amd_fidelityfx_*.dll (FFX SDK 库)
│       │   └── nvngx_dlss.dll     (DLSS, AFMF)
│       ├── mixins.framegeneration.json # Mixin 配置
│       ├── META-INF/mods.toml    # Mod 配置
│       ├── assets/framegeneration/  # 资源资产
│       │   ├── lang/en_us.json, zh_cn.json
│       │   └── shaders/ (depth_linearize.comp, motion_vector_compute.comp
│       │       reactive_mask_compute.comp)
│       └── pack.mcmeta           # 资源包元数据
├── amdsdk/                     # AMD SDK
├── archived_cpp/               # 归档的 C++ 代码
├── build.gradle               # Gradle 构建配置
├── CMakeLists.txt             # CMake 构建配置
├── gradle.properties          # Gradle 属性
├── gradlew, gradlew.bat       # Gradle 包装脚本
├── CMake-Level0.txt
├── BUILD_LEVELS.md
├── PROJECT_SPEC.md
├── TOOLS.md, AGENTS.md
├── docs/                      # 文档
├── scripts/                   # 脚本
└── config/                    # 配置 (checkstyle, spotbugs)
```

---

## 3. Java 层模块详解

### 3.1 入口与配置模块

#### FSR3Mod.java — @Mod 入口点

负责模组初始化、事件注册、GPU 配置初始化和文件完整性检查。

| 方法 | 职责 |
|------|------|
| `onCommonSetup()` | 注册 Forge 配置 |
| `onClientSetup()` | 检测原生库加载、注册 FSRUnifiedManager |
| `onLoadComplete()` | 打印 FSR 版本信息 |
| `onRegisterKeyMappings()` | 注册热键映射 |
| `onClientTick()` | 每 tick 初始化 GPU Profile Manager 和热键处理 |
| `onRegisterCommands()` | 注册 `/fsr3` 命令 |
| `cleanup()` | 关闭时清理所有资源 |

#### FSR3Config.java — Forge 配置

配置项定义：

| 配置项 | 类型 | 默认值 | 说明 |
|--------|------|--------|------|
| `ENABLE_FSR3` | Boolean | true | 启用/禁用 FSR3 |
| `FSR_VERSION` | Enum | FSR3 | FSR 版本选择 (OFF/FSR1/FSR2/FSR3/FSR4) |
| `FSR3_QUALITY` | Enum | ULTRA_QUALITY | 质量预设 |
| `FSR3_RENDER_SCALE` | Double | 0.85 | 渲染缩放因子 (0.5-2.0) |
| `FSR3_SHARPNESS` | Double | 0.25 | 锐化强度 (0.0-1.0) |
| `ENABLE_CAS` | Boolean | true | 启用对比度自适应锐化 |
| `ENABLE_FSR3_FRAME_GEN` | Boolean | false | 启用帧生成 |
| `ENABLE_AUTO_FALLBACK` | Boolean | true | 启用自动降级 |
| `ENABLE_ZERO_COPY` | Boolean | true | 启用零拷贝 |
| `MOTION_SENSITIVITY` | Double | 0.5 | 帧生成运动敏感度 (0.0-1.0) |
| `ENABLE_REACTIVE_MASK` | Boolean | true | 启用透明物体响应掩码 |
| `ENABLE_UI_SEPARATION` | Boolean | true | 启用 UI 分离 |

质量预设 (`FSR3Quality` 枚举)：

| 预设 | 渲染缩放 |
|------|----------|
| ULTRA_QUALITY | 0.85 |
| QUALITY | 0.67 |
| BALANCED | 0.59 |
| PERFORMANCE | 0.50 |
| ULTRA_PERFORMANCE | 0.33 |
| NATIVE | 1.0 |
| CUSTOM | 可变 |

#### FSR3Constants.java — 常量定义

定义分辨率范围、缩放比例等常量。

### 3.2 JNI 桥接核心

#### FSR3Native.java — 核心 JNI 桥接类

包含 **100+ native 方法声明**，通过内部 Facade 类分类：

| Facade 类 | 职责 |
|-----------|------|
| `BackendFacade` | Vulkan 后端初始化/清理 |
| `ContextFacade` | FSR3 上下文创建/销毁/更新 |
| `FSR4Facade` | FSR4 特定功能 |
| `FrameGenFacade` | 帧生成分发 |
| `UpscaleFacade` | 超分辨率分发 |
| `UIFacade` | UI 分离/合成 |
| `DepthFacade` | 深度缓冲系统 |
| `GLFacade` | GL 纹理导入/资源映射 |
| `SyncFacade` | 信号量/时间线同步 |
| `DebugFacade` | 调试/诊断 |
| `MatrixFacade` | 视图/投影矩阵 |
| `ResourceFacade` | Vulkan 内存/图像管理 |
| `Safe` | 安全/错误恢复 |

关键 JNI 方法签名示例：

```java
// Vulkan 后端
public static native long[] initializeVulkanBackend();
public static native void shutdown();
public static native boolean waitDeviceIdle(long device);

// 上下文管理
public static native long createFSR3Context(long vkInstance, long physicalDevice, long device,
                                            int renderWidth, int renderHeight,
                                            int displayWidth, int displayHeight,
                                            boolean frameGenEnabled);
public static native void destroyFSR3Context(long contextHandle);

// 帧分发
public static native boolean dispatchFSR3(long contextHandle, long colorTexture,
                                          long depthTexture, long motionVectorTexture,
                                          long outputTexture);
public static native boolean dispatchUpscale(long colorTexture, long depthTexture,
                                             long motionTexture, long outputTexture,
                                             float jitterX, float jitterY, int frameIndex);

// GL-Vulkan 互操作
public static native int importGLTexture(long contextHandle, int glTextureId, int width, int height, int target);
public static native int getOrCreateVKImageForGLTexture(int glTexture, int width, int height);

// 同步
public static native long createVulkanSharedSemaphore();
public static native void signalSemaphore(long value, int texture);
public static native boolean waitSemaphore(long value, int texture, long timeoutNs);

// 矩阵
public static native void setMVPMatrices(float[] viewMatrix, float[] projMatrix);
public static native void setPreviousMVPMatrices(float[] viewMatrix, float[] projMatrix);
```

#### SelfContainedNativeLoader.java — 自包含原生库加载器

负责从 JAR 资源中提取并加载原生 DLL：

```java
public static boolean loadNativeLibrary() {
    // 1. 从 JAR 中提取 fsr3_vulkanmod.dll 到临时目录
    // 2. 加载 DLL 依赖 (Visual C++ Runtime, Vulkan SDK)
    // 3. 调用 System.load() 加载主 DLL
    // 4. 验证关键符号是否存在
    // 5. 返回加载结果
}
```

### 3.3 FSR3 核心子模块

#### FSR3Manager.java — 全局管理器 (单例)

管理初始化/关闭/分辨率/质量模式的核心类。

#### FSR4Manager.java — FSR4 AI 管理器

| 方法 | 职责 |
|------|------|
| `initialize()` | 初始化 FSR4 上下文 |
| `processFrame()` | 处理 AI 超分辨率 |
| `shutdown()` | 关闭并清理 |

#### HybridFSR4Manager.java — 混合 FSR4 管理器

支持 FSR4 原生模式和模拟模式，根据 GPU 硬件自动选择。

#### FSRHardwareManager.java — 硬件检测

检测 GPU 能力，选择合适的 FSR 版本：

```
RDNA4 Native FSR4 → RDNA3 Simulated FSR4 → Generic Compute FSR3 → Fallback FSR2
```

#### FSR3ErrorRecovery.java — 错误恢复

| 方法 | 职责 |
|------|------|
| `handleVulkanError()` | Vulkan 错误恢复 |
| `handleOutOfMemory()` | 内存不足处理 |
| `recreateContext()` | 重建 FSR3 上下文 |

#### FSR3FallbackManager.java — 降级管理

FSR 版本降级链：FSR 4.0 → FSR 3.1 → FSR 3.0 → FSR 2 → FSR 1 → 禁用

### 3.4 渲染子模块

#### ZeroCopyFSRRenderer.java — 零拷贝 FSR 渲染器

核心渲染流程：

```java
public void renderFrame(...) {
    // 1. GL 渲染完成 → 信号量
    // 2. Vulkan 分发 FSR (零拷贝读取 GL 纹理)
    // 3. Vulkan 渲染完成 → 信号量
    // 4. 合成到屏幕
}
```

#### UpscaleManager.java — 超分辨率管理

| 方法 | 职责 |
|------|------|
| `createUpscalerContext()` | 创建 FFX 超分辨率上下文 |
| `dispatchUpscale()` | 分发超分辨率计算 |
| `updateSharpness()` | 更新锐化参数 |

#### FrameGenerator.java — 帧生成器

| 方法 | 职责 |
|------|------|
| `generateFrame()` | 生成插值帧 |
| `getBlendFactor()` | 获取混合因子 |

#### DebugVisualization.java — 调试可视化

支持显示：运动矢量、光流场、深度缓冲、响应掩码、FPS 对比。

### 3.5 同步子模块

#### SyncManager.java — 同步管理器

| 方法 | 职责 |
|------|------|
| `acquireFrame()` | 获取帧锁 |
| `releaseFrame()` | 释放帧锁 |
| `waitForVulkan()` | 等待 Vulkan 完成 |

#### ZeroCopyFrameSync.java — 零拷贝帧同步

基于 `GL_EXT_semaphore` 实现 GPU 间零拷贝同步。

#### SemaphorePool.java — 信号量池

预分配信号量，避免运行时分配开销。

### 3.6 其他关键模块

| 类 | 包/职责 |
|----|---------|
| `MatrixManager` | `matrix/` - 管理视图/投影矩阵历史 |
| `SharedResourceManager` | `resource/` - 跨 FSR 版本共享资源 |
| `VulkanBackend` | `backend/` - Vulkan 后端 Java 端管理 |
| `FSR3RenderCoordinator` | `coordinator/` - 渲染协调器 |
| `UICompositor` | `ui/` - UI 合成器 |
| `FSR4AIModelLoader` | FSR4 AI 模型加载 |
| `PerformanceMonitor` | `performance/` - 性能监控 |
| `FSR3Commands` | `command/` - `/fsr3` 命令 |
| `GPUProfileManager` | `gpu/` - GPU 性能分析 |
| `FSR3HotkeyManager` | `input/` - 热键管理 |
| `FSR3PerformanceHUD` | `hud/` - 性能 HUD 叠加层 |
| `FSR3FileIntegrityChecker` | 文件完整性检查 |

---

## 4. C++ 原生层模块详解

### 4.1 构建产物

两个 DLL：
- **`fsr3_vulkanmod.dll`** — 主 DLL，Java 通过 JNI 加载
- **`fsr_native.dll`** — 备用 DLL（相同源码，不同链接）

### 4.2 CMake 静态库

| 库 | 源码 | 职责 |
|----|------|------|
| `fsr3_compiler_flags` | 接口库 | 统一编译器标志/定义 |
| `fsr_shared` | GL 互操作代码 | OpenGL-Vulkan 互操作、GL 钩子、纹理管理 |
| `ffx_official` | FidelityFX SDK 源码 | 官方 FSR1/2/3/FI/OF/SPD 组件 + VK 后端 |

### 4.3 Vulkan 后端

| 文件 | 职责 |
|------|------|
| `fsr3_vulkan_base.cpp/h` | Vulkan 基础设施 (instance/device/queue) |
| `fsr3_vulkan_backend.cpp/h` | Vulkan 后端实现 |
| `fsr3_vulkan_device.cpp/h` | Vulkan 设备管理 |
| `fsr3_vulkan_foundation.cpp/h` | Vulkan 基础工具 |
| `fsr3_vulkan_memory.cpp/h` | Vulkan 内存管理 |
| `fsr3_vulkan_utils.cpp/h` | Vulkan 工具函数 |
| `fsr3_vulkan_upscaler.cpp/h` | Vulkan 超分辨率 |
| `fsr3_backend_vk.cpp/h` + `_complete` | Vulkan 后端 (完整版) |
| `vulkan_context_impl.cpp` | Vulkan 上下文实现 |
| `vulkan_resource_manager.cpp/h` | Vulkan 资源管理 |
| `vulkan_shared_image.cpp` | Vulkan 共享图像 |

### 4.4 GL-Vulkan 互操作

| 文件 | 职责 |
|------|------|
| `gl_vulkan_interop.cpp/h` | GL-Vulkan 互操作核心 |
| `gl_vulkan_texture_manager.cpp/h` | GL-Vulkan 纹理管理 |
| `gl_hook_manager.cpp/h` | GL 函数钩子 |
| `gl_vk_resource_mapper.cpp/h` | GL-VK 资源映射 |
| `gl_shader_converter.cpp/h` | GL 着色器转换 |
| `gl_pipeline_manager.cpp/h` | GL 管线管理 |
| `ffx_opengl_backend.cpp/h` | FFX OpenGL 后端 |
| `zero_copy_import.cpp` | 零拷贝纹理导入 |
| `fsr3_cross_platform_interop.cpp/h` | 跨平台互操作 |

### 4.5 FSR3 核心功能

| 文件 | 职责 |
|------|------|
| `fsr3_context.cpp/h` | FSR3 上下文 |
| `fsr3_manager.cpp/h` | FSR3 管理器 |
| `fsr3_core_manager.cpp/h` | FSR3 核心管理器 |
| `fsr3_core_functions.cpp` | FSR3 核心函数 |
| `fsr3_globals.cpp/h` | FSR3 全局状态 |
| `fsr3_state_manager.cpp/h` | FSR3 状态管理 |
| `fsr3_command_buffer.cpp/h` | 命令缓冲管理 |
| `fsr3_resource_manager.cpp/h` | 资源管理 |
| `fsr3_texture_sharing.cpp/h` | 纹理共享 |
| `fsr3_shader_compiler.cpp/h` | 着色器编译 |
| `fsr3_integration_manager.cpp/h` | 集成管理 |

### 4.6 FSR3 渲染管线

| 文件 | 职责 |
|------|------|
| `fsr3_render_pipeline.cpp/h` | 渲染管线 |
| `fsr3_frame_generation_manager.cpp/h` | 帧生成管理 |
| `fsr3_temporal_framegen.cpp` | 时间帧生成 |
| `fsr3_camera_jitter.cpp/h` | 相机抖动 |
| `fsr3_projection_jitter.cpp/h` | 投影抖动 |
| `fsr3_motion_vector_generator.cpp/h` | 运动矢量生成 |
| `fsr3_depth_manager.cpp/h` | 深度缓冲管理 |
| `fsr3_reactive_mask.cpp/h` + `_impl` + `_generator` | 响应掩码 |
| `fsr3_ui_separation.cpp/h` | UI 分离 |
| `fsr3_ui_compositor.cpp/h` | UI 合成 |
| `fsr3_debug_visualization.cpp/h` | 调试可视化 |
| `fsr3_performance_profiler.cpp/h` | 性能分析 |
| `framegen_interceptor.cpp` | 帧生成拦截 (DLSS masquerade DLL) |
| `fsr3_anti_lag.cpp/h` | 抗延迟 |
| `afmf_core.h` | AFMF 核心 |

### 4.7 FSR 版本实现

| 文件 | 职责 |
|------|------|
| `fsr1_upscale.cpp/h` | FSR1 EASU/RCAS |
| `fsr1_official_api.cpp` | FSR1 官方 API 包装 |
| `fsr2_vulkan.cpp/h` | FSR2 Vulkan 实现 |
| `fsr2_temporal_upscale.cpp/h` | FSR2 时间超分辨率 |
| `fsr4_official_api.cpp` | FSR4 官方 API |
| `fsr4_ml_impl.cpp` / `fsr4_ml.h` | FSR4 ML 实现 |
| `fsr4_ml_integration.cpp` | FSR4 ML 集成 |
| `fsr3_official_backend.cpp` | 官方后端 |
| `fsr3_official_framegen.h` | 官方帧生成 |
| `fsr3_sdk_integration.cpp/h` | SDK 集成 |
| `fsr_all_versions.cpp/h` | FSR 版本统一管理 |
| `fsr3_lightweight_nn.cpp` | 轻量级神经网络 |

### 4.8 FSR4 专用模块 (fsr4/)

| 文件 | 职责 |
|------|------|
| `fsr4_context.cpp/h` | FSR4 上下文 |
| `fsr4_dispatch.cpp/h` | FSR4 分发 |
| `fsr4_vulkan_backend.cpp/h` | FSR4 Vulkan 后端 |
| `fsr4_vulkan_adapter.cpp/h` | FSR4 Vulkan 适配器 |
| `fsr4_shader_compiler.cpp/h` | FSR4 着色器编译 |
| `fsr4_inference_profiler.cpp/h` | AI 推理分析 |
| `fsr4_hardware_detection.cpp/h` | 硬件检测 (RDNA tiers) |
| `fsr4_late_latching.cpp/h` | 延迟锁存 |
| `fsr4_present_mode.cpp/h` | 呈现模式 |
| `fsr4_dwm_bypass.cpp/h` | DWM 绕过 |
| `fsr4_frame_pacing.cpp/h` | 帧节奏控制 |
| `fsr4_motion_vector_scale.cpp/h` | 运动矢量缩放 |
| `fsr4_jni.cpp` | FSR4 JNI 方法 |
| `fsr4_error_recovery.cpp/h` | 错误恢复 |
| `fsr4_neural_radiance_cache.cpp/h` | 神经辐射缓存 |
| `fsr4_ray_denoiser.cpp/h` | 光线去噪 |
| `fsr4_strapdown_inertial_system.cpp/h` | 捷联惯性系统 |
| `fsr4_log.h`, `fsr4_changelog.h`, `fsr4_version_info.h` | 日志/版本 |
| `INTEGRATION_REPORT.md` | 集成报告 |
| `driver/fsr4_driver_interface.cpp/h` | 驱动接口 |
| `driver/fsr4_model_selection.cpp/h` | AI 模型选择 |

### 4.9 零拷贝实现

| 文件 | 职责 |
|------|------|
| `fsr3_zerocopy_impl.cpp/h` | 零拷贝 FSR3 实现 |
| `zero_copy_import.cpp` | 零拷贝纹理导入 |
| `async_frame_sync.cpp/h` | 异步帧同步 |
| `async_layout_transition.cpp/h` | 异步布局转换 |

### 4.10 性能与优化

| 文件 | 职责 |
|------|------|
| `smart_pipeline_cache.cpp/h` | 智能管线缓存 |
| `render_target_manager.cpp/h` | 渲染目标管理 |
| `command_buffer_pool.cpp/h` | 命令缓冲池 |
| `dynamic_descriptor_pool.cpp/h` | 动态描述符池 |
| `fsr3_memory_pool.cpp/h` | 内存池 |
| `frame_prediction.cpp/h` | 帧预测 |
| `matrix_capture.cpp/h` | 矩阵捕获 |
| `amd_gpu_profile_manager.cpp/h` | AMD GPU 配置管理 |
| `fsr3_hardware_detection.cpp/h` | 硬件检测 |
| `fsr3_async_compute_manager.cpp/h` | 异步计算管理 |
| `fsr3_hybrid_spinlock.cpp/h` | 混合自旋锁 |
| `afmf_jni.cpp` | AFMF JNI |

### 4.11 JNI 桥接层

| 文件 | 职责 |
|------|------|
| `fsr3_jni_bridge.cpp` | JNI 桥接核心 (100+ 方法实现) |
| `fsr3_jni_bridge_extended.cpp` | JNI 扩展方法 |
| `fsr3_jni_init.cpp` | JNI 初始化方法 |
| `fsr_jni_impl.cpp` | JNI 实现 |
| `fsr3_native_bridge.cpp` | 原生桥接 |

### 4.12 通用定义头文件

| 文件 | 职责 |
|------|------|
| `fsr3_native.h` | 原生方法声明 |
| `fsr3_native_interface.h` | 原生接口定义 |
| `fsr3_common.h` | 通用类型/宏定义 |
| `fsr3_constants.h` | 常量定义 |
| `fsr3_state.h` | 状态定义 |
| `fsr3_threading.h` | 线程原语定义 |
| `fsr3_error_handler.h` | 错误处理定义 |
| `fsr3_error_handling.cpp/h` | 错误处理实现 |
| `fsr3_logging.h` | 日志宏定义 |
| `fsr3_math_utils.h` | 数学工具函数 |
| `fsr3_opengl_helpers.cpp/h` | OpenGL 辅助函数 |
| `fsr3_vulkan_raii.h` | Vulkan RAII 包装 |
| `fsr3_vulkan_scratch_buffer.h` | Vulkan 临时缓冲 |
| `fsr3_shared_resources.h` | 共享资源定义 |
| `fsr3_interface_impl.cpp` | 接口实现 |
| `fsr3_real_implementation.h` | 真实实现 |
| `fsr3_complete_implementation.h` | 完整实现 |
| `fsr3_context_impl.h` | 上下文实现 |
| `fsr3_context_unified.h` | 统一上下文 |
| `fsr3_framegen_api.h` | 帧生成 API |
| `fsr3_motion_vector_generator_impl.h` | MV 生成实现 |
| `fsr3_vulkan_interop_new.h` | Vulkan 互操作 |
| `fsr3_command_manager.h` | 命令管理 |
| `fence_pool.h` | 栅栏池 |

---

## 5. Mixin 注入层

### 5.1 Mixin 配置文件

`mixins.framegeneration.json` 配置了 11 个客户端 Mixin：

```json
{
  "client": [
    "MixinBlockRenderer",
    "MixinModelBlockRenderer",
    "MixinParticleEngine",
    "MixinMotionVectorGeneration",
    "MixinCamera",
    "MixinUnifiedFSRRender",
    "MixinLevelRenderer",
    "MixinUISeparation",
    "MixinGameRenderer",
    "MixinMinecraftAccessor",
    "MixinWindowAccessor"
  ]
}
```

### 5.2 Mixin 详细说明

| Mixin | 目标类 | 拦截方法 | 职责 |
|-------|--------|----------|------|
| **MixinGameRenderer** | `GameRenderer` | `render()` | 帧开始/结束拦截，注入 FSR 渲染流程 |
| **MixinLevelRenderer** | `LevelRenderer` | `render()` | 场景渲染拦截 |
| **MixinCamera** | `Camera` | `getRotation()` | 相机矩阵捕获 |
| **MixinGuiGraphics** | `GuiGraphics` | `render()` | UI 分离 (FSR3 需要 3D 场景和 HUD 分离) |
| **MixinUISeparation** | UI 分离逻辑 | - | 将 HUD 渲染到独立纹理 |
| **MixinBlockRenderer** | `BlockRenderer` | `render()` | 深度缓冲捕获 |
| **MixinModelBlockRenderer** | `ModelBlockRenderer` | `render()` | 运动矢量标记 |
| **MixinEntityRenderer** | `EntityRenderer` | `render()` | 运动矢量生成辅助 |
| **MixinParticleEngine** | `ParticleEngine` | `render()` | 粒子渲染运动矢量标记 |
| **MixinMotionVectorGeneration** | 运动矢量生成 | - | MV 计算核心 |
| **MixinFSRRenderPipeline** | FSR 渲染管线 | - | 渲染管线控制 |
| **MixinWindowAccessor** | `Window` | `getHandle()` | 获取窗口句柄 |
| **MixinMinecraftAccessor** | `Minecraft` | `getInstance()` | 获取内部状态 |
| **MixinUnifiedFSRRender** | 统一 FSR 渲染 | - | 统一 FSR 渲染入口 |
| **MixinOfficialFSRIntegration** | 官方 FSR 集成 | - | 集成官方 FSR |

### 5.3 MixinGameRenderer 详细流程

`MixinGameRenderer.render()` 是核心渲染流程的入口点：

```
MixinGameRenderer.render() [HEAD]
  ├─ 保存 GL 状态
  ├─ 绑定自定义 FBO (低分辨率)
  ├─ 设置低分辨率视口
  └─ ↓
Minecraft Normal Render (低分辨率)
  └─ ↓
MixinGameRenderer.render() [RETURN]
  ├─ 信号量: GL 渲染完成 → Vulkan 可读取
  ├─ FSR3 Native 分发 (Vulkan 计算着色器)
  │   ├─ 运动矢量生成
  │   ├─ 深度膨胀
  │   ├─ 时间超分辨率 (FSR3 Upscaler)
  │   ├─ 帧插值 (可选)
  │   └─ UI 合成
  ├─ 信号量: Vulkan 完成 → GL 可读取
  ├─ Blit 到屏幕
  └─ 恢复 GL 状态
```

---

## 6. JNI 桥接层

### 6.1 桥接架构

```
Java 层 (FSR3Native.java)
        │
        │ native 方法调用
        ▼
    JNI 桥接 (fsr3_jni_bridge.cpp)
        │
        │ 转换参数 / 调用原生实现
        ▼
    C++ 原生层
    ├─ FSR3 上下文管理
    ├─ Vulkan 后端
    ├─ GL-Vulkan 互操作
    ├─ FSR1/2/3/4 实现
    └─ FidelityFX SDK
```

### 6.2 JNI 方法分类

**后端管理 (BackendFacade)**

```cpp
JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend(JNIEnv*, jclass);
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupVulkanBackend(JNIEnv*, jclass);
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_waitDeviceIdle(JNIEnv*, jclass, jlong device);
```

**上下文管理 (ContextFacade)**

```cpp
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createFSR3Context(...);
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(JNIEnv*, jclass, jlong contextHandle);
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(...);
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchUpscale(...);
```

**GL-Vulkan 互操作 (GLFacade)**

```cpp
JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_importGLTexture(...);
JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getOrCreateVKImageForGLTexture(...);
```

**同步 (SyncFacade)**

```cpp
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createVulkanSharedSemaphore(JNIEnv*, jclass);
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_signalSemaphore(JNIEnv*, jclass, jlong value, jint texture);
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_waitSemaphore(...);
```

### 6.3 JNI 错误处理约定

所有 JNI 方法必须遵循以下错误处理约定：

```cpp
// 返回值约定：
// - boolean: true=成功, false=失败 (调用 FSR3Native.getLastError() 获取详情)
// - long/pointer: 0=失败, 非零=成功句柄
// - 对象引用: NULL=失败
// - 数组: 检查 Java 异常或错误码

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchUpscale(...) {
    if (colorTexture == 0 || depthTexture == 0 || outputTexture == 0) {
        FSR_LOG_ERROR("Invalid texture handles");
        return JNI_FALSE;
    }
    // ... 执行分发 ...
    return JNI_TRUE;
}
```

---

## 7. 着色器资源

### 7.1 SPIR-V 预编译着色器 (~30+ .spv 文件)

| 目录 | 着色器 | 用途 |
|------|--------|------|
| **FSR1** | `fsr1_easu.spv`, `fsr1_easu_complete.spv`, `fsr1_rcas.spv`, `fsr1_rcas_complete.spv` | EASU 超分辨率 / RCAS 锐化 |
| **FSR2** | `fsr2_temporal_accumulate.spv`, `fsr2_accumulate.spv` | 时间累积 |
| **FSR3** | `fsr3_upscale.spv`, `fsr3_frame_generation.spv`, `fsr3_fcpg.spv`, `fsr3_optical_flow_compute.spv` | 超分辨率/帧生成/光流 |
| **FSR4** | `fsr4_ai_upscale.spv` | AI 超分辨率 |
| **通用** | `depth_linearize.spv`, `motion_vector*.spv`, `reactive_mask*.spv`, `late_latch*.spv` | 深度线性化/运动矢量/响应掩码/延迟锁存 |

### 7.2 GLSL 源文件

对应的 GLSL 源文件用于参考和修改：

| 文件 | 对应 SPIR-V |
|------|-------------|
| `fsr3_upscale.glsl` | `fsr3_upscale.comp.spv` |
| `fsr3_frame_generation.comp` | `fsr3_frame_generation.spv` |
| `fsr4_ai_upscale.comp` | `fsr4_ai_upscale.spv` |
| `fsr3_motion_vector.frag/vert` | `fsr3_motion_vector.spv` |
| `depth_linearize.comp` | `depth_linearize.spv` |
| `motion_vector_compute_complete.comp` | `motion_vector_compute_complete.spv` |
| `reactive_mask_compute.comp` | `reactive_mask_detect.spv` |

### 7.3 FSR4 AI 模型 (resources/models/)

6 个模型变体（HLSL 格式）：

| 模型 | 用途 |
|------|------|
| `fsr4_model_v07_i8_quality` | 质量模式 |
| `fsr4_model_v07_i8_balanced` | 平衡模式 |
| `fsr4_model_v07_i8_performance` | 性能模式 |
| `fsr4_model_v07_i8_ultraperf` | 超性能模式 |
| `fsr4_model_v07_i8_native` | 原生模式 |
| `fsr4_model_v07_i8_drs` | 动态分辨率模式 |

每个模型包含：
- `pre.hlsl` — 预处理
- `passes_1080.hlsl`, `passes_2160.hlsl`, `passes_4320.hlsl` — 不同分辨率的通道
- `post.hlsl` — 后处理
- `initializers.bin` — 初始化数据

---

## 8. 构建系统

### 8.1 Gradle (Java 侧)

**`build.gradle`** — ForgeGradle 6.0.24 + MixinGradle

关键依赖：

```groovy
minecraft 'net.minecraftforge:forge:1.20.1-47.4.16'
annotationProcessor 'org.spongepowered:mixin:0.8.5:processor'
implementation 'org.spongepowered:mixin:0.8.5'
implementation 'org.apache.logging.log4j:log4j-slf4j-impl:2.23.1'
compileOnly 'org.jetbrains:annotations:24.1.0'
compileOnly 'com.google.code.findbugs:jsr305:3.0.2'
errorprone 'com.google.errorprone:error_prone_core:2.28.0'
spotbugs 'com.github.spotbugs:spotbugs:4.8.6'
```

自定义任务：
- `buildNative` — 调用 CMake 构建原生库
- `copyNativeLibs` — 复制原生库到资源目录
- `copyAMDLibs` — 复制 AMD 库
- `cmakeConfigure` — CMake 配置
- `cmakeBuild` — CMake 构建

### 8.2 CMake (C++ 侧)

**根 `CMakeLists.txt`** — 简化构建（使用预编译 FidelityFX SDK 库）

外部依赖：
- Vulkan SDK 1.4.341.1
- JNI
- glslang/SPIRV-Tools
- ONNX Runtime (可选)
- GLM

预编译 FFX 库 (`src/main/cpp/lib/`)：

```
ffx_backend_vk_x64.lib    — FFX Vulkan 后端
ffx_fsr1_x64.lib         — FSR1
ffx_fsr2_x64.lib         — FSR2
ffx_fsr3_x64.lib         — FSR3
ffx_fsr3upscaler_x64.lib — FSR3 超分辨率
ffx_frameinterpolation_x64.lib — 帧插值
ffx_opticalflow_x64.lib  — 光流
ffx_spd_x64.lib          —  SPD
```

### 8.3 严格编译模式

**Java (build.gradle)**

```groovy
// 所有 lint 警告 + 视为错误
options.compilerArgs << '-Xlint:all'
options.compilerArgs << '-Werror'

// Error Prone — 深度语义分析
errorprone {
    enabled = true
    severity = 'WARN'  // TODO: 修复现有问题后升级为 ERROR
    check('BoxedPrimitiveEquality', ERROR)
    check('DeadThread', ERROR)
    check('LockNotBeforeTry', WARN)
    // ... 30+ 检查项
}
```

**C++ (CMakeLists.txt) — MSVC**

```cmake
/W4          # 高警告级别
/WX          # 所有警告视为错误
/EHsc        # C++ 异常处理
/permissive- # 严格标准一致性
/Zc:strictStrings   # 严格字符串转换
```

### 8.4 代码质量工具

| 工具 | 用途 |
|------|------|
| Checkstyle | 代码风格检查 (maxErrors=0, maxWarnings=0) |
| SpotBugs | 字节码级别缺陷检测 (effort=max, reportLevel=low) |
| Error Prone | 编译时深度语义分析 (30+ 检查项) |

---

## 9. 核心渲染数据流

```
Minecraft 渲染帧
       │
       ▼
  MixinGameRenderer.render() [HEAD]
       │ 保存 GL 状态 → 绑定自定义 FBO → 设置低分辨率视口
       ▼
  Minecraft 正常渲染 (低分辨率)
       │
       ▼
  MixinGameRenderer.render() [RETURN]
       │
       ├── 信号量: GL 渲染完成 → Vulkan 可读取
       ├── FSR3 Native 分发 (Vulkan 计算着色器)
       │   ├── 运动矢量生成
       │   ├── 深度膨胀 (dilated depth)
       │   ├── 时间超分辨率 (FSR3 Upscaler)
       │   ├── 帧插值 (可选, FSR3 FG)
       │   └── UI 合成
       ├── 信号量: Vulkan 完成 → GL 可读取
       ├── Blit 到屏幕
       └── 恢复 GL 状态
```

### 9.1 零拷贝渲染流程

```
OpenGL 端                          Vulkan 端
┌──────────────────┐              ┌──────────────────┐
│ Minecraft 渲染    │              │                  │
│ (低分辨率)       │              │                  │
└────────┬─────────┘              │                  │
         │                         │                  │
         │ glTextureImageOES      │                  │
         │ (GL → VK 共享)          │                  │
         ▼                         │                  │
┌──────────────────┐              ┌──────────────────┐
│ 共享内存对象      │              │ FSR3 超分辨率     │
│ GL_EXT_memory_object│            │ dispatch()       │
└────────┬─────────┘              └────────┬─────────┘
         │                         │                  │
         │ 信号量同步              │                  │
         │ GL_EXT_semaphore        │                  │
         ▼                         ▼                  │
┌──────────────────┐              ┌──────────────────┐
│ 渲染到屏幕       │◄─────────────│ Blit 结果        │
│ (合成 UI)        │              │                  │
└──────────────────┘              └──────────────────┘
```

---

## 10. 关键设计模式

### 10.1 零拷贝架构

通过 `GL_EXT_memory_object` + `GL_EXT_semaphore` 实现 GL-Vulkan 共享纹理，**避免 CPU 端的 `glReadPixels` 拷贝**。

```cpp
// 创建 Vulkan 共享图像
VkExternalMemoryImageCreateInfoKHR externalInfo{};
externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT_KHR;
vkCreateImage(device, &imageInfo, nullptr, &sharedImage);

// 从 OpenGL 导入
glImportMemoryWin32HandleEXT(hMemory, GL_DYNAMIC_IMAGE_WGL, GL_WIN32_NAMED_WINDOW_EXTENSION,
                             &hMemory, &glTexture);

// 使用信号量同步
glSignalSemaphoreWin32HandleEXT(glSemaphore, 0, signalValue);
vkWaitSemaphores(device, &semaphoreWaitInfo, timeout);
```

### 10.2 FSR 版本降级链

```
FSR 4.0 (RDNA4 Native)
    ↓ (RDNA3 Simulated)
FSR 4.0 (模拟)
    ↓ (Generic Compute)
FSR 3.1 / FSR 3.0
    ↓ (不支持 FSR3)
FSR 2.2
    ↓ (不支持 FSR2)
FSR 1.0
    ↓ (强制降级)
禁用
```

### 10.3 硬件适配层级

```
RDNA4 Native FSR4 → RDNA3 Simulated FSR4 → Generic Compute FSR3 → Fallback FSR2
```

### 10.4 Facade 模式

`FSR3Native` 将 100+ JNI 方法通过内部 Facade 类分类，使代码组织更清晰：

```java
public class FSR3Native {
    public static class BackendFacade {
        public static native long[] initializeVulkanBackend();
        public static native void cleanupVulkanBackend();
    }

    public static class ContextFacade {
        public static native long createFSR3Context(...);
        public static native void destroyFSR3Context(long handle);
        public static native float[] getStats(long handle);
    }

    public static class GLFacade {
        public static native int importGLTexture(...);
        public static native int getOrCreateVKImageForGLTexture(...);
    }
    // ... 其他 Facade 类
}
```

### 10.5 Mixin 注入模式

14 个 Mixin 类非侵入式地钩入 Minecraft 渲染管线：

```java
@Mixin(value = GameRenderer.class, priority = 800)
public class MixinGameRenderer {
    @Inject(method = "render", at = @At("HEAD"))
    private void onRenderHead(...) {
        // 帧开始: 保存 GL 状态，设置低分辨率 FBO
    }

    @Inject(method = "render", at = @At("RETURN"))
    private void onRenderReturn(...) {
        // 帧结束: FSR 分发，Blit，恢复 GL 状态
    }
}
```

### 10.6 双 DLL 设计

两个 DLL 共用同一源码，不同链接配置：
- `fsr3_vulkanmod.dll` — 主 DLL，Java 加载
- `fsr_native.dll` — 备用 DLL

### 10.7 官方 SDK 集成

支持两种模式：
- **预编译库模式**：使用 `src/main/cpp/lib/` 下的 `.lib` 文件
- **源码编译模式**：从 `amdsdk/` 编译 FidelityFX SDK

---

## 11. 性能目标

| 指标 | 目标 | 警告 | 严重 |
|------|------|------|------|
| FSR 处理时间 | < 2ms | 2-4ms | > 4ms |
| 初始化时间 | < 50ms | 50-100ms | > 100ms |
| 总帧延迟 | < 10ms | 10-15ms | > 15ms |
| GPU 内存使用 | < 512MB | 512-1024MB | > 1024MB |

---

## 12. 项目运行方式

### 12.1 开发环境要求

| 组件 | 要求 |
|------|------|
| Java | JDK 17+ |
| C++ | C++17/20 (MSVC 2019+) |
| Vulkan SDK | 1.4.341.1 |
| Gradle | 由 gradlew 包装管理 |
| CMake | 3.20+ (用于 C++ 构建) |
| Visual Studio | 2022 (推荐 Windows) |

### 12.2 构建步骤

**1. 构建 Java + C++ (推荐)**

```bash
# Windows PowerShell
./gradlew build

# 或者分步执行
./gradlew buildNative  # 构建原生库
./gradlew build        # 构建 JAR
```

**2. 仅构建原生库**

```bash
./build_native.ps1
```

**3. 仅构建 Java (跳过 C++)**

```bash
./gradlew build -x buildNative
```

### 12.3 调试运行

```bash
./gradlew runClient
```

### 12.4 部署到 Minecraft

```powershell
./DEPLOY_TO_MINECRAFT.ps1
```

### 12.5 热键

| 键 | 功能 |
|----|------|
| F6 | 切换 FSR3 开/关 |
| F7 | 切换调试模式 |
| F8 | 切换帧生成 |
| F9 | 切换质量预设 |

### 12.6 命令

| 命令 | 功能 |
|------|------|
| `/fsr3` | FSR3 主命令 |
| `/fsr3 reload` | 重新加载配置 |
| `/fsr3 quality <preset>` | 设置质量预设 |
| `/fsr3 debug` | 切换调试模式 |

---

## 附录: 文件统计

| 类别 | 数量 |
|------|------|
| Java 源文件 | ~100+ |
| C++ 源文件 (.cpp) | ~120+ |
| C++ 头文件 (.h) | ~100+ |
| 着色器文件 (GLSL/SPIR-V) | ~60+ |
| FSR4 AI 模型文件 | ~30 |
| Mixin 类 | ~14 |
| JNI 原生方法 | ~150+ |
| 构建脚本 | ~15 |

---

*文档版本: 1.0*
*最后更新: 2026-05-23*