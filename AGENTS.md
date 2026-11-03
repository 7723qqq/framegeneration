# AGENTS.md — FrameGeneration 项目指南

> 最后更新：2026-11-04（重构后同步：Mixin 数量、文件/行数、CMake 排除项、原生依赖状态）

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
| 分发形态       | FidelityFX SDK 2.0+ **强制使用预构建签名 DLL**（`amd_fidelityfx_loader.dll` + `amd_fidelityfx_upscaler.dll` + `amd_fidelityfx_framegeneration.dll`）；旧 v1.x 静态 lib 方式 deprecated | 静态链接 `lib/ffx_*_x64.lib` + 本地编译 `fidelityfx-official/` 源码，**与官方推荐相反** |
| FSR 4      | ML 上采样，需要 Radeon RX 9000 系列（RDNA4）；4.1 起扩展 RX 7000（RDNA3）；非支持硬件自动回退 FSR 3.1.5                                                                                         | 已实现 FSR4 ML 管线（`fsr4/` + `fsr4_ml_impl.cpp`），含硬件检测与回退                 |
| 集成要点       | jitter 模式 / reactive mask / transparency-composition mask / mip-bias / UI composition 回调 / frame pacing 规范                                                            | 已实现（jitter、reactive、UI 分离、FramePacing）                                |

**结论**：项目严格对齐的是 FSR 3.1.5 时代（FidelityFX API）规范。向 FSR SDK v2（Redstone/ML）迁移与采用官方签名 DLL 是后续方向，当前代码无 TODO。AGENTS.md 其余部分描述的是**代码实际状态**，不虚构未实现能力。

## 架构

```
┌──────────────────────────────────────────────────────┐
│ Java 层（src/main/java/，157 个文件，约 4.7 万行）      │
│  ┌──────────────┐  ┌──────────────┐  ┌─────────────┐ │
│  │ Mixin 钩子    │  │ FSR 管理器    │  │ JNI 桥       │ │
│  │ (14 个类)     │  │ fsr3/ fsr/   │  │ FSR3Native  │ │
│  └──────────────┘  └──────────────┘  └──────┬──────┘ │
└─────────────────────────────────────────────┼────────┘
                                              │ JNI
┌─────────────────────────────────────────────┼────────┐
│ C++ 原生层（src/main/cpp/，151 个顶层 .cpp）  │        │
│  JNI 模块 fsr_jni_*.cpp（41 个文件）          │        │
│  Vulkan 后端 + GL 互操作 + FSR3/FSR4 核心     │        │
│  AMD FidelityFX 源码（fidelityfx-official/）  │        │
└──────────────────────────────────────────────────────┘
```

### Java 层要点

| 包                                  | 职责                                                                 | 关键文件                                                                                                                    |
| ---------------------------------- | ------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------- |
| `com.framegeneration`              | 入口                                                                 | `FSR3Mod.java`                                                                                                          |
| `com.framegeneration.config`       | Forge 配置 / 常量 / GUI                                                | `FSR3Config.java`、`FSR3Constants.java`、`ConfigValueResolver.java`                                                       |
| `com.framegeneration.fsr3`         | 核心（FSR3/统一 FSR1-4）                                                 | `FSR3Native.java`（JNI 桥）、`FSR3GLVulkanInterop.java`、`FSR3Manager.java`、`OptimizedFSRConfig/FramePacing/RenderLoop.java` |
| `com.framegeneration.fsr3.interop` | GL-Vulkan 互操作支撑                                                    | `GLInteropConfig.java`、`GLInteropSemaphore.java`、`GLVulkanValidator.java`                                               |
| `com.framegeneration.fsr3.*`       | depth / fallback / fsr4 / reactive / performance / coordinator 等子包 | 按功能分包                                                                                                                   |
| `com.framegeneration.mixin`        | 14 个 Mixin（单一 `mixins.framegeneration.json`）                       | `MixinLevelRenderer`、`MixinGuiGraphics` 等                                                                               |
| `com.framegeneration.util`         | 工具                                                                 | `ReflectionHelper`、`ShaderResourceExtractor` 等                                                                          |

### C++ 层要点

- **JNI 模块**：`fsr_jni_*.cpp` 共 41 个文件（含 2 个头文件），加 `fsr_jni_impl.cpp`（纯协调，无 JNI 函数）。新 JNI 加进对应主题模块，**禁止**写回 `fsr_jni_impl.cpp`。

