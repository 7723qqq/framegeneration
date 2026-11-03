# 目录结构

## 项目根目录

```
framegeneration/
├── build.gradle                    # Java/Gradle 构建配置
├── CMakeLists.txt                  # C++/CMake 构建配置
│
├── src/main/
│   ├── java/                       # Java 源码
│   │   └── com/framegeneration/
│   │       ├── FrameGenerationMod.java    # 模组主入口
│   │       ├── command/                    # 命令系统
│   │       ├── config/                     # 配置系统
│   │       ├── fsr/                        # FSR 统一接口
│   │       └── fsr3/                       # FSR3 核心实现
│   │
│   ├── cpp/                        # C++ 源码
│   │   ├── *.cpp / *.h             # 核心实现
│   │   └── shaders/                 # Shader 源码
│   │
│   └── resources/                  # 资源文件
│
├── dist_native/                    # 原生库输出
│   ├── fsr3_vulkanmod.dll
│   └── ffx_fsr3_api.dll
│
└── build/libs/                     # Java 输出
    └── framegeneration-*.jar
```

---

## Java 源码结构

```
src/main/java/com/framegeneration/
│
├── FrameGenerationMod.java         # 模组主入口
│
├── command/                        # 命令系统
│   └── FSR3Commands.java         # /fsr3 命令行
│
├── config/                        # 配置系统
│   ├── FSR3Config.java           # 配置数据模型
│   ├── FSR3ConfigScreen.java     # 配置 UI 界面
│   ├── FSR3Constants.java        # 常量定义
│   ├── PathConstants.java         # 路径常量
│   └── VideoSettingsIntegration.java
│
├── fsr/                           # FSR 统一接口层
│   ├── FSRAdapter.java           # FSR 版本适配器
│   ├── FSR2Context.java          # FSR2 上下文
│   ├── FSRNative.java            # FSR 本地接口
│   ├── FSRPerformanceStats.java  # 性能统计
│   ├── FSRUnifiedManager.java    # 统一管理器
│   └── OfficialFSRManager.java   # 官方 FSR 管理
│
└── fsr3/                         # FSR3 核心实现
    ├── AFMFManager.java          # AFMF 帧生成管理
    ├── FSR3Manager.java         # FSR3 主管理器
    ├── FSR3Context.java         # FSR3 上下文
    ├── FSR3JitterSystem.java    # 抖动系统
    ├── FSR3MotionVectorManager.java   # 运动向量
    ├── FSR3DepthBufferManager.java    # 深度缓冲
    ├── FSR3FrameGeneration.java       # 帧生成
    ├── FSR3GLVulkanInterop.java      # GL-VK 互操作
    ├── FSR3Logger.java               # 日志
    ├── FSR3Diagnostics.java          # 诊断
    ├── FSR3ErrorRecovery.java        # 错误恢复
    ├── EnhancedSemaphoreManager.java  # 信号量
    ├── AsyncFrameSync.java           # 异步帧同步
    ├── FramePacingAnalyzer.java      # 帧率分析
    │
    ├── backend/                     # 后端子模块
    │   └── VulkanBackend.java       # Vulkan 后端
    │
    ├── context/                     # 上下文管理
    │   └── FSR3ContextManager.java
    │
    ├── coordinator/                 # 渲染协调
    │   └── FSR3RenderCoordinator.java
    │
    ├── debug/                       # 调试
    │   └── DebugVisualization.java
    │
    └── fallback/                    # 降级策略
        └── SmartFallbackManager.java
```

---

## C++ 源码结构

