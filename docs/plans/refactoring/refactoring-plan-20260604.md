## FrameGeneration 全量重构方案

**版本**: v1.0  
**日期**: 2026-06-04  
**目标**: 解决审查发现的 73 个问题（10 CRITICAL + 21 HIGH + 24 MEDIUM + 18 LOW）  
**约束**: 不减少、不删除任何功能  

---

## 项目现状摘要

| 维度 | 现状 |
|------|------|
| Java 文件 | 146 个，约 5.2 万行 |
| C++ 文件 | 160+ 个 .cpp + 120+ 个 .h（src/main/cpp/）+ 6 个精简版（src/native/） |
| 包数量 | 28 个 |
| 单例类 | 60 个（占 41%） |
| Manager 类 | 29 个 |
| JNI 函数 | 926 个声明 |
| 核心依赖枢纽 | FSR3Native（275 个 native 方法，23 次被 import）、FSR3Manager（738 行，17 次被 import） |

---

## 阶段划分总览

| 阶段 | 名称 | 修改文件数（估） | 风险 | 依赖 |
|------|------|:---:|:---:|------|
| P0 | 紧急性能修复 | 3 | 低 | 无 |
| P1 | 日志框架统一 | ~95 | 低 | 无 |
| P2 | 异常处理重构 | ~90 | 中 | P1 |
| P3 | 安全加固 | ~10 | 低 | 无 |
| P4 | 工具类与基础设施 | ~8 | 低 | P1 |
| P5 | 重复代码消除 | ~30 | 中 | P4 |
| P6 | 性能深度优化 | ~15 | 中 | P0, P2 |
| P7 | 架构重构 — 状态统一 | ~20 | 高 | P5 |
| P8 | 架构重构 — 巨型类拆分 | ~10 | 高 | P7 |
| P9 | 架构重构 — 类合并与重组 | ~20 | 高 | P7 |
| P10 | C++ 原生层修复 | ~20 | 中 | 无 |
| P11 | 收尾与验证 | 全量 | 低 | 全部 |

---

## P0 — 紧急性能修复（3 个文件，无依赖）

**解决问题**: P0-01 ~ P0-04（4 个帧率杀手）

### P0-01: MixinGameRenderer 的 500ms ReentrantLock

**文件**: `src/main/java/com/framegeneration/mixin/MixinGameRenderer.java`

**现状**: 渲染主循环 `render()` 的 HEAD 和 RETURN 注入点各使用 `mixinLock.tryLock(500, TimeUnit.MILLISECONDS)`，渲染线程最多被阻塞 500ms。

**方案**:
- 将 `ReentrantLock` 替换为 `AtomicBoolean` 的 `compareAndSet` 轻量尝试
- 获取失败时直接 `return`（跳过本帧 FSR 处理），不等待
- resize/close 等关键操作仍使用 `ReentrantLock` 但超时降至 50ms

```java
// 改前
if (mixinLock.tryLock(500, TimeUnit.MILLISECONDS)) {
    try { /* FSR处理 */ } finally { mixinLock.unlock(); }
}

// 改后
if (!fsrProcessing.compareAndSet(false, true)) {
    return; // 上一帧仍在处理，跳过本帧
}
try { /* FSR处理 */ } finally { fsrProcessing.set(false); }
```

### P0-02: 每帧 MVP 矩阵捕获的对象分配

**文件**: `src/main/java/com/framegeneration/mixin/MixinGameRenderer.java`（行 606-631）

**方案**:
- 预分配 `float[]` 数组作为类字段（16 元素 × 4 个矩阵）
- 使用 `System.arraycopy` 填充而非每次 `new float[]`
- 避免每帧产生 8 个短命对象

### P0-03: beginFrameStatic 在全局锁内调用 JNI

**文件**: `src/main/java/com/framegeneration/fsr3/FSR3Manager.java`（行 424-445）

**方案**:
- 将 JNI 调用移出 `synchronized` 块
- 在锁内仅读取必要参数，锁外执行 native 调用

### P0-04: dispatch() 单次调用 4 次 lock/unlock

**文件**: `src/main/java/com/framegeneration/fsr3/FSR3RenderPipeline.java`（行 144-228）