- **全局状态唯一权威**：`fsr_jni_shared_globals.h`（FencePool / CommandBufferPool / HistoryBufferPool / UICompositeResources）。

- **后端**：Vulkan 优先（`VulkanBackendFactory`）+ OpenGL 劫持 + GL↔VK 互操作（zero-copy 共享纹理/信号量）。

- **FSR4**：`fsr4/` 子目录 + `fsr4_ml_impl.cpp` + ONNX 推理（`fsr4_onnx_inference.cpp`）。

- **已知超大文件**：`fsr3_zerocopy_impl.cpp`（4081 行）为全项目最大单体，后续拆分目标（见技术债）。

### Mixin 注册

- `mixins.framegeneration.json` — 14 个 client mixin（唯一注册文件）

- 全部使用 `@Inject`（未用 `@Overwrite`），`conformVisibility: true`，`defaultRequire: 1`

- `GameRenderer.render` 上有两个注入器，注入点互不覆盖：
  `MixinGameRenderer`（priority 800，HEAD/RETURN 帧首尾 FSR 生命周期）与
  `MixinUISeparation`（priority 850，RETURN 之后把 UI 合成到主渲染目标）

- `LevelRenderer.renderLevel` 只由一个 mixin 注入：`MixinLevelRenderer`
  在同一次 HEAD/RETURN 里完成 reactive mask 与运动矢量的收集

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

**前置**：VS2022、Vulkan SDK 1.4.x、Java 17 Temurin、CMake 3.20+、（可选）`FIDELITYFX_SDK_ROOT`。

**SDK 路径**（参考）：`amdsdk/amdsdk/FidelityFX-SDK-release-FSR3-3.0.4/` 为旧版 FSR3 SDK 路径；`FIDELITYFX_SDK_VERSION = 2.2.0`（Java `FSR3Constants`）。注意项目内 SDK 版本引用分散（见技术债第 1 条）。

## 代码规范

（Forge 侧遵循官方 MDK 结构；C++/Java 遵循 Google Style；AMD 侧遵循 FidelityFX API 约定）

### Java（Forge 1.20.1）

- **工具链**：JDK 17 + ForgeGradle 6.x + Mixin 0.8.x（MDK 默认 AP）。Java 兼容级别 17。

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

- **错误处理**：不吞异常；带上下文日志；使用 `FSR3ExceptionHandler`/`DegradationManager` 链式降级（FSR4→FSR3→FSR2→FSR1→disabled）。

- **格式**：LF 行尾、UTF-8、4 空格缩进；clang-format/clang-tidy 门禁见 CI。

- **Git**：`main` / `develop` / `feature/<x>` / `fix/<x>`；提交 `<type>(<scope>): <subject>`（conventional commits）。

## 测试

- **Java**：约 40 个测试类（JUnit 5），`./gradlew test -PskipNative=true`。覆盖：config/常量、Manager 线程安全、纯 Java 逻辑、Facade 签名一致性。

- **C++**：20+ 测试文件（GoogleTest），≈600+ 用例，`ctest -C Release`。覆盖：全局原子、JNI 工具、FSR4 标志、硬件检测、帧节奏、矩阵/深度。

- **已知缺口**：FSR4 dispatch 全链路、Vulkan backend 生命周期、GL↔VK 互操作纹理共享无集成测试（需 mock Vulkan 基础设施）。

## CI/CD（.github/workflows/）

- `build.yml`：静态分析 → Java 编译 → C++ 构建（MSVC）→ 警告检查 → 集成测试 → 报告

- `static-analysis.yml`：clang-format / clang-tidy / CodeQL（Java+C++）/ Error Prone(禁用中) / SpotBugs / Checkstyle

## 关键文件

