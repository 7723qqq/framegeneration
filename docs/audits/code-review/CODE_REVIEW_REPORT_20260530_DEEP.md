# FrameGeneration 项目深度代码审查报告

**日期**: 2026-05-30
**审查范围**: 全项目（Java 142 文件, C++ ~250 文件, 构建系统, 文档, 安全）
**严重程度**: Critical / High / Medium / Low

---

## 一、项目概况

| 指标 | 值 |
|------|-----|
| 项目类型 | Minecraft Forge 1.20.1 模组 |
| 核心功能 | AMD FSR 1/2/3/4 超分辨率 + 帧生成 |
| Java 文件数 | 142 |
| C++ 文件数 | ~250 (项目自有 ~120 .cpp + ~130 .h) |
| Mixin 注入点 | 15 个 |
| JNI 桥接文件 | 12 个 |
| 测试覆盖 | **零** (无任何自动化测试) |
| 配置选项数 | ~184 (分布在 3 个文件中) |
| Shader 文件数 | ~25 (GLSL 330/430/450) |

---

## 二、严重问题 (Critical) — 0 项

无立即导致 JVM 崩溃的致命缺陷。

---

## 三、高严重问题 (High) — 6 项

### H-1: `fsr_jni_impl.cpp` 文件过大 (9509 行)
- **文件**: `src/main/cpp/fsr_jni_impl.cpp`
- **问题**: 单文件包含整个 JNI 实现表面，定义了数十个本地结构体、数百个 JNI 函数。极难维护和审查。
- **建议**: 拆分为 `fsr_jni_vulkan.cpp`、`fsr_jni_gl.cpp`、`fsr_jni_framegen.cpp`、`fsr_jni_context.cpp` 等。

### H-2: 7 处 `vkQueueSubmit` 无 fence 后接 `vkQueueWaitIdle` 无限阻塞
- **文件**: `fsr_jni_impl.cpp` 第 778、1035、2677、4213、4494、5065、6088 行
- **问题**: GPU 挂起或提交无效时，`vkQueueWaitIdle` 将永久阻塞 JNI 调用线程，无法恢复。
- **建议**: 改用 `vkWaitForFences` 配合超时（如 5 秒），超时后执行错误恢复。

### H-3: `FSRInitializationManager.consecutiveErrors++` 非原子操作
- **文件**: `src/main/java/.../fsr3/FSRInitializationManager.java` 第 511 行
- **问题**: `volatile` 变量的 `++` 操作非原子，并发调用 `smartFallback()` 可丢失计数。
- **建议**: 改用 `AtomicInteger`。

### H-4: JNI 返回数组无边界检查
- **文件**: `src/main/java/.../fsr3/FSR3Native.java` 第 61 行, `FSR3Manager.java` 第 200 行
- **问题**: `initializeVulkanBackend()` 返回 `long[]`，若原生实现返回长度 2 而非 3，访问 `[2]` 将抛 `ArrayIndexOutOfBoundsException`。
- **建议**: 在访问前检查数组长度。

### H-5: VSync 方法命名混淆，错误被静默吞没
- **文件**: `src/main/java/.../fsr3/FSR3Native.java` 第 1608-1621 行
- **问题**: `nativeIsVSyncEnabled()` 实际是 Java 方法而非 native 方法，`UnsatisfiedLinkError` 被 catch 并返回 `true`，隐藏真实 VSync 状态。
- **建议**: 重命名消除歧义，catch 块返回 `false` 或抛出异常。

### H-6: DLSS 伪装 DLL 存在安全/伦理风险
- **文件**: `src/main/cpp/framegen_interceptor.cpp`
- **问题**: 导出与 NVIDIA DLSS 完全相同的 API 符号 (`NxInitialize` 等)，向游戏报告虚假版本号 `"370"`。可能违反 NVIDIA 服务条款、触发反作弊系统。
- **建议**: 将此文件移至 `archived_cpp/` 或独立仓库；如保留，需添加明确的用户同意机制和法律免责声明。

---

## 四、中等严重问题 (Medium) — 23 项

### Java 并发与线程安全

| ID | 文件 | 问题 |
|----|------|------|
| M-1 | `FSR3NativeBridge.java:131-143` | `cleanupBridgeContext()` 的 read-then-write 非原子，可能导致 double-free |
| M-2 | `FSRUnifiedManager.java:17-28` | 单例字段 (`currentVersion`, `renderWidth` 等) 非 volatile，跨线程可见性无保证 |
| M-3 | `EnhancedSemaphoreManager.java:50-57` | 帧统计字段 (`totalFrames` 等) 非 volatile/atomic，多线程写入竞争 |
| M-4 | `ZeroCopyFrameSync.java:49-55` | `getFrameCount()` 等 getter 未持锁读取，与 `beginFrame()`/`endFrame()` 写入竞争 |
| M-5 | `FSR3GLVulkanInterop.java:64-65` | `lastSignaledValue`/`lastWaitedValue` 非 volatile，信号量值可能不可见 |
| M-6 | `FSR3ExceptionHandler.java:24-26` | `registered` 和 `previousHandler` 非 volatile，注册/注销竞争 |

