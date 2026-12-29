# AGENTS.md — FrameGeneration 项目指南

> 最后更新：2026-11-04（B8b-2 批次同步：拆分 FSR3Native Facade、GL-Vulkan Interop 与 FSRRenderer，Java 文件/行数刷新）

## 项目身份

Minecraft Forge 1.20.1 模组（id=`framegeneration`），将 AMD FidelityFX Super Resolution（FSR 1/2/3/4）上采样与帧生成接入 Minecraft 渲染管线。

- **License**: MIT

- **版本**: 1.2.1，三处一致（`gradle.properties`、`FSR3Constants.MOD_VERSION`、C++ `fsr3_constants.h`）；JNI `getVersion`="3.1.5"、`getFSR3Version`="FSR3 v3.1.5"

- **平台**: Windows-only（MSVC 17 2022 + Vulkan 1.4.x + OpenGL 4.5 互操作）

- **技术栈**: Java 17（Eclipse Temurin，Forge 官方推荐）/ Forge 47.4.16 / ForgeGradle 6.x / C++20 / CMake 3.20+

## 与 AMD 官方最新规范的差距（2026-09 核对）

AMD GPUOpen 现行规范（来源：gpuopen.com/fidelityfx-super-resolution-3、fidelityfx-sdk、FSR-SDK）：

| 规范项        | AMD 官方现状                                                                                                                                                              | 本项目状态                                                                 |
| ---------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------- |
| FSR 3 最新   | **FSR 3.1.5**（FidelityFX SDK 2.x upscaler 内部分支）；帧生成可与第三方 upscaler 解耦                                                                                                  | 已对接 FSR 3.1.5 API                                                     |
| 新一代 ML 技术栈 | **AMD FSR™ SDK v2.3.0**（FSR Upscaling 4.1.1 "Redstone" / FSR Frame Generation 4.0.1 / Ray Regeneration 1.2.0）                                                         | 未迁移（仍基于经典 FSR3 路线）                                                    |
| 分发形态       | FidelityFX SDK 2.0+ **强制使用预构建签名 DLL**（`amd_fidelityfx_loader.dll` + `amd_fidelityfx_upscaler.dll` + `amd_fidelityfx_framegeneration.dll`）；旧 v1.x 静态 lib 方式 deprecated | upscaler/Vulkan backend 仍静态链接预构建 lib；OF/FI/SPD 默认编译 vendored 源码且不与同名静态库重复链接；**官方 DLL 分发尚未迁移** |
| FSR 4      | ML 上采样，需要 Radeon RX 9000 系列（RDNA4）；4.1 起扩展 RX 7000（RDNA3）；非支持硬件自动回退 FSR 3.1.5                                                                                         | 已实现 FSR4 ML 管线（`fsr4/` + `fsr4_ml_impl.cpp`），含硬件检测与回退                 |
| 集成要点       | jitter 模式 / reactive mask / transparency-composition mask / mip-bias / UI composition 回调 / frame pacing 规范                                                            | 已实现（jitter、reactive、UI 分离、FramePacing）                                |

**结论**：项目严格对齐的是 FSR 3.1.5 时代（FidelityFX API）规范。向 FSR SDK v2（Redstone/ML）迁移与采用官方签名 DLL 是后续方向，当前代码无 TODO。AGENTS.md 其余部分描述的是**代码实际状态**，不虚构未实现能力。

## 架构

```
┌──────────────────────────────────────────────────────┐
│ Java 层（src/main/java/，177 个文件，46948 行）      │
│  ┌──────────────┐  ┌──────────────┐  ┌─────────────┐ │
│  │ Mixin 钩子    │  │ FSR 管理器    │  │ JNI 桥       │ │
│  │ (14 个类)     │  │ fsr3/ fsr/   │  │ FSR3Native  │ │
│  └──────────────┘  └──────────────┘  └──────┬──────┘ │
└─────────────────────────────────────────────┼────────┘
                                              │ JNI
┌─────────────────────────────────────────────┼────────┐
│ C++ 原生层（src/main/cpp/，151 个顶层 .cpp）  │        │
│  JNI 模块 fsr_jni_*.cpp（36 个 .cpp + 5 个 .h，另有 15 个测试） │        │
│  Vulkan 后端 + GL 互操作 + FSR3/FSR4 核心     │        │
│  AMD FidelityFX 源码（fidelityfx-official/）  │        │
└──────────────────────────────────────────────────────┘
```