| 文件                                                                | 作用                                                                               |
| ----------------------------------------------------------------- | -------------------------------------------------------------------------------- |
| `gradle.properties`                                               | 版本矩阵：`mod_version=1.2.1`、`forge_version=47.4.16`、`minecraft_version=1.20.1`      |
| `settings.gradle`                                                 | pluginManagement 镜像仓库（Aliyun），用于解析 ErrorProne 等插件                       |
| `build.gradle`                                                    | ForgeGradle 6.0.24；Error Prone 编译选项已禁用（Guava 31/32 冲突）；`-PskipNative=true` 跳过 native |
| `src/main/cpp/CMakeLists.txt`                                     | 原生构建（C++20、VS 自动探测、Vulkan SDK 探测、测试开关 `FSR_BUILD_TESTS`）            |
| `src/main/java/com/framegeneration/FSR3Mod.java`                  | `@Mod` 入口                                                                        |
| `src/main/java/com/framegeneration/fsr3/FSR3Native.java`          | JNI 桥（1530 行，含 12 个内部 Facade）                                                  |
| `src/main/java/com/framegeneration/fsr3/FSR3NativeCompat.java`    | 带守卫的兼容层（593 行，null handle / UnsatisfiedLinkError 兜底）                        |
| `src/main/java/com/framegeneration/fsr3/FSR3GLVulkanInterop.java` | 零拷贝 GL-Vulkan 互操作（1153 行）                                                        |
| `src/main/java/com/framegeneration/fsr3/interop/GLInteropConstants.java` | GL_EXT_external_objects 布局 / 句柄常量（唯一出处）                                |
| `src/main/cpp/fsr_jni_impl.cpp`                                   | JNI 协调文件（无 JNI 函数）                                                               |
| `src/main/cpp/fsr_jni_shared_globals.h`                           | 同步原语池唯一权威定义                                                                      |
| `src/main/resources/mixins.framegeneration.json`                  | Mixin 主配置（14 client，唯一注册文件）                                                    |
| `src/main/cpp/NATIVE_STATUS.md`                                   | 原生层实际状态：哪些编译、哪些排除、依赖缺失的后果                                          |

## 技术债（当前已知）

1. **分发形态与官方相悖**：官方 FidelityFX SDK 2.0+ 强制预构建签名 DLL；项目仍静态链接本地编译 FFX 静态库（`src/main/cpp/lib/`）。
2. **`fsr3_zerocopy_impl.cpp` 4081 行**：全项目最大单体，阅读与维护成本高，建议拆分。
3. **死代码（文件级）**：`zerocopy_degradation_manager.{h,cpp}`（`SmartDegradationManager` 无调用点）；`fsr3_real_implementation.*` / `fsr3_complete_implementation.*` 已从 CMake 排除但头文件残留。
4. **CMake 排除项**：`fsr3_integration_manager.cpp` 与 `render_backend_manager.cpp` 零引用，已移出 `SOURCES` 并在 `CMakeLists.txt` 中注明；如需启用需先接回调用链。
5. **可选依赖缺失时不再静默**：`external/onnxruntime` 缺失导致 FSR4 走非 ML 回退，`FSR_ENABLE_FFX_OFFICIAL_SOURCE=OFF` 导致 vendored 源码不编译——两者现均为 CMake `WARNING`，详见 `NATIVE_STATUS.md`。
6. **硬编码 shader 清单**：`ShaderResourceExtractor.java` 硬编码 .spv 文件名列表，与 C++ `LoadSPIRVFile` 靠人工同步；改名即静默失败。
7. **超大 Java 文件**：`FSR3Native`(1530)、`FSR3GLVulkanInterop`(1153)、`FSRRenderer`(1071)，阅读与维护成本高。
8. **`MixinGuiGraphics` HEAD/TAIL 无 finally 语义**：`drawManaged` 中途异常会使 UI separation FBO 状态残留。
9. **C++ 警告**：约 83 条历史警告（C4505/C4189/C4244/C4458）需逐步归零。
10. **git 历史断裂**：2026-11-04 对象库丢失，原 `.git` 备份于 `.git.broken-orig`，当前基线提交 `52431f1` 不含既往历史。

## 参考资料（联网核对来源）

- AMD FSR 3.1.5 / FidelityFX SDK 2.x：<https://gpuopen.com/fidelityfx-super-resolution-3/> 、<https://gpuopen.com/amd-fidelityfx-sdk/>

- AMD FSR SDK v2.3（Redstone/ML）：<https://gpuopen.com/amd-fsr-sdk/> 、<https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/>

- Forge 1.20.1 官方入门：<https://docs.minecraftforge.net/en/1.20.1/gettingstarted/> （JDK 17 Temurin、ForgeGradle 6.x、MDK 结构）