### Java 资源管理

| ID | 文件 | 问题 |
|----|------|------|
| M-7 | `FSR3DepthBufferManager.java:225-262` | `createDebugVisualizationResources()` 重复调用泄漏 GL 纹理/FBO |
| M-8 | `FSR3Native.java:1837-1854` | `shutdownAll()` 未清理 `FSR3ResourceManager`、`SemaphorePool`、`ZeroCopyFrameSync` 等资源 |

### Java 反射

| ID | 文件 | 问题 |
|----|------|------|
| M-9 | `RenderTargetHelper.java:110-126` | 暴力扫描所有 int 字段返回第一个正值，可能返回错误值（宽/高而非纹理 ID） |
| M-10 | `MinecraftHelper.java:219-245` | 每次调用 `getWindowWidth()` 等都执行完整反射扫描，60+ FPS 下产生大量 GC 压力 |
| M-11 | 全项目 70+ 处 | `setAccessible(true)` 无模块系统降级处理，Java 16+ 下可能失败 |

### C++ 内存管理

| ID | 文件 | 问题 |
|----|------|------|
| M-12 | `fsr3_resource_manager.cpp:226-348` | `uploadData` 的 staging buffer 在异常路径泄漏（无 RAII） |
| M-13 | `fsr_jni_impl.cpp:387-509` | `HistoryBufferPool` 的 Vulkan 资源使用裸指针，进程终止时泄漏 |
| M-14 | `fsr3_globals.h:485-509` | `SetFrameGenContext` 在锁外 delete 旧上下文，存在竞争窗口 |

### C++ 线程安全

| ID | 文件 | 问题 |
|----|------|------|
| M-15 | `fsr3_globals.cpp:8-16` | `g_vkDevice` 等全局 Vulkan 句柄为普通变量，多线程无同步 |
| M-16 | `fsr_jni_globals.h` | `g_reactiveMaskWidth/Height` 非 atomic，写入持锁但读取未持锁 |
| M-17 | `gl_vulkan_interop.cpp:771-821` | `nativeCleanup` 的 double-check locking 使用普通 bool 而非 atomic |

### C++ GL/Vulkan 互操作

| ID | 文件 | 问题 |
|----|------|------|
| M-18 | `gl_vulkan_interop.cpp:823-839` | 非信号量同步路径使用 `glFinish()` 全管线停顿，严重影响帧节奏 |
| M-19 | `fsr_jni_impl.cpp:3219-3379` | 使用已弃用的 OpenGL 即时模式 (`glBegin`/`glEnd`)，core profile 下不可用 |

### 构建系统

| ID | 文件 | 问题 |
|----|------|------|
| M-20 | `CMakeLists.txt` 全文 | MSVC 编译标志、Windows 路径、`.lib` 扩展名、`wininet` 链接均无平台守卫，Linux/macOS 完全无法构建 |
| M-21 | `build.gradle:153` | Error Prone 因 Guava 冲突被禁用，配置了但未实际运行 |
| M-22 | `build.gradle:156` | `buildNative` 为硬依赖，无法通过 `-x buildNative` 跳过 |

### 配置

| ID | 文件 | 问题 |
|----|------|------|
| M-23 | `toml` + `properties` + `json` | 184 个配置项分布在 3 个文件中，同一设置（如 `enableFSR3`）在多处重复，无文档化的优先级 |

---

## 五、低严重问题 (Low) — 12 项

| ID | 类别 | 问题 |
|----|------|------|
| L-1 | JNI | `FSR3NativeBridge.initialize()` 的 long-to-int 静默截断 |
| L-2 | JNI | `FSRInitializationManager.processFSR3/4` 向原生传递 0 作为深度/运动纹理 |
| L-3 | 反射 | `FSR3DepthBufferManager.getRenderTargetWidth/Height` 每次调用都反射获取 Field |
| L-4 | 反射 | `FSR3DepthBufferManager.getMainRenderTarget` 每次调用都反射获取 Method |
| L-5 | 资源 | `ZeroCopyFrameSync.blitOutputToScreen()` 每帧创建/销毁临时 FBO |
| L-6 | 资源 | `FSR3ResourceManager.SharedTexture.destroy()` 非线程安全的双重释放风险 |
| L-7 | 资源 | `FSR3DepthBufferManager.readDepthBuffer()` 的 ByteBuffer 未显式释放 |
| L-8 | 错误 | `FSR3ErrorRecovery.isRecovering` 在 OOM 场景下可能无法重置 |
| L-9 | 错误 | `FSR3FallbackManager.fallbackHistoryText` StringBuilder 非 final |
| L-10 | 文档 | `AGENTS.md` 为通用模板，与项目无关 |
| L-11 | 文档 | `PROJECT_SPEC.md` 中路径 (`src/main/native/`) 和 C++ 标准 (17 vs 20) 与实际不符 |
| L-12 | 构建 | `build.gradle` 中 "Visual Studio 18 2026" 为虚构版本号 |

