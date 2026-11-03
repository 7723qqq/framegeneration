# 模块映射表

## 功能模块对应关系（含 Runtime 维度）

| 功能模块 | Java 类 | C++ 文件/类 | Runtime | Layer |
|---------|--------|------------|---------|-------|
| **主入口** | `FrameGenerationMod` | - | frontend | ui |
| **统一管理** | `FSRUnifiedManager` | `fsr_all_versions.cpp` | frontend | service |
| **FSR1** | `FSR1Native` | `fsr1_upscale.cpp`, `fsr1_easu_compute.glsl` | engine | backend |
| **FSR2** | `FSR2Context` | `fsr2_temporal_upscale.cpp`, `fsr2_vulkan.cpp` | engine | backend |
| **FSR3 帧生成** | `FSR3FrameGeneration` | `fsr3_temporal_framegen.cpp` | engine | backend |
| **FSR4 ML** | - | `fsr4_ml_impl.cpp`, `fsr4_onnx_inference.cpp` | engine | backend |
| **Vulkan 后端** | `VulkanBackend` | `ffx_vulkan_backend.cpp`, `vulkan_backend_factory.cpp` | engine | backend |
| **OpenGL 后端** | - | `ffx_opengl_backend.cpp`, `opengl_backend.cpp` | engine | backend |
| **GL-VK 互操作** | `FSR3GLVulkanInterop` | `gl_vulkan_interop.cpp`, `zero_copy_import.cpp` | engine | interop |
| **帧同步** | `AsyncFrameSync` | `async_frame_sync.cpp` | engine | service |
| **错误处理** | `FSR3ErrorRecovery` | `fsr_auto_degradation.cpp`, `fsr3_error_handling.cpp` | engine | service |
| **硬件检测** | - | `fsr_hardware_detector.cpp`, `amd_gpu_profile_manager.cpp` | engine | service |
| **性能分析** | `FSRPerformanceStats` | `fsr3_performance_profiler.cpp` | frontend | service |
| **JNI 桥接** | - | `fsr_jni_impl.cpp`, `afmf_jni.cpp` | bridge | interop |

### Runtime 维度说明

| Runtime | 说明 | 技术栈 | 文件位置 |
|---------|------|--------|----------|
| `frontend` | Android 应用层 | Java/Kotlin | `src/main/java/` |
| `bridge` | JNI 桥接层 | JNI/C | `*_jni.cpp` |
| `engine` | GPU 渲染引擎 | C++/Vulkan/OpenGL | `src/main/cpp/` (非JNI) |
| `shader` | GPU Shader | GLSL | `*.glsl` |

### Layer 维度说明

| Layer | 说明 | 示例 |
|-------|------|------|
| `ui` | UI 组件 | `FSR3ConfigScreen` |
| `service` | 业务服务 | `FSRUnifiedManager`, `AsyncFrameSync` |
| `backend` | 底层实现 | `fsr3_temporal_framegen.cpp` |
| `interop` | 跨技术互操作 | `gl_vulkan_interop.cpp` |

---

## 头文件索引

| 模块 | 主要头文件 |
|------|----------|
| 公共类型 | `fsr_common.h`, `fsr_constants.h`, `fsr_state.h` |
| 渲染抽象 | `render_backend.h`, `render_backend_manager.h` |
| Vulkan | `ffx_vulkan_backend.h`, `vulkan_context.h`, `vulkan_resource_manager.h` |
| OpenGL | `ffx_opengl_backend.h`, `opengl_backend.h` |
| FSR1 | `fsr1_upscale.h`, `fsr1_easu_compute.glsl`, `fsr1_rcas_compute.glsl` |
| FSR2 | `fsr2_temporal_upscale.h`, `fsr2_vulkan.h` |
| FSR3 | `fsr3_temporal_framegen.h`, `fsr3_frame_generation_manager.h` |
| FSR4 | `fsr4_ml_impl.h`, `fsr4_onnx_inference.h` |
| GL-VK | `gl_vulkan_interop.h`, `gl_vk_resource_mapper.h`, `zero_copy_import.h` |
| JNI | `fsr_jni_impl.h`, `fsr_jni_base.h`, `jni_helpers.h` |
| 同步 | `async_frame_sync.h`, `fsr3_hybrid_spinlock.h` |
| 资源 | `vulkan_resource_manager.h`, `fsr3_memory_pool.h`, `command_buffer_pool.h` |
| 错误 | `fsr3_error_handling.h`, `fsr_auto_degradation.h`, `fsr3_error_handler.h` |
| 性能 | `fsr3_performance_profiler.h`, `fsr3_debug_visualization.h` |

---

## 源文件统计

| 类型 | 数量 | 主要目录 |
|------|------|---------|
| Java 源文件 | ~50+ | `src/main/java/com/framegeneration/` |
| C++ 源文件 | ~150+ | `src/main/cpp/` |
| Shader 文件 | ~10+ | `src/main/cpp/shaders/` |

---

## 备份目录

项目包含多个备份目录，用于历史版本保存：

```
src/main/cpp/backup_*/
├── backup_bridge_utils.h
├── backup_command_buffer/
├── backup_fsr3_core/
├── backup_fsr3_gl_impl.cpp
├── backup_fsr3_managers/
├── backup_fsr3_shader_compiler/
├── backup_fsr_utils/
├── backup_gl_interop/
├── backup_matrix_capture/
├── backup_render_target_manager/
├── backup_vulkan_device/
├── backup_vulkan_memory/
├── backup_ffx_vulkan_YYYYMMDDHHMMSS/
└── ...
```