**方案**:
- 使用 `long` 类型的 `AtomicLong` 或 `VarHandle` 替代 ReentrantLock
- 统计更新使用 `AtomicInteger.incrementAndGet()` 无锁操作
- 单次 dispatch 完全无锁化

---

## P1 — 日志框架统一（~95 个文件，无依赖）

**解决问题**: MEDIUM 日志框架混用 4 种 + MEDIUM 日志消息质量差 + LOW 日志只记 getMessage()

### 1.1 确定统一方案

**选择**: 统一使用 SLF4J 门面（`org.slf4j.Logger` + `org.slf4j.LoggerFactory`）

**理由**: Minecraft Forge 的标准做法，项目中已有 `log4j-slf4j-impl` 桥接依赖。

### 1.2 改造 FSR3Logger

**文件**: `src/main/java/com/framegeneration/fsr3/FSR3Logger.java`

保留 FSR3Logger 作为薄封装（保持现有 API 兼容），但内部改为委托 SLF4J：
- 移除自实现的 `formatMessage()` `{}` 占位符替换（SLF4J 原生支持）
- 保留 `debug()` 受系统属性控制的开关逻辑
- 保留 `[FSR3]` 前缀

### 1.3 批量替换

对 90+ 个文件进行替换：

| 原框架 | 替换方式 | 文件数 |
|--------|---------|:---:|
| `org.apache.logging.log4j.Logger` | 改为 `org.slf4j.Logger` + `LoggerFactory` | ~40 |
| `com.mojang.logging.LogUtils` | 改为 `org.slf4j.LoggerFactory` | ~10 |
| 直接静态调用 `FSR3Logger.info/warn/error` | 保留不变（FSR3Logger 已是 SLF4J 封装） | ~40 |

### 1.4 修复截断/乱码日志

**文件**: `src/main/java/com/framegeneration/fsr3/FSR3GLVulkanInterop.java`

修复 20+ 处被截断的中文日志消息，改为完整英文描述：
```java
// 改前: LOGGER.warn("， glFinish/glFlush ")
// 改后: LOGGER.warn("GPU sync required before glFinish/glFlush operation")
```

### 1.5 修复异常日志模式

全项目 40+ 处：
```java
// 改前: LOGGER.error("xxx: {}", e.getMessage());
// 改后: LOGGER.error("xxx", e);
```

---

## P2 — 异常处理重构（~90 个文件，依赖 P1）

**解决问题**: CRITICAL 642 处 catch(Exception) + CRITICAL 41 处 catch(Throwable) + CRITICAL 空 catch

### 2.1 分类处理策略

| 场景 | 当前代码 | 改为 |
|------|---------|------|
| JNI native 调用 | `catch(Exception e)` | `catch(UnsatisfiedLinkError e)` + 让其他异常传播 |
| 反射调用 | `catch(Throwable t)` | `catch(ReflectiveOperationException e)` |
| 文件 IO | `catch(Exception e)` | `catch(IOException e)` |
| 配置解析 | `catch(Exception e)` | `catch(ParseException\|NumberFormatException e)` |
| 初始化入口 | `catch(Exception e)` | 保留宽捕获但添加完整堆栈日志 |
| 热路径每帧调用 | `catch(Exception e) { return false; }` | 移除 try-catch，让异常传播到上层统一处理 |

### 2.2 消除 catch(Throwable)

41 处 `catch(Throwable)` 全部改为更具体的异常类型：
- `FSRRenderer.java`（11 处）→ `catch(ReflectiveOperationException e)`
- `FSR3ErrorRecovery.java`（6 处）→ 按操作类型区分
- `FSR3GLVulkanInterop.java`（10 处）→ `catch(Exception e)`（仍比 Throwable 好）
- `FSR3Native.java`（6 处）→ `catch(UnsatisfiedLinkError | Exception e)`
- `FSR3Manager.java`（4 处）→ 按操作类型区分

### 2.3 消除空 catch

2 处 `catch (NoSuchMethodException ignored) {}` → 添加 `LOGGER.debug("...", ignored)`

### 2.4 try-with-resources 改造

对以下类型的资源强制使用 try-with-resources：
- `InputStream` / `OutputStream`
- `MemoryStack.stackPush()`
- `Files.walk()` / `Files.list()`
- `Connection` / `Channel`

预计新增 ~50 处 try-with-resources。

### 2.5 热路径异常处理优化