---

## 六、仓库卫生问题 — 3 项 (High)

### R-1: Git 中跟踪了大量二进制文件
- **32 个 .pdb 文件** 仍在 git 索引中（.gitignore 规则在之后添加，未执行 `git rm --cached`）
- **2,885 个 `external/` 文件** 仍被跟踪（整个 NVIDIA DLSS UE5 插件、FidelityFX SDK 2.1.1、GLM）
- **4,642 个 `amdsdk/` 文件** 仍被跟踪，含 **138MB zip 文件**
- **`bin/main/` 含编译 .class 文件**

### R-2: 重复代码
- `archived_cpp/fsr4/` 与 `src/main/cpp/fsr4/` 含 **38 个相同文件**
- `amdsdk/` 含 **4 份重叠的 FidelityFX SDK** (3.0.4、2.2.0、FSR4 源码、3.0.4 zip)
- `external/FidelityFX-SDK-2.1.1/` 为第 5 份副本
- 两个同名 `GLStateManager.java`（`fsr3.glstate` 包 vs `render` 包）

### R-3: .gitignore 不完整
- 缺少 `*.obj`、`*.tlog`、`*.lastbuildstate` 等构建产物规则
- 已忽略的目录内容未从索引中移除

---

## 七、正面发现

| 项目 | 评价 |
|------|------|
| JNI 宏体系 | `FSR_JNI_CHECK_EXCEPTION`、`FSR_JNI_ENV_CHECK` 等宏设计良好，覆盖全面 |
| Vulkan 内存管理 | `fsr3_vulkan_memory.cpp` (54 行) 简洁正确，所有分配/释放均有错误检查 |
| Fence 池 | `FencePool` 实现正确，含超时和重试逻辑 |
| 混合自旋锁 | `fsr3_hybrid_spinlock.cpp` 实现正确，自旋-让步-睡眠自适应策略合理 |
| Win32 句柄生命周期 | GL-Vulkan 互操作中正确处理了句柄所有权转移 |
| `JNI_OnUnload` 清理 | 全面清理所有跟踪的资源，重置全局状态 |
| SEH 防护 | `__try/__except` 包裹 Vulkan 驱动调用，防止 JVM 因驱动崩溃 |
| MVP 矩阵互斥 | 所有矩阵 getter/setter 正确使用互斥锁 |
| 错误恢复状态机 | `FSR3ErrorRecovery` 定义了完整的恢复动作序列 |
| 帧节奏控制 | PID 控制器实现自适应帧交付 |

---

## 八、修复优先级建议

### 立即修复 (阻塞发布)
1. **H-3**: `consecutiveErrors++` → `AtomicInteger`
2. **H-4**: JNI 返回数组边界检查
3. **H-5**: VSync 方法重命名 + 错误处理修正
4. **H-6**: DLSS 伪装 DLL 移至归档或添加法律声明

### 短期修复 (1-2 周)
5. **H-2**: 7 处 `vkQueueWaitIdle` 添加超时
6. **M-1**: `cleanupBridgeContext()` 加锁防 double-free
7. **M-7/M-8**: 资源泄漏修复
8. **M-9/M-10**: 反射缓存 + 移除暴力扫描
9. **M-12**: staging buffer RAII 包装
10. **R-1/R-2**: `git rm --cached` 清理二进制/重复文件

### 中期改进 (1-2 月)
11. **H-1**: 拆分 `fsr_jni_impl.cpp`
12. **M-20**: CMake 平台守卫
13. **M-2**: 单例字段 volatile 修复
14. **M-18/M-19**: 替换 `glFinish()` 和弃用 GL 即时模式
15. **M-23**: 统一配置源

### 长期规划
16. 添加自动化测试（至少覆盖 JNI 桥接和配置解析）
17. CI/CD 流水线建立
18. 文档与代码同步更新

---

## 九、统计摘要

| 严重程度 | 数量 |
|----------|------|
| Critical | 0 |
| High | 6 (+ 3 仓库卫生) |
| Medium | 23 |
| Low | 12 |
| **总计** | **44** |

| 类别 | 数量 |
|------|------|
| Java 并发/线程安全 | 8 |
| C++ 内存/线程安全 | 7 |
| JNI 安全 | 4 |
| 构建系统 | 4 |
| 资源泄漏 | 5 |
| 反射使用 | 4 |
| GL/Vulkan 互操作 | 3 |
| 仓库卫生 | 3 |
| 文档准确性 | 3 |
| 配置复杂度 | 1 |
| 安全/伦理 | 1 |
| 错误处理 | 3 |