```
src/main/cpp/
│
├── 基础架构
│   ├── fsr_common.h                 # 公共定义
│   ├── fsr_constants.h             # 常量
│   ├── fsr_state.h                 # 状态机
│   └── fsr_threading.h            # 线程工具
│
├── 核心管理器
│   ├── fsr3_context.cpp/h          # FSR3 上下文
│   ├── fsr3_core_manager.cpp/h    # 核心管理器
│   ├── fsr3_manager.cpp/h         # 主管理器
│   ├── fsr3_state_manager.cpp/h   # 状态管理器
│   ├── fsr3_resource_manager.cpp/h # 资源管理
│   └── fsr_version_manager.cpp/h   # 版本管理
│
├── FSR 版本实现
│   ├── fsr1_upscale.cpp/h         # FSR1 上采样
│   ├── fsr2_temporal_upscale.cpp/h # FSR2 时域上采样
│   ├── fsr2_vulkan.cpp/h          # FSR2 Vulkan
│   ├── fsr3_frame_generation_manager.cpp/h # FSR3 帧生成
│   ├── fsr3_temporal_framegen.cpp/h # 时域帧生成
│   ├── fsr4_ml_impl.cpp/h         # FSR4 ML 实现
│   └── fsr4_onnx_inference.cpp/h   # ONNX 推理
│
├── 渲染后端
│   ├── render_backend.h            # 渲染抽象接口
│   ├── render_backends.cpp/h      # 后端工厂
│   ├── ffx_vulkan_backend.cpp/h   # Vulkan 后端
│   ├── ffx_opengl_backend.cpp/h   # OpenGL 后端
│   ├── vulkan_backend_factory.cpp/h # 后端工厂
│   ├── vulkan_context_impl.cpp/h  # Vulkan 上下文
│   └── opengl_backend.cpp/h       # OpenGL 后端
│
├── Vulkan 基础设施
│   ├── vulkan_resource_manager.cpp/h # 资源管理
│   ├── vulkan_context.h            # 上下文
│   ├── vulkan_utils.h             # 工具
│   ├── vulkan_errors.h            # 错误处理
│   ├── vulkan_swapchain.h         # 交换链
│   ├── vulkan_renderpass.h        # 渲染通道
│   ├── vulkan_shared_image.cpp/h  # 共享图像
│   ├── vulkan_error_check.h       # 错误检查宏
│   └── command_buffer_pool.cpp/h  # 命令缓冲池
│
├── GL-VK 互操作
│   ├── gl_vulkan_interop.cpp/h    # 互操作核心
│   ├── gl_vulkan_interop_v2.cpp/h # 互操作 V2
│   ├── gl_vulkan_interop_simple.h # 简化互操作
│   ├── gl_vulkan_texture_manager.cpp/h # 纹理管理
│   ├── gl_vk_resource_mapper.cpp/h # 资源映射
│   ├── gl_vk_resource_binder.h   # 资源绑定
│   ├── gl_hook_manager.cpp/h      # GL 劫持
│   ├── gl_pipeline_manager.cpp/h  # GL 管线
│   ├── gl_shader_converter.cpp/h  # Shader 转换
│   └── zero_copy_import.cpp/h     # 零拷贝导入
│
├── 帧同步
│   ├── async_frame_sync.cpp/h     # 异步帧同步
│   ├── async_layout_transition.cpp/h # 布局转换
│   ├── fsr3_async_compute_manager.cpp/h # 异步计算
│   └── fsr3_cross_platform_interop.cpp/h # 跨平台
│
├── 性能分析
│   ├── fsr3_performance_profiler.cpp/h # 性能分析器
│   ├── gpuperfapi_manager.cpp/h  # GPUPerfAPI
│   └── fsr3_debug_visualization.cpp/h # 调试可视化
│
├── 特性检测
│   ├── fsr_hardware_detector.cpp/h # 硬件检测
│   ├── fsr3_hardware_detection.cpp/h # FSR3 硬件检测
│   ├── amd_gpu_profile_manager.cpp/h # AMD GPU
│   └── fsr4_hardware_detection.cpp/h # FSR4 硬件
│
├── 图像处理
│   ├── fsr3_reactive_mask.cpp/h   # 响应掩码
│   ├── fsr3_reactive_mask_generator.cpp/h # 掩码生成
│   ├── fsr3_motion_vector_generator.cpp/h # MV 生成
│   ├── fsr3_depth_manager.cpp/h   # 深度管理
│   ├── fsr3_ui_separation.cpp/h  # UI 分离
│   ├── fsr3_ui_compositor.cpp/h   # UI 合成
│   └── matrix_capture.cpp/h       # 矩阵捕获
│
├── JNI 桥接
│   ├── fsr_jni_impl.cpp           # JNI 实现
│   ├── afmf_jni.cpp              # AFMF JNI
│   ├── fsr3_native_bridge.cpp     # 本地桥接
│   ├── fsr3_native_impl.cpp       # 本地实现
│   ├── fsr3_vulkan_interop_jni.cpp # 互操作 JNI
│   ├── fsr_jni_globals.cpp/h     # JNI 全局
│   └── jni_helpers.h             # JNI 辅助
│
├── 错误处理
│   ├── fsr3_error_handler.h       # 错误处理
│   ├── fsr3_error_handling.cpp/h # 错误处理
│   ├── fsr_auto_degradation.cpp/h # 自动降级
│   └── fsr2_validation.cpp/h      # FSR2 验证
│
├── 工具库
│   ├── fsr_utils.cpp/h           # 工具函数
│   ├── fsr_debug_utils.cpp/h      # 调试工具
│   ├── fsr_log.h                 # 日志
│   ├── fsr_logger.h              # 日志器
│   ├── gl_error_check.h          # GL 错误检查
│   └── glslang_compiler.cpp/h    # GLSL 编译器
│
└── Shaders
    ├── fsr1_easu_compute.glsl    # FSR1 EASU
    ├── fsr1_rcas_compute.glsl    # FSR1 RCAS
    └── shaders/                   # 其他 Shader
```

---

## 构建输出结构

```
build/
├── libs/
│   └── framegeneration-1.2.0.jar
│       ├── META-INF/
│       │   └── mods.toml
│       ├── com/framegeneration/
│       │   ├── FrameGenerationMod.class
│       │   └── ...
│       ├── fsr3_vulkanmod.dll
│       └── ffx_fsr3_api.dll
│
└── native/
    └── (中间构建文件)
```