对每帧调用的方法（`beginFrame`、`endFrame`、`dispatch`、`processFrame`），将 try-catch 提升到外层统一处理，减少每帧的异常处理开销。

---

## P3 — 安全加固（~10 个文件，无依赖）

**解决问题**: HIGH DLL 劫持 + HIGH JNI 指针安全 + MEDIUM 路径拼接

### 3.1 DLL 加载安全

**涉及文件**:
- `src/main/cpp/framegen_interceptor.cpp`（行 321）
- `src/main/cpp/gpuperfapi_manager.cpp`（行 90-100, 119, 129）
- `src/main/cpp/fsr4_official_api.cpp`（行 162-179）
- `src/main/cpp/fsr4_driver_interface.cpp`（行 187-199）

**方案**: 创建统一的安全加载函数：
```cpp
// 新增 fsr_dll_loader.h / fsr_dll_loader.cpp
HMODULE SafeLoadDLL(const char* dllName) {
    // 1. 移除当前目录搜索
    SetDllDirectoryA("");
    // 2. 使用 LoadLibraryEx 限制搜索路径
    return LoadLibraryExA(dllName, nullptr, 
        LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR);
}
```

### 3.2 JNI 指针校验注册表

**新增文件**: `src/main/cpp/jni_handle_registry.h`

```cpp
class HandleRegistry {
    std::unordered_set<uintptr_t> validHandles_;
    std::mutex mutex_;
public:
    uintptr_t registerHandle(void* ptr);
    bool validateHandle(uintptr_t handle) const;
    void unregisterHandle(uintptr_t handle);
};
```

在 `reinterpret_cast<jlong>(ptr)` 处注册，在 `reinterpret_cast<T*>(handle)` 处校验。

### 3.3 C++ 全局变量 atomic 化

**文件**: `src/native/src/fsr3_native_implementation.cpp`（行 47-78）

将 `g_fsr3FrameIndex`、`g_fsr3Sharpness`、`g_renderScale` 等改为 `std::atomic` 类型。

### 3.4 Files.walk() 修复

**文件**: `FSR3ShaderCompiler.java`（行 154-156）、`SelfContainedNativeLoader.java`（行 403-414）

```java
// 改前
Files.walk(shaderPath).filter(...).forEach(...);

// 改后
try (Stream<Path> stream = Files.walk(shaderPath, 5)) {
    stream.filter(...).forEach(...);
}
```

### 3.5 资源泄漏修复

**文件**: `gpuperfapi_manager.cpp`

在 `shutdown()` 方法中添加 `fclose(g_logFile); g_logFile = nullptr;`。

**文件**: `SelfContainedNativeLoader.java`

确保 DLL 加载失败时关闭已打开的 InputStream。

### 3.6 SHA-256 校验加固

**文件**: `SelfContainedNativeLoader.java`（行 121）

将 `SKIP_SHA256_VALIDATION` 改为仅在 `-Dfsr3.debug=true` 时可用。

---

## P4 — 工具类与基础设施（~8 个文件，依赖 P1）

**解决问题**: HIGH 反射重复 50+ 处 + HIGH 50 个相同单例 + MEDIUM util vs utils

### 4.1 增强 ReflectionHelper

**文件**: `src/main/java/com/framegeneration/util/ReflectionHelper.java`

当前仅有 4 个方法，需要新增以下能力：

```java
// 新增: 多名称方法查找（消除三层嵌套 try-catch）
public static Optional<Method> findMethod(Class<?> clazz, String... names);

// 新增: 多名称字段查找
public static Optional<Field> findField(Class<?> clazz, String... names);

// 新增: 安全调用并返回 Optional
public static <T> Optional<T> invokeSafe(Method method, Object target, Object... args);

// 新增: Method/Field 缓存（消除每帧反射查找）
public static Method getOrCacheMethod(Class<?> clazz, String... names);
public static Field getOrCacheField(Class<?> clazz, String... names);

// 新增: Minecraft 专用的映射名/SRG 名查找
public static Optional<Method> findMinecraftMethod(Class<?> clazz, String mappedName, String srgName);
```

### 4.2 包名统一

将 `com.framegeneration.utils.ModPathFinder` 移动到 `com.framegeneration.util.ModPathFinder`，删除空 `utils` 目录。

### 4.3 单例基类（可选）

考虑到项目规模，引入 `SingletonHolder` 基类可能改动太大。替代方案：

**方案 A（推荐）**: 创建 `@Singleton` 注解 + 编译时检查（仅标记，不改变行为）

**方案 B**: 将最常用的 20 个核心单例改为 Holder Class 模式：
```java
// 改前: DCL 模式
private static volatile FSR3Manager instance;
private static final Object LOCK = new Object();
public static FSR3Manager getInstance() { ... }

// 改后: Holder Class 模式（线程安全，JVM 保证）
private static class Holder {
    static final FSR3Manager INSTANCE = new FSR3Manager();
}
public static FSR3Manager getInstance() { return Holder.INSTANCE; }
```

优先改这 5 个核心单例（被 import 最多）：FSR3Native、FSR3Manager、FSR3FrameGeneration、FSR3GLVulkanInterop、OptimizedGLVulkanFSR。

---

## P5 — 重复代码消除（~30 个文件，依赖 P4）

**解决问题**: HIGH GL 常量重复 + HIGH 反射降级重复 + HIGH DepthBuffer 类重叠

### 5.1 合并 GLVulkanInterop 与 FSR3GLVulkanInterop

**方案**: 
- `GLVulkanInterop`（593 行）是 `FSR3GLVulkanInterop`（1813 行）的精简/早期版本
- 将 `GLVulkanInterop` 改为继承 `FSR3GLVulkanInterop` 的薄委托类（保持向后兼容）
- 修复常量值不一致 bug：`GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT`（0x9590 vs 0x9596）—— 以 OpenGL 扩展规范为准
- 将 GL Layout 常量提取到 `com.framegeneration.fsr3.glstate.GLConstants`

### 5.2 反射降级模式统一

使用 P4 增强的 `ReflectionHelper`，替换以下文件中的三层嵌套 try-catch：

| 文件 | 方法数 | 替换方式 |
|------|:---:|---------|
| `FSRRenderer.java` | 5 | `ReflectionHelper.findMinecraftMethod()` |
| `MinecraftHelper.java` | 15+ | 同上 |
| `FSR3HotkeyManager.java` | 1 | 同上 |
| `VideoSettingsIntegration.java` | 3 | 同上 |

预计消除 ~200 行嵌套 try-catch 代码。

### 5.3 DepthBuffer 类整合

**现状**: `FSR3DepthBuffer`（734 行）+ `FSR3DepthBufferManager`（607 行）+ `FSR3DepthBufferScanner`（140 行）三个类有重复字段。

**方案**: 
- `FSR3DepthBuffer` 保留为数据类（纯字段 + getter/setter）
- `FSR3DepthBufferScanner` 的功能合并到 `FSR3DepthBufferManager`
- `FSR3DepthBufferManager` 负责生命周期管理和扫描检测
- 移除重复字段（`depthInverted`、`nearPlane`、`farPlane` 只在数据类中存在一份）

### 5.4 ReactiveMask 类整合

类似 DepthBuffer：
- `FSR3ReactiveMask` → 数据类
- `FSR3ReactiveMaskManager` → 生命周期管理（合并 Scanner 功能）
- `FSR3ReactiveMaskRenderer` → 渲染逻辑（保留独立）
- `FSR3ReactiveMaskScanner` → 功能合并到 Manager，文件标记 @Deprecated
- `FSR3ReactiveMaskShader` → 着色器逻辑（保留独立）

### 5.5 验证类整合

`FSR3Validator` + `FSR3Verifier` + `FSR3ValidationSystem` 三个类：
- 分析各自的调用者，确定实际使用的方法
- 合并为 `FSR3ValidationSystem`（保留为统一入口）
- 另外两个改为委托类（保持向后兼容）

### 5.6 ShaderManager 整合

`FSR3ShaderManager`（fsr3 包，694 行）vs `FSRShaderManager`（render 包，935 行）：
- 分析两者的实际使用情况
- 统一为 `com.framegeneration.render.ShaderManager`
- 原类改为委托

---

## P6 — 性能深度优化（~15 个文件，依赖 P0 + P2）

**解决问题**: P1-01 ~ P1-07 + P2 系列

### 6.1 FloatBuffer 预分配与复用

**文件**: `FSR3MotionVectors.java`（行 287, 324）、`FSR3DepthBuffer.java`（行 324）

```java
// 改前: 每帧 new FloatBuffer
FloatBuffer buffer = BufferUtils.createFloatBuffer(width * height * 4);

// 改后: 预分配 + 复用
private FloatBuffer motionBuffer; // 在 resize 时分配一次
public void ensureCapacity(int width, int height) {
    int required = width * height * 4;
    if (motionBuffer == null || motionBuffer.capacity() < required) {
        motionBuffer = BufferUtils.createFloatBuffer(required);
    }
    motionBuffer.clear();
}
```

### 6.2 CPU 运动向量计算优化

**文件**: `FSR3MotionVectors.java`（行 320-399）

当前每像素分配 5 个 float[]，1080p 下每帧产生 1000 万+ 短命对象。

**方案**: 使用预分配的扁平数组 + 索引偏移代替逐像素对象分配：
```java
// 改前: 每像素分配对象
for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
        float[] velocity = new float[2]; // 每像素分配!
        // ...
    }
}

// 改后: 使用扁平数组
private final float[] velocities = new float[width * height * 2]; // 预分配
for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
        int idx = (y * width + x) * 2;
        velocities[idx] = /* vx */;
        velocities[idx + 1] = /* vy */;
    }
}
```

### 6.3 热路径日志降级

**文件**: `OptimizedGLVulkanFSR.java` — `blitToScreen`、`performStandardFSR` 等方法

将每帧 30+ 条 INFO 日志降级为 DEBUG：
```java
// 改前
LOGGER.info("Blitting to screen, mode={}", renderMode);
// 改后
LOGGER.debug("Blitting to screen, mode={}", renderMode);
```

### 6.4 FrameData clone 消除

**文件**: `FSR3PerformanceMonitor.java`（行 103）

用对象池替代每帧 clone。

### 6.5 volatile 精简

**文件**: `FSR3Manager.java`、`FSR3FrameGeneration.java` 等

对仅在主线程读写的字段移除 `volatile`，改用普通字段 + 适当的 happens-before 保证。对统计类字段使用 `AtomicInteger`/`AtomicLong` 替代 `volatile int`/`volatile long`。

### 6.6 反射结果缓存

确保所有反射获取的 `Method`/`Field` 通过 `ReflectionHelper.getOrCacheMethod/Field` 缓存，消除每帧重复反射查找。

---

## P7 — 架构重构：状态统一（~20 个文件，依赖 P5）

**解决问题**: CRITICAL FSR 生命周期分散在 7 个 Manager + HIGH 57 个单例全局耦合

### 7.1 引入 FSR3State 值对象

**新增文件**: `src/main/java/com/framegeneration/fsr3/state/FSR3State.java`

```java
/**
 * FSR3 子系统的唯一状态源。线程安全（不可变 + volatile 引用交换）。
 * 所有 Manager 通过引用此对象获取状态，而非各自维护副本。
 */
public final class FSR3State {
    // 渲染配置
    public final int renderWidth, renderHeight;
    public final int displayWidth, displayHeight;
    public final float sharpness;
    public final float renderScale;
    public final QualityMode qualityMode;
    public final int fsrVersion;
    
    // 状态标志
    public final boolean enabled;
    public final boolean initialized;
    public final boolean frameGenerationEnabled;
    
    // Vulkan 句柄
    public final long vkInstance, vkPhysicalDevice, vkDevice;
    public final long fsr3Context;
    
    // 性能统计
    public final float averageFrameTime;
    public final float currentFPS;
    
    // Builder 模式构造
    public static Builder builder() { ... }
    public FSR3State withRenderSize(int w, int h) { ... } // 返回新实例
}
```

### 7.2 引入 FSR3StateHolder（状态容器）

**新增文件**: `src/main/java/com/framegeneration/fsr3/state/FSR3StateHolder.java`

```java
/**
 * 持有当前 FSR3State 的原子引用。
 * 状态变更通过 CAS 操作实现无锁更新。
 */
public class FSR3StateHolder {
    private final AtomicReference<FSR3State> state = new AtomicReference<>(FSR3State.DEFAULT);
    
    public FSR3State get() { return state.get(); }
    public void update(Function<FSR3State, FSR3State> updater) { ... }
}
```

### 7.3 改造现有 Manager

将 7 个核心 Manager 的重复状态字段改为引用 `FSR3StateHolder`：

| Manager | 移除的重复字段 | 改为 |
|---------|---------------|------|
| FSR3Manager | renderWidth/Height, displayWidth/Height, sharpness, qualityMode, fsrVersion, vkInstance/PhysicalDevice/Device, fsr3Context | `stateHolder.get().renderWidth` 等 |
| FSR3FrameGeneration | enabled, initialized, frameWidth/Height | 同上 |
| FSR3Renderer | 相关配置字段 | 同上 |
| FSR3SDKManager | 相关配置字段 | 同上 |
| FSR3ExtendedManager | 相关配置字段 | 同上 |
| OfficialFSRManager | 相关配置字段 | 同上 |
| FSRUnifiedManager | 相关配置字段 | 同上 |

每个 Manager 保留自己独有的状态（如 FSR3Manager 的帧统计、FSR3FrameGeneration 的帧计数），仅移除重复的共享状态。

---

## P8 — 架构重构：巨型类拆分（~10 个文件，依赖 P7）

**解决问题**: CRITICAL FSR3Native 2705 行 + HIGH OptimizedGLVulkanFSR 2518 行

### 8.1 FSR3Native.java 拆分

**现状**: 2705 行，275 个 native 方法声明 + 14 个 Facade 内部类。

**方案**: 将 14 个 Facade 内部类提取为独立文件：

```
com.framegeneration.fsr3.native/
  ├── FSR3Native.java              (保留: 类加载 + Safe 包装 + 静态常量)
  ├── backend/NativeBackend.java    (from BackendFacade, ~60 native 方法)
  ├── context/NativeContext.java    (from ContextFacade, ~40 native 方法)
  ├── framegen/NativeFrameGen.java  (from FrameGenFacade, ~30 native 方法)
  ├── upscale/NativeUpscale.java    (from UpscaleFacade, ~25 native 方法)
  ├── depth/NativeDepth.java        (from DepthFacade, ~30 native 方法)
  ├── sync/NativeSync.java         (from SyncFacade, ~20 native 方法)
  ├── ui/NativeUI.java             (from UIFacade, ~15 native 方法)
  ├── debug/NativeDebug.java       (from DebugFacade, ~10 native 方法)
  ├── matrix/NativeMatrix.java     (from MatrixFacade, ~10 native 方法)
  ├── resource/NativeResource.java (from ResourceFacade, ~15 native 方法)
  ├── gl/NativeGL.java             (from GLFacade, ~10 native 方法)
  └── fsr4/NativeFSR4.java         (from FSR4Facade, ~20 native 方法)
```

FSR3Native 保留为门面类，通过静态委托调用：
```java
public class FSR3Native {
    public static final NativeBackend backend = new NativeBackend();
    public static final NativeContext context = new NativeContext();
    // ... 保持 API 兼容
}
```

### 8.2 OptimizedGLVulkanFSR.java 拆分

**现状**: 2518 行，包含完整渲染管线。

**方案**: 按职责拆分为 4 个类：

```
com.framegeneration.fsr3.render/
  ├── OptimizedGLVulkanFSR.java     (保留: 单例入口 + 降级状态机)
  ├── GLStatePreserver.java         (GL 状态保存/恢复, ~200 行)
  ├── FramePacingController.java    (帧节奏控制, ~150 行)
  └── DegradationManager.java       (三级降级逻辑, ~200 行)
```

`OptimizedGLVulkanFSR` 保留为门面，`initialize()`、`beginFrame()`、`endFrame()` 的核心逻辑委托给上述组件。

### 8.3 FSR3GLVulkanInterop.java 拆分

**现状**: 1813 行。

**方案**: 提取：
- `SemaphoreManager`（信号量管理，~300 行）
- `SharedTextureRegistry`（共享纹理映射，~200 行）
- `ZeroCopyEngine`（零拷贝逻辑，~200 行）
- `ErrorTracker`（错误跟踪/统计，~150 行）

---

## P9 — 架构重构：类合并与重组（~20 个文件，依赖 P7）

**解决问题**: HIGH 功能重叠类群 + MEDIUM 34 个 Manager + MEDIUM 包结构碎片化

