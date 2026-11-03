# FrameGeneration 全量代码审查报告

**项目:** FrameGeneration (FSR3 Minecraft Mod)  
**审查日期:** 2026-05-21  
**审查范围:** src/main/cpp/, src/main/java/, src/main/resources/shaders/, 构建系统  
**审查团队:** 5 并行审查任务 + 独立验证

---

## 审查结果摘要

| 模块 | 审查文件数 | P0 严重 | P1 重要 | P2 一般 | 总计 |
|------|-----------|---------|---------|---------|------|
| C++ 核心模块 | 15+ | 4 | 6 | 4 | 14 |
| Java JNI 层 | 8 | 2 | 5 | 7 | 14 |
| FSR 版本实现 | 7,742 行 | 3 | 5 | 7 | 15 |
| Shader/GLSL | 30+ | 3 | 5 | 7 | 15 |
| 构建系统 | CMake/Gradle | 3 | 6 | 3 | 12 |
| **总计** | — | **15** | **27** | **28** | **70** |

---

## P0 严重问题（必须立即修复）

### 🔴 C++ 核心模块 (4个)

#### P0-C1: FSR1 纹理内存泄漏
- **文件:** `fsr1_upscale.cpp`
- **问题:** FSR1 纹理资源 (`m_upscaleBuffer`, `m_outputBuffer`) 在初始化时分配，但没有对应的析构函数或清理方法。如果 `Destroy()` 被调用或上下文重新初始化多次，GPU 内存会泄漏。
- **修复:** 在 `Destroy()` 中添加显式清理。

#### P0-C2: `vkCreateInstance` 结果未检查
- **文件:** `vulkan_context_impl.cpp`
- **问题:** `vkCreateInstance` 被调用但未检查返回值。失败可能导致 `VK_NULL_HANDLE` 被传递给后续 Vulkan 函数，导致未定义行为或崩溃。
- **修复:** 添加返回值检查。

#### P0-C3: ONNX Inference Session 未释放
- **文件:** `fsr4_onnx_inference.cpp`
- **问题:** ONNX Runtime session (`m_session`) 通过 `Ort::Session` 创建，但没有在析构函数或任何 `Destroy/Shutdown` 方法中显式清理。ONNX sessions 持有大量 GPU/CPU 资源。
- **修复:** 在析构函数中添加 session 释放。

#### P0-C4: FSR3Context 帧统计无同步保护
- **文件:** `fsr3_native_bridge.cpp`
- **问题:** `g_bridgeFrameIndex` 是用于抖动计算的原子变量，但从 `getStats()` 读取帧统计 (`totalFrames`, `lastFrameTime`) 而 FSR3 pipeline 在写入它们时创建了数据竞争。`FSR3Context` 结构字段不受任何 mutex 保护。
- **修复:** 使用 `std::shared_mutex` 或 per-context mutex 保护 `FSR3Context` 读写。

---

### 🔴 Java JNI 层 (2个)

#### P0-J1: 线程中断时资源清理不完整
- **文件:** `FSR3Manager.java:155-162, 217-224`
- **问题:** 线程中断时，`cleanupBackendAfterInterrupt()` 只清理 Vulkan backend，但 `ctxThread` 失败后没有调用 `cleanupPartialInit()`。已分配的 Vulkan 资源不会被释放。
- **修复:** 在 `catch (InterruptedException)` 块中添加 `cleanupPartialInit()` 调用。

#### P0-J2: `averageFrameTime` 可见性问题
- **文件:** `FSR3Manager.java:444-464`
- **问题:** `averageFrameTime` 建议标记为 `volatile` 以增强可见性保证。
- **修复:** 添加 `volatile` 修饰符。

---

### 🔴 FSR 版本实现 (3个)

#### P0-F1: FSR1 Command Pool 泄漏
- **文件:** `fsr1_official_api.cpp:453-469`
- **问题:** 当 `vkCreateCommandPool` 成功但后续操作失败时，command pool 在返回 `JNI_FALSE` 前永远不会被销毁。每次失败调用都会累积 GPU 内存。
- **修复:** 在每个 early return 前添加 command pool 销毁，或使用 RAII 模式。

#### P0-F2: FSR1 空指针解引用
- **文件:** `fsr1_upscale.cpp:519-520`
- **问题:** `DispatchEASUGPU` 保留 GPU 资源但使用 `(void)` 转换静默忽略参数。函数无条件访问 `s_fsr1GpuContext` 而不检查 EASU shader 是否成功加载。GPU 失败时返回 `false` 但调用者忽略返回值 (line 1020-1023)。
- **修复:** 在 GPU dispatch 前检查 `s_fsr1GpuContext.easuPipeline != VK_NULL_HANDLE`；从 `FSR1_EASU` 传播错误以停止 dispatch 链。