### Java 层要点

| 包                                  | 职责                                                                 | 关键文件                                                                                                                    |
| ---------------------------------- | ------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------- |
| `com.framegeneration`              | 入口                                                                 | `FSR3Mod.java`                                                                                                          |
| `com.framegeneration.config`       | Forge 配置 / 常量 / GUI                                                | `FSR3Config.java`、`FSR3Constants.java`、`ConfigValueResolver.java`                                                       |
| `com.framegeneration.fsr3`         | 核心（FSR3/统一 FSR1-4）                                                 | `FSR3Native.java`（JNI 桥/公开 Facade 入口）、`FSR3Native*Facade.java`（包内实现）、`FSR3GLVulkanInterop.java`、`GLVulkanInterop{Initialization,Textures,Lifecycle}.java` |
| `com.framegeneration.render`       | OpenGL 帧渲染协调与处理                                                  | `FSRRenderer.java`（生命周期/状态）、`FSRRendererEnvironment.java`、`FSRRenderGeometry.java`、`FSRRenderPipeline.java` |
| `com.framegeneration.fsr3.interop` | GL-Vulkan 互操作支撑                                                    | `GLInteropConfig.java`、`GLInteropSemaphore.java`、`GLVulkanValidator.java`                                               |
| `com.framegeneration.fsr3.*`       | depth / fallback / fsr4 / reactive / performance / coordinator 等子包 | 按功能分包                                                                                                                   |
| `com.framegeneration.mixin`        | 14 个 Mixin（单一 `mixins.framegeneration.json`）                       | `MixinLevelRenderer`、`MixinGameRenderer`、`MixinGlStateManager` 等                                                                               |
| `com.framegeneration.util`         | 工具                                                                 | `ReflectionHelper`、`ShaderResourceExtractor` 等                                                                          |

### C++ 层要点

- **JNI 模块**：`fsr_jni_*.cpp` 共 51 个（另 5 个头文件，递归统计），加 `fsr_jni_impl.cpp`（纯协调，无 JNI 函数）。新 JNI 加进对应主题模块，**禁止**写回 `fsr_jni_impl.cpp`。

- **全局状态唯一权威**：`fsr_jni_shared_globals.h`（FencePool / CommandBufferPool / HistoryBufferPool / UICompositeResources）。

- **后端**：Vulkan 优先（`VulkanBackendFactory`）+ OpenGL 劫持 + GL↔VK 互操作（zero-copy 共享纹理/信号量）。官方 OF/FI 主链在单个 command buffer 内依次记录 feed → prepare → optical flow → interpolation → present-back，由 `FSRCommandPool` fence 跟踪并以共享 timeline 衔接两次 GL blit；不逐帧 `vkQueueWaitIdle`。

- **FSR4**：`FSR4Manager` 已接入 `OptimizedGLVulkanFSR` 主链，复用同一 zero-copy command buffer/timeline 完成 dispatch 与现有 blit present；resize 重建并遵守 FSR4→zero-copy 的清理顺序。`fsr4/` 与独立 `fsr4_ml_impl.cpp` 分别持有 Vulkan 上下文，完整接收 exposure/reactive/transparency、MV scale、reset、相机与时序输入；FSR4.0 限 RDNA4，FSR4.1 支持 RDNA4/RDNA3，不支持或失败时显式回退 FSR3。

- **Zero-copy 同步与生命周期**：实现按职责拆为 `fsr3_zerocopy_{impl,resources,lifecycle,sync,manager,pipeline,frame}.cpp`，共享 `fsr3_zerocopy_internal.h`，公开 JNI 不变。Vulkan/GL 均显式使用 timeline semaphore；color 与 reactive/transparency mask 共用 GL→VK 信号，output 与两张 mask 在重写前执行 VK→GL 等待；`FSRCommandPool` 复用独立 zero-copy `FencePool` 的 fence，signaled 后才回收 fence 与 command buffer，未提交失败走 reset 回收；等待 fence 列表预留复用，layout barrier 按线程高水位复用，GL mask signal/wait 使用固定三项栈数组。FSR4 在同一 command buffer 内完成 constants/descriptor dispatch 与 output→history 写回，reset 清空历史；backend 不销毁外部 zero-copy commandPool。初始化统一 RAII 回滚，清理使用有界等待，失败保留资源所有权并进入降级链。

- **Legacy/JNI 闭合**：FSR1 OpenGL cleanup/copy/upscale 使用 `fsr1_official_api.cpp` 的真实实现，cleanup 幂等释放 program/VAO/VBO/FBO。legacy binary/timeline semaphore 返回真实 Vulkan 句柄并登记所有权；signal/wait 以 `boolean` 传播 Vulkan 错误和超时；present mode 在 `WGL_EXT_swap_control` 缺失时显式失败而非伪成功。HUD 使用真实 Vulkan 句柄驱动 GPA，关闭时先执行 GPA shutdown。GL 纹理导入统一注册 VkImage/显存与 GL 资源所有权，失败完整回滚。无语义且无调用方的 `nativeExportGLSemaphore`、`nativeShutdown` 已连同 Java 声明和导出删除。

- **已知超大文件**：zero-copy 主文件已降至 297 行，最大拆分 TU 为 `fsr3_zerocopy_frame.cpp`（913 行）；当前最大 C++ 单体为 `fsr3_gl_impl.cpp`（3058 行）。

### Mixin 注册

- `mixins.framegeneration.json` — 14 个 client mixin（唯一注册文件）

- 使用 `@Inject` 与 MixinExtras 0.4.1 的 `@WrapMethod`/`@WrapOperation`（未用 `@Overwrite`），`conformVisibility: true`，`defaultRequire: 1`；构建同时启用 MixinExtras annotation processor 与 `jarJar` 运行时打包

- `GameRenderer.render` 只由 `MixinGameRenderer` 的一个 `@WrapMethod` 环绕，正常显式顺序为 begin → 原始渲染 → end → UI composite，异常路径直接 abort 且不合成 UI；整个周期与 resize/close 共用生命周期锁。原 `MixinUISeparation` 已合并并移除，不再依赖 RETURN priority 顺序

- `MixinGuiGraphics.drawManaged` 用 `@WrapOperation` 包裹 `Runnable.run()`，`try/finally` 覆盖异常出口；`ThreadLocal` 深度保证嵌套调用仅由最外层配对 begin/end UI capture

- `LevelRenderer.renderLevel` 只由一个 mixin 注入：`MixinLevelRenderer`
  在同一次 HEAD/RETURN 里完成 reactive mask 与运动矢量的收集；HEAD 使用同一帧快照同时更新 `RenderSystem` 投影、运动矢量与 dispatch jitter，并保存 near/far/弧度 FOV、相机位置及上/右/前向量和事件驱动 reset，供 FSR3 与官方 OF/FI 共用。`MixinGlStateManager` 在引擎绑定纹理时应用该帧 mip bias

## 构建

```bash
# Java 仅（跳过 native DLL 构建）
./gradlew build -PskipNative=true

# 完整构建（需 VS2022 + Vulkan SDK + FidelityFX SDK）
./gradlew build

# Native 仅（产出 fsr_native.dll + fsr_shared.lib 于 src/main/cpp/dist_native/）
cmake -S src/main/cpp -B build_native -G "Visual Studio 17 2022" -A x64
cmake --build build_native --config Release

# Native + C++ 单测（GoogleTest 自动获取）
cmake -S src/main/cpp -B build -G "Visual Studio 17 2022" -A x64 -DFSR_BUILD_TESTS=ON
cmake --build build --config Release
ctest -C Release --output-on-failure

# Java 单测仅
./gradlew test -PskipNative=true

# 一键全套（PowerShell）：Java+C++ + clang-format/clang-tidy + SpotBugs
.\build_full.ps1
.\build_native.ps1   # C++ native（自动注入 vcvarsall amd64 + WindowsSdkVersion）
```

**前置**：VS2022 或 VS2026 C++ 工具链、Vulkan SDK 1.4.x、Java 17 Temurin、CMake 3.20+（VS2026 生成器需对应的新版本 CMake）。

**SDK 版本与 native 输入**：`gradle.properties` 的 `fidelityfx_sdk_version=2.2.0` 是唯一权威版本定义；CMake 从中生成 C++ 版本宏，Gradle 生成 Java `FSR3NativeBuildInfo`。完整构建使用 `src/main/cpp/dist_native/`，`-PskipNative=true` 使用 `src/main/resources/native/windows/x64/` 的预编译输入。两者都先经 `prepareNativeRuntime` 暂存到 `build/native-runtime/`，再由 `generateNativeBuildInfo` 从暂存 DLL 计算 SHA-256；`processResources` 只打包这份暂存产物及自动生成的 `sdk_manifest.txt`，不再回写源资源目录。

**Shader 资源**：`build.gradle` 的 `requiredShaderResources` 是唯一必需清单；`generateShaderResourceManifest` 校验文件集合与 SPIR-V 头，生成 Java `ShaderResourceManifest` 和打包清单。`ShaderResourceExtractor` 只从 `/shaders/spirv/` 提取全部必需项，任一项缺失即失败且不发布部分目录；C++ 各 loader 统一经 `LoadSPIRVFile` 按同一 basename 查找。

## 代码规范

（Forge 侧遵循官方 MDK 结构；C++/Java 遵循 Google Style；AMD 侧遵循 FidelityFX API 约定）

### Java（Forge 1.20.1）

- **工具链**：JDK 17 + ForgeGradle 6.x + Mixin 0.8.x + MixinExtras 0.4.1（两者均启用 AP）。Java 兼容级别 17。

- **命名**：`camelCase` 方法/变量、`PascalCase` 类、`UPPER_SNAKE_CASE` 常量。

- **包结构**：`com.framegeneration.<feature>`（按功能分包）。

- **Forge 接口**：事件通过 `@Mod` 入口注册；配置用 Forge 配置系统（`FSR3Config`）；访问 Minecraft 内部字段优先 `@Accessor`/`@Invoker` Mixin，其次才 `ReflectionHelper`。

- **日志**：`FSR3Logger`（SLF4J，`[FSR3]` 前缀，fsr3 包内）；`LogManager.getLogger()`（Log4j2，其余）。占位符 `{}`。

- **空安全**：JetBrains `@Nullable`/`@NotNull`/`@Contract`。

- **线程**：`volatile` 布尔；`AtomicInteger/AtomicBoolean` 计数器；`synchronized`/`Lock` 临界区；禁裸 `int` 跨线程共享。

### C++（C++20 / MSVC）

- **命名**：`snake_case` 函数/变量、`g_` 全局、`m_` 成员、`PascalCase` 类。

- **JNI**：`Java_com_framegeneration_fsr3_FSR3Native_*`；每次 JNI 返回前 `env->ExceptionCheck()`。

- **Vulkan**：所有调用检查 `VkResult`；错误路径输出 `错误码 + 函数 + 文件 + 行号`；RAII 封装优先（`vulkan_raii_wrappers.h`）；资源销毁顺序与创建相反。

- **GL**：核心 1.0 函数直调 `<GL/gl.h>`；扩展函数走 `FSR3OpenGL::GLExtensions::` 前缀。

- **头文件**：`#pragma once`；前向声明优先；`windows_lean.h` 集中提供 `WIN32_LEAN_AND_MEAN`/`NOMINMAX`；`WIN32_LEAN_AND_MEAN` 必须先于 `<uxtheme.h>`/`<commctrl.h>`。

- **日志**：`LOG_INFO/LOG_ERROR/LOG_DEBUG/LOG_WARN`（已带 `#ifndef` 守卫），英文。

### 通用

- **禁止占位符**：零 `TODO/FIXME/XXX/HACK`、空函数、stub、模拟实现。

- **错误处理**：不吞异常；带上下文日志；使用 `FSR3ExceptionHandler`/`DegradationManager` 链式降级（FSR4→FSR3→FSR1→disabled）。standard OpenGL fallback 仅执行 FSR1 EASU+RCAS，不再报告为 FSR2 temporal。

- **格式**：LF 行尾、UTF-8、4 空格缩进；clang-format/clang-tidy 门禁见 CI。

- **Git**：`main` / `develop` / `feature/<x>` / `fix/<x>`；提交 `<type>(<scope>): <subject>`（conventional commits）。

## 测试

- **Java**：43 个测试类（JUnit 5），`./gradlew test -PskipNative=true`。测试 JVM 通过 `framegeneration.native.disable=true` 禁止 GPU/native 初始化；覆盖 config/常量、Manager 线程安全、纯 Java 逻辑、Facade 签名一致性，以及 `abortFrame` 的幂等/异常出口与渲染线程守卫。

- **C++**：28 个 `*_test.cpp`（GoogleTest），≈600+ 用例，`ctest -C Release`。覆盖：全局原子、JNI 工具、FSR4 标志、硬件检测、帧节奏、矩阵/深度，以及 `interop_lifecycle_test` 的 timeline 创建/递增值/耗尽、fence 在途所有权与部分回收、drain 幂等、`TextureRegistry` 注册/注销配对、初始化失败逆序回滚、scope guard、JNI 数组边界。

- **已知缺口**：FSR4 参数结构、JNI 导出和 shader 有静态契约/编译门禁，但 FSR4/Vulkan backend 与 GL↔VK 互操作纹理共享的真实驱动视觉链路，以及官方 OF/FI 双 blit 视觉链路仍无集成测试（需 mock Vulkan 基础设施或真实驱动）。

## CI/CD（.github/workflows/）

- `build.yml`：静态分析 → Java 编译 → C++ 构建（MSVC）→ 警告检查（阈值 **0**，构建默认开启 `FSR_WARNINGS_AS_ERRORS=ON`）→ 集成测试 → 报告

- `static-analysis.yml`：clang-format / clang-tidy / CodeQL（Java+C++）/ Error Prone(禁用中) / SpotBugs / Checkstyle

## 关键文件

| 文件                                                                | 作用                                                                               |
| ----------------------------------------------------------------- | -------------------------------------------------------------------------------- |
| `gradle.properties`                                               | 版本矩阵：`mod_version=1.2.1`、`forge_version=47.4.16`、`minecraft_version=1.20.1`、`fidelityfx_sdk_version=2.2.0` |
| `settings.gradle`                                                 | pluginManagement 镜像仓库（Aliyun），用于解析 ErrorProne 等插件                       |
| `build.gradle`                                                    | ForgeGradle 6.0.24；`-PskipNative=true` 选择预编译输入；native 唯一暂存、清单与 DLL SHA-256/Java 版本生成 |
| `src/main/cpp/CMakeLists.txt`                                     | 原生构建（C++20、VS 自动探测、Vulkan SDK 探测、测试开关 `FSR_BUILD_TESTS`）            |
| `src/main/java/com/framegeneration/FSR3Mod.java`                  | `@Mod` 入口                                                                        |
| `src/main/java/com/framegeneration/fsr3/FSR3Native.java`          | JNI 桥（1115 行，保留 12 个公开 Facade 入口；实现位于包内 `FSR3Native*Facade`） |
| `src/main/java/com/framegeneration/fsr3/FSR3NativeCompat.java`    | 带守卫的兼容层（593 行，null handle / UnsatisfiedLinkError 兜底）                        |
| `src/main/java/com/framegeneration/fsr3/FSR3GLVulkanInterop.java` | 零拷贝 GL-Vulkan 互操作入口（493 行；初始化/纹理/生命周期实现分包内辅助类）                 |
| `src/main/java/com/framegeneration/fsr3/interop/GLInteropConstants.java` | GL_EXT_external_objects 布局 / 句柄常量（唯一出处）                                |
| `src/main/cpp/fsr_jni_impl.cpp`                                   | JNI 协调文件（无 JNI 函数）                                                               |
| `src/main/cpp/fsr_jni_shared_globals.h`                           | 同步原语池唯一权威定义                                                                      |
| `src/main/resources/mixins.framegeneration.json`                  | Mixin 主配置（14 client，唯一注册文件）                                                    |
| `src/main/cpp/NATIVE_STATUS.md`                                   | 原生层实际状态：哪些编译、哪些排除、依赖缺失的后果                                          |

## 技术债（当前已知）

1. **分发形态与官方相悖**：官方 FidelityFX SDK 2.0+ 强制预构建签名 DLL；项目的 upscaler/Vulkan backend 仍静态链接 `src/main/cpp/lib/ffx_*_x64.lib`，OF/FI/SPD 默认使用 vendored 源码且重叠静态库已互斥。当前本地 `signedbin` 只有 DX12 组件且版本为 2.3.0，不能替换 Vulkan 主链的 2.2.0 依赖；官方 DLL 分发迁移尚未闭合。
2. **C++ 超大单体仍存在**：zero-copy 4244 行单体已在 B8b-1 拆为 297/496/554/772/538/613/913 行的 7 个 TU；当前最大单体为 `fsr3_gl_impl.cpp`（3058 行），后续拆分需独立批次。
3. **依赖状态不再静默**：`external/onnxruntime` 缺失导致 FSR4 走非 ML 回退并产生 CMake `WARNING`；OF/FI/SPD vendored 源码默认启用，预构建 FI 库缺少 `ffxFrameInterpolationPrepare`，因此 `FSR_ENABLE_FFX_OFFICIAL_SOURCE=OFF` 会明确配置失败，详见 `NATIVE_STATUS.md`。
4. **Java 超大文件已按职责拆分**：B8b-2 将 `FSR3Native`(1641→1115)、`FSR3GLVulkanInterop`(1153→493)、`FSRRenderer`(1072→475) 拆到包内辅助类，公开 JNI/Facade 与渲染入口不变；`FSR3Native` 仍集中保留全部 JNI 声明，`OptimizedGLVulkanFSR`(1111) 是下一大型 Java 单体候选。
5. **C++ 警告门禁**：B8a 后全量构建实测 **0** 条；`FSR_WARNINGS_AS_ERRORS` 默认 `ON`，CI 警告阈值 0。新增警告必须修复或在最窄作用域显式抑制并说明理由。
6. **预编译资源 DLL 落后于源码**：`src/main/resources/native/windows/x64/fsr_native.dll` 缺少 6 个 FSR4 zero-copy JNI 导出（`dispatchFSR4ZeroCopy`、`initializeFSR4ZeroCopy`、`cleanupFSR4ZeroCopy`、`isFSR4VersionSupported`、`getFrameInterpolationInputView`、`processOfficialFrameInterpolation`）。`-PskipNative=true` 会用该 DLL 暂存为 `build/native-runtime/`，此时 `verify_jni_bindings.ps1` 默认路径报 6 MISSING；对 `dist_native/fsr_native.dll` 校验为 268/268。需在 B9 刷新该资源 DLL。
7. **git 历史断裂**：2026-11-04 对象库丢失，原 `.git` 备份于 `.git.broken-orig`，当前基线提交 `52431f1` 不含既往历史。

## 参考资料（联网核对来源）

- AMD FSR 3.1.5 / FidelityFX SDK 2.x：<https://gpuopen.com/fidelityfx-super-resolution-3/> 、<https://gpuopen.com/amd-fidelityfx-sdk/>

- AMD FSR SDK v2.3（Redstone/ML）：<https://gpuopen.com/amd-fsr-sdk/> 、<https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/>

- Forge 1.20.1 官方入门：<https://docs.minecraftforge.net/en/1.20.1/gettingstarted/> （JDK 17 Temurin、ForgeGradle 6.x、MDK 结构）