### 9.1 包结构重组

将 `com.framegeneration.fsr3`（73 个文件的大包）按职责拆分到已有和新建的子包：

```
com.framegeneration.fsr3/
  ├── FSR3Native.java         (门面)
  ├── FSR3Manager.java        (保留，职责收窄为生命周期管理)
  ├── FSR3FrameGeneration.java
  ├── FSR3Logger.java
  ├── FSR3Constants.java
  │
  ├── state/                  (新增 - P7 的 FSR3State)
  ├── native/                 (新增 - P8 的 Native 门面)
  ├── render/                 (新增 - 渲染管线)
  │   ├── OptimizedGLVulkanFSR.java (from P8)
  │   ├── GLStatePreserver.java
  │   └── FSR3RenderPipeline.java
  │
  ├── backend/                (已有 - Vulkan 后端)
  ├── context/                (已有 - 上下文)
  ├── coordinator/            (已有 - 渲染协调)
  ├── debug/                  (已有 - 调试)
  ├── fallback/               (已有 - 降级)
  ├── framegen/               (已有 - 帧生成)
  ├── fsr4/                   (已有 - FSR4)
  ├── glstate/                (已有 - GL 状态)
  ├── interop/                (已有 - GL 互操作, 合并 GLVulkanInterop)
  ├── matrix/                 (已有 - 矩阵)
  ├── official/               (已有 - 官方 SDK)
  ├── performance/            (已有 - 性能)
  ├── resource/               (已有 - 资源)
  ├── sync/                   (已有 - 同步)
  ├── ui/                     (已有 - UI)
  ├── upscale/                (已有 - 超分辨率)
  │
  ├── depth/                  (新增 - 深度缓冲, 合并 3 个类)
  ├── motion/                 (新增 - 运动向量, 合并 2 个类)
  ├── reactive/               (新增 - 反应掩码, 整合 5 个类)
  ├── shader/                 (新增 - 着色器, 合并 2 个类)
  └── validation/             (新增 - 验证, 合并 3 个类)
```

### 9.2 降级管理器合并

`FSR3FallbackManager`（21.7 KB）与 `SmartFallbackManager`（3.5 KB）：
- 分析两者的调用关系
- 合并为一个 `com.framegeneration.fsr3.fallback.FallbackManager`
- 保留原类名作为 @Deprecated 委托

### 9.3 资源管理器合并

`FSR3ResourceManager`（fsr3 包）与 `ResourceManager`（fsr3.resource 包）：
- 合并到 `com.framegeneration.fsr3.resource.ResourceManager`

### 9.4 着色器管理器合并

`FSR3ShaderManager`（fsr3 包）与 `FSRShaderManager`（render 包）：
- 合并到 `com.framegeneration.fsr3.shader.ShaderManager`

### 9.5 迁移计划

每个类的迁移遵循以下模式：
1. 在新包中创建目标类
2. 原类改为继承/委托目标类，标记 `@Deprecated(since = "3.0", forRemoval = true)`
3. 逐步将调用者改为引用新类
4. 在后续版本中移除 @Deprecated 类

---

## P10 — C++ 原生层修复（~20 个文件，无依赖）

**解决问题**: HIGH JNI 指针安全 + MEDIUM C++ 全局状态 + MEDIUM 单例线程安全 + HIGH 资源泄漏

### 10.1 JNI 句柄注册表

**新增文件**: `src/main/cpp/jni_handle_registry.h` + `.cpp`

实现线程安全的句柄注册/校验/注销：
- 所有 `reinterpret_cast<jlong>(ptr)` 后调用 `registerHandle`
- 所有 `reinterpret_cast<T*>(handle)` 前调用 `validateHandle`
- 资源销毁时调用 `unregisterHandle`

在 debug 模式下启用完整校验，release 模式下仅做 nullptr 检查。

### 10.2 安全 DLL 加载

**新增文件**: `src/main/cpp/fsr_dll_loader.h` + `.cpp`

统一封装 `LoadLibraryEx` + 路径规范化 + 存在性检查。替换 18 处 `LoadLibraryA/W` 调用。

### 10.3 全局变量 atomic 化

**文件**: `fsr3_native_implementation.cpp`

```cpp
// 改前
static int g_fsr3FrameIndex = 0;
static float g_fsr3Sharpness = 0.0f;

// 改后
static std::atomic<int> g_fsr3FrameIndex{0};
static std::atomic<float> g_fsr3Sharpness{0.0f};
```

### 10.4 C++ 单例统一为 Meyer's 模式

**文件**: `async_layout_transition.cpp`

```cpp
// 改前: 指针式单例
static AsyncLayoutTransitionManager* instance_ = nullptr;

// 改后: Meyer's 单例
AsyncLayoutTransitionManager& GetInstance() {
    static AsyncLayoutTransitionManager instance;
    return instance;
}
```

### 10.5 文件句柄泄漏修复

**文件**: `gpuperfapi_manager.cpp`

在 `shutdown()` 中添加 `fclose(g_logFile); g_logFile = nullptr;`。
在所有 `fopen` 失败后确保不访问 `g_logFile`。

### 10.6 FSR3PerformanceHUD 空句柄修复

**文件**: `src/main/java/com/framegeneration/hud/FSR3PerformanceHUD.java`（行 108-114）

将硬编码的 `vkInstance=0, vkPhysicalDevice=0, vkDevice=0` 改为从 `FSR3Manager` 获取实际句柄。

---

## P11 — 收尾与验证

### 11.1 编译验证

- `gradlew build` 确保 Java 编译通过
- CMake 构建确保 C++ 编译通过

### 11.2 回归检查清单

- [ ] Mod 加载不崩溃
- [ ] FSR3 初始化正常
- [ ] 帧生成开关正常
- [ ] 质量模式切换正常
- [ ] DLSS 拦截器正常
- [ ] 性能 HUD 显示正确
- [ ] 配置界面正常
- [ ] 热键功能正常

### 11.3 清理

- 移除 16 个 `@Deprecated(forRemoval = true)` 的方法
- 删除空 `utils` 目录
- 清理无意义的模板注释
- 删除 `src/native/src/` 精简版（与 `src/main/cpp/` 功能重复）

---

## 风险评估

| 风险 | 影响 | 缓解措施 |
|------|------|---------|
| 大规模重构引入新 bug | 高 | 每个阶段完成后做编译验证 + 手动回归测试 |
| 包移动导致 Mixin 配置失效 | 中 | 同步更新 `mixins.framegeneration.json` 中的类路径 |
| 单例模式改动影响初始化顺序 | 中 | Holder Class 模式保证 JVM 级线程安全初始化 |
| C++ 句柄注册表的性能开销 | 低 | Release 模式仅做 nullptr 检查 |
| 反射缓存引入内存泄漏 | 低 | 使用 WeakHashMap 缓存，允许 GC 回收 |

---

## 执行顺序与并行策略

```
Week 1:
  并行: [P0 紧急性能修复] + [P1 日志统一] + [P3 安全加固] + [P10 C++ 修复]
  
Week 2:
  串行: [P2 异常处理重构] (依赖 P1)
  并行: [P4 工具类基础设施]

Week 3:
  串行: [P5 重复代码消除] (依赖 P4)
  并行: [P6 性能深度优化] (依赖 P0 + P2)

Week 4:
  串行: [P7 状态统一] → [P8 巨型类拆分] → [P9 类合并重组]
  
Week 5:
  [P11 收尾验证]
```

---

## 预估改动量

| 阶段 | 新增文件 | 修改文件 | 删除文件 | 预估行数变动 |
|------|:---:|:---:|:---:|:---:|
| P0 | 0 | 3 | 0 | -50/+80 |
| P1 | 0 | ~95 | 0 | -200/+300 |
| P2 | 0 | ~90 | 0 | -800/+600 |
| P3 | 3 | ~10 | 0 | +200 |
| P4 | 0 | ~8 | 0 | -20/+300 |
| P5 | 1 | ~30 | 0 | -500/+400 |
| P6 | 0 | ~15 | 0 | -200/+300 |
| P7 | 2 | ~20 | 0 | +500/-300 |
| P8 | ~15 | ~5 | 0 | +600/-600（净 0） |
| P9 | ~5 | ~20 | ~5 | +400/-400（净 0） |
| P10 | 4 | ~20 | 0 | +400/-100 |
| P11 | 0 | ~10 | ~10 | -200 |
| **总计** | **~30** | **~130** | **~15** | **净 +230** |