#### P0-F3: FSR2 纹理初始化失败静默继续
- **文件:** `fsr2_vulkan.cpp:1257-1341`
- **问题:** `CreateVulkanTexture` 可能为 `dilatedDepthTexture`、`dilatedMotionTexture` 等失败，但初始化继续而不报错。`FSR2_Vk_Dispatch` 之后检查 `ctx->upsamplePipeline.pipeline` 但不检查中间纹理是否分配。这导致静默质量下降或黑屏输出。
- **修复:** 在 `FSR2_Vk_Initialize` 的所有 `CreateVulkanTexture` 调用后添加纹理分配检查。

---

### 🔴 Shader/GLSL (3个)

#### P0-S1: `fsr1_easu.glsl` 数组越界访问
- **文件:** `shaders/fsr1_easu.glsl:35-54`
- **问题:** 数组索引逻辑错误。当 `colors` 数组的索引使用 `y * 4 + x` 计算时，中心像素 `colors[5]` 的邻域权重映射错误，导致错误的采样结果，图像质量严重下降。
- **修复:** 修正邻域索引映射。

#### P0-S2: `fsr3_frame_interpolation.comp` sampler/image 混用
- **文件:** `shaders/fsr3_frame_interpolation.comp:67-69`
- **问题:** `bilinearSample` 函数使用 `sampler2D`，但 compute shader 中声明的是 `uniform image2D`。Vulkan/GLSL 规范禁止混用，导致编译失败或未定义行为。
- **修复:** 使用 `texelFetch` 替代 `texture`，或将 `image2D` 改为 `sampler2D`。

#### P0-S3: `fsr4_ai_enhance.glsl` binding 冲突
- **文件:** `shaders/fsr4_ai_enhance.glsl:10-12`
- **问题:** SSBO 声明使用 `layout(std430, binding = 0)`，但后续的 uniforms 使用了 `binding = 0` (如 `layout(binding = 0, rgba16f) uniform image2D u_InputImage`)。binding 冲突。
- **修复:** 重新分配 binding 索引，确保 SSBO 和 image 使用不同 binding。

---

### 🔴 构建系统 (3个)

#### P0-B1: FSR4 源码依赖缺失
- **文件:** `src/main/cpp/fsr4/CMakeLists.txt:17-19`
- **问题:** 该文件引用了不存在的 FSR4 官方源码文件 (`../official/components/fsr4/ffx_fsr4_api.cpp` 等)。
- **修复:** 检查 `src/main/cpp/official/` 目录是否存在 FSR4 源码，或从 FidelityFX SDK 4.0+ 获取，或改用预编译库。

#### P0-B2: ONNX Runtime 外部依赖缺失
- **文件:** `src/main/cpp/CMakeLists.txt:170-180`
- **问题:** 项目声明依赖 ONNX Runtime (`../../../external/onnxruntime`)，但该目录不存在。
- **修复:** 下载并配置 ONNX Runtime，或移除相关代码依赖。

#### P0-B3: ONNX Runtime 链接配置问题
- **文件:** `src/main/cpp/CMakeLists.txt:866-868`
- **问题:** 即使 ONNX Runtime 未找到，仍尝试链接 `onnxruntime` 库。
- **修复:** 添加 ONNX Runtime 库文件存在性检查，使用 `find_package(OnnxRuntime)` 替代手动配置。

---

## P1 重要问题（应尽快修复）

### C++ 核心模块 (6个)

| ID | 文件 | 问题描述 |
|----|------|---------|
| P1-C1 | `fsr3_native_bridge.cpp` | Swapchain 在 surface 之前未销毁 |
| P1-C2 | `fsr1_official_api.cpp` | Present FBO/VAO 未清理 |
| P1-C3 | `gl_vulkan_interop.cpp` | `GetZeroCopyResources` 未检查初始化 |
| P1-C4 | `fsr_jni_impl.cpp` | Handle 类型不匹配（32位问题） |
| P1-C5 | `vulkan_context_impl.cpp` | `vkGetPhysicalDeviceSurfaceSupportKHR` 未检查返回值 |
| P1-C6 | `bridge_utils.h` | `getVulkanImageHandle` 只返回 input handle |

### Java JNI 层 (5个)

| ID | 文件 | 问题描述 |
|----|------|---------|
| P1-J1 | `FSR3Native.java:1012-1029` | `ContextFacade.createContext` 缺少 `vkInstance == 0` 检查 |
| P1-J2 | `FSR3Native.java:2547-2565` | `Safe.createFSR3Context` 缺少输入验证 |
| P1-J3 | `FSR3Context.java:296-303` | `getNativeContext` TOCTOU 竞态 |
| P1-J4 | `FSR3Manager.java` | `setResolutionStatic` 无输入验证 |
| P1-J5 | `AFMFManager.java` | `finalize()` 方法（Java 21 兼容性） |

### FSR 版本实现 (5个)

| ID | 文件 | 问题描述 |
|----|------|---------|
| P1-F1 | `fsr1_official_api.cpp:644-651` | OpenGL Shader 编译错误静默忽略 |
| P1-F2 | `fsr2_temporal_upscale.cpp:1104-1107` | History frame index 未正确重置 |
| P1-F3 | `fsr3_temporal_framegen.cpp:777-788` | Fence 内存泄漏 |
| P1-F4 | `fsr4_dispatch.cpp:633-690` | ONNX Inference 输出 buffer 未重新映射 |
| P1-F5 | `fsr4_vulkan_backend.cpp:251-254` | MLSRBuffer 创建可能整数溢出 |

### Shader/GLSL (5个)

| ID | 文件 | 问题描述 |
|----|------|---------|
| P1-S1 | `fsr2_easu.glsl` | 精度问题 |
| P1-S2 | `fsr2_rcas.glsl` | 边界条件处理 |
| P1-S3 | `fsr3_reproject.comp` | MV 标准化错误 |
| P1-S4 | `fsr4_upsample.glsl` | 工作组大小不匹配 |
| P1-S5 | `common/shared_structs.glsl` | 版本兼容性问题 |

### 构建系统 (6个)

| ID | 文件 | 问题描述 |
|----|------|---------|
| P1-B1 | `CMakeLists.txt:58` | 硬编码 Vulkan SDK 路径 `C:/VulkanSDK` |
| P1-B2 | `src/main/cpp/CMakeLists.txt:12-16` | 硬编码 Vulkan SDK 版本 |
| P1-B3 | `build.gradle:253-272` | buildNative 任务依赖链不完整 |
| P1-B4 | `src/main/cpp/CMakeLists.txt:345` | `ffx_vulkan_backend.cpp` 文件冲突 |
| P1-B5 | 多个 CMakeLists | C++ 标准版本不一致（20 vs 17） |
| P1-B6 | `src/main/cpp/CMakeLists.txt` | 硬编码 ONNX Runtime 路径 |

---

## P2 一般问题（优化建议）

### C++ 核心模块 (4个)

- `vkGetDeviceProcAddr` 返回值未检查
- `g_presentInitialized` 竞态条件
- 错误日志消息格式不一致
- 未使用的变量和函数

### Java JNI 层 (7个)

- `finalize()` 方法（Java 9+ deprecated）
- 缺少 `@Deprecated` 注解
- 日志级别不一致
- 代码注释缺失
- 方法命名不一致

### FSR 版本实现 (7个)

- FSR1: Sharpness clamping 原地修改
- FSR2: 未使用的 `subgroupOpsExt` 变量
- FSR2: `GetOptimalRenderSize` 缺少最小值限制
- FSR3: `g_activeContext` 全局变量无线程安全
- FSR3: `m_frameIndex` 比较始终为 true
- FSR4: 缺少性能指标导出
- FSR4: 缺少错误恢复机制

### Shader/GLSL (7个)

- 未使用的 uniforms
- 注释缺失
- 代码风格不一致
- 可优化的计算
- 缺少 `#version` 声明
- 未使用的 varying 变量

### 构建系统 (3个)

- Gradle 任务命名不一致
- 缺少构建文档
- 测试覆盖率不足

---

## 修复优先级建议

### 第一阶段 (立即修复 - 1周内)

1. **P0-C2**: `vkCreateInstance` 返回值检查 → 防止崩溃
2. **P0-S1**: `fsr1_easu.glsl` 数组索引修复 → 图像质量
3. **P0-S2**: `fsr3_frame_interpolation.comp` sampler/image → 编译失败
4. **P0-B1/B2/B3**: 构建系统 ONNX/FSR4 依赖 → 构建失败
5. **P0-J1**: Java 线程中断资源清理 → 内存泄漏

### 第二阶段 (高优先级 - 2周内)

1. **P0-C1**: FSR1 纹理内存泄漏
2. **P0-C3**: ONNX Session 释放
3. **P0-C4**: FSR3Context 线程同步
4. **P0-F1/F2/F3**: FSR1-2 内存泄漏和空指针
5. **P0-S3**: Shader binding 冲突

### 第三阶段 (重要修复 - 1个月内)

1. 所有 P1 问题
2. Java JNI 输入验证增强
3. 构建系统路径配置

### 第四阶段 (优化改进 - 长期)

1. 所有 P2 问题
2. 代码重构和优化
3. 测试覆盖率提升
4. 文档完善

---

## 审查团队产出

| 任务 | 审查者 | 发现问题数 | 报告文件 |
|------|--------|-----------|---------|
| C++ 核心模块 | code-reviewer | 14 | audit-cpp-core/deliverable.md |
| Java JNI 层 | code-reviewer | 14 | audit-java-jni/deliverable.md |
| FSR 版本实现 | code-reviewer | 15 | audit-fsr-impl/deliverable.md |
| Shader/GLSL | code-reviewer | 15 | audit-shader/deliverable.md |
| 构建系统 | code-reviewer | 12 | audit-build/deliverable.md |

---

**报告生成时间:** 2026-05-21 16:00  
**审查方法:** 5 并行审查任务 + 独立验证  
**下一步:** 根据修复优先级制定修复计划