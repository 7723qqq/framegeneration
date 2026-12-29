# FrameGeneration 项目总览

**最后更新**: 2026-12-29
**基线**: `master` @ `abb291e`（B1–B8b-2 批次已提交）
**仓库**: <https://github.com/7723qqq/framegeneration>

---

## 项目定位

Minecraft 1.20.1 Forge **客户端渲染模组**（mod id `framegeneration`，MIT，v1.2.1），把 AMD FidelityFX Super Resolution（FSR 1/2/3/4）的上采样与帧生成接入 Minecraft 的 OpenGL 渲染管线。

- **平台**: Windows-only（MSVC + Vulkan 1.4.x + OpenGL 4.5 互操作）
- **技术栈**: Java 17（Forge 47.4.16 / ForgeGradle 6.x）+ C++20（CMake 3.20+）
- **SDK 版本定义**: `gradle.properties` 的 `fidelityfx_sdk_version=2.2.0`（唯一权威）
- **JNI 版本串**: `getVersion` = `3.1.5`，`getFSR3Version` = `FSR3 v3.1.5`

它解决的问题：让显卡用低于窗口分辨率的内部渲染分辨率出图，再用超分算法放大回窗口分辨率，或在两帧真实帧之间插入生成帧，以较小画质代价换取帧率。

## 用户功能

- **上采样**: FSR1（空间）、FSR2/3（时间性 + 运动矢量）、FSR4（ML 模型，FSR4.0 限 RDNA4，FSR4.1 支持 RDNA3，不支持或失败时回退 FSR3）
- **帧生成**: FSR3 Frame Generation、AFMF 类光流插帧（experimental，默认关闭）
- **渲染配套**: 相机抖动（jitter）、运动矢量生成、深度缓冲接入、透明物体 reactive mask、UI 分离合成
- **交互**:
  - `F1` 性能（50% 渲染比例）/ `F2` 均衡（59%）/ `F3` 质量（67%）/ `F4` 超级质量（77%）
  - `F5` 开关性能 HUD，`F6` 开关 FSR，`F7` A/B 对比模式
  - Forge 配置（`config/FSR3Config.java`）: `fsrVersion`（0=关、1–4）、`fsr3Quality`、`fsr3RenderScale`、`fsr3Sharpness`、`enableCAS`、`enableFSR3FrameGeneration`、`enableAutoFallback`、`enableZeroCopy`、`enableReactiveMask`、`enableUISeparation` 等
  - `/fsr3` 命令（`command/FSR3Commands.java`）

## 架构

```
┌──────────────────────────────────────────────────────────┐
│ Java 层（src/main/java/，177 文件，46,935 行）            │
│  入口 FSR3Mod.java                                        │
│  Mixin 14 个（mixin/，单一 mixins.framegeneration.json）   │
│  渲染协调 render/ + fsr3/（Manager、OptimizedGLVulkanFSR、 │
│  OptimizedFSRRenderLoop、配置、HUD、命令）                 │
│  JNI 桥 fsr3/FSR3Native.java（公开入口）+ 12 个 *Facade    │
└──────────────────────────┬───────────────────────────────┘
                           │ JNI
┌──────────────────────────┴───────────────────────────────┐
│ C++ 原生层（src/main/cpp/，151 顶层 .cpp + 144 顶层 .h）   │
│  JNI 模块 fsr_jni_*.cpp（36 .cpp + 5 .h，另有 15 测试）    │
│  Vulkan 后端 + GL 互操作 + FSR3/FSR4 核心                  │
│  Zero-copy: fsr3_zerocopy_{impl,resources,lifecycle,      │
│    sync,manager,pipeline,frame}.cpp + _internal.h         │
│  FidelityFX 源码 fidelityfx-official/ + 预编译 lib/ffx_*   │
└──────────────────────────────────────────────────────────┘
```

Java 渲染钩子（`mixin/` 14 个类）:

- `MixinGameRenderer`：`@WrapMethod` 环绕 `GameRenderer.render`，顺序为 begin → 原始渲染 → end → UI composite；异常路径 abort 且不合成 UI
- `MixinLevelRenderer`：`LevelRenderer.renderLevel` 唯一注入点，同一次 HEAD/RETURN 里收集 reactive mask 与运动矢量，并更新 `RenderSystem` 投影、jitter、相机信息与事件驱动 reset
- `MixinGlStateManager`：绑定纹理时应用当帧 mip bias
- `MixinGuiGraphics`：`@WrapOperation` 包裹 `drawManaged` 的 `Runnable.run()`，`ThreadLocal` 深度保证嵌套只由最外层配对 begin/end

原生层构建产物（`src/main/cpp/CMakeLists.txt`）:

| 目标 | 内容 |
|---|---|
| `fsr_native.dll` | JNI 主库（模组加载） |
| `framegen_interceptor.dll` | 独立 DLSS 伪装 DLL |
| `fsr_shared`（静态） | `SOURCES` 的子集 |
| `ffx_official`（静态） | `fidelityfx-official/` 下的 OF/FI/SPD 及支撑源码（默认 `FSR_ENABLE_FFX_OFFICIAL_SOURCE=ON`） |

已知环境缺口：`external/onnxruntime` 缺失时 CMake 发出 `WARNING`，FSR4 走非 ML 回退路径。依赖与构建现状详见 `src/main/cpp/NATIVE_STATUS.md`。

## 零拷贝（GL ↔ Vulkan 互操作）

**为什么需要**：Minecraft 用 OpenGL 渲染，FSR SDK 跑在 Vulkan 上。普通做法每帧把画面在 GL 与 VK 之间复制 2–3 次（全屏分辨率），带宽开销会抵消上采样收益。零拷贝让 GL 纹理与 Vulkan 图像指向**同一块显存**，只交换句柄与信号量。

实现要点:

- **显存共享**: Vulkan 侧以 `VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT` 分配并导出 Win32 句柄（`src/main/cpp/fsr3_zerocopy_resources.cpp:177,210,260`）；GL 侧用 `glImportMemoryWin32HandleEXT` + `glTextureStorageMem2DEXT` 包装同一块内存为 GL 纹理（`fsr3_zerocopy_resources.cpp:117`）。反向（GL 纹理 → Vulkan）走 `GL_EXT_memory_object`，常量统一定义在 `src/main/java/com/framegeneration/fsr3/interop/GLInteropConstants.java`。
- **同步**: Vulkan timeline semaphore 导出 Win32 句柄，GL 端 `glImportSemaphoreWin32HandleEXT` 并声明 `GL_SEMAPHORE_TYPE_TIMELINE_EXT`（`fsr3_zerocopy_resources.cpp:451-457`）。每帧按 GL → Vulkan → GL 等待/触发，信号值按帧递增（`fsr3_zerocopy_sync.cpp`）；颜色与 reactive/transparency mask 共用 GL→VK 信号，output 与两张 mask 在重写前执行 VK→GL 等待。
- **渲染链位置**: `OptimizedGLVulkanFSR.initializeZeroCopyResources()` 调 `FSR3Native.initializeFSR3ZeroCopy(lowResW, lowResH, displayW, displayH)` 并取回共享 GL 纹理 / VkImage（`OptimizedGLVulkanFSR.java:244-266`）；每帧由 `OptimizedFSRRenderLoop` 判断 `config.isZeroCopyEnabled() && config.isFsr3ZeroCopyInitialized()` 才走零拷贝分支（`OptimizedFSRRenderLoop.java:286-309,386`）。
- **降级**: `OptimizedGLVulkanFSR.checkZeroCopySupport()`（`OptimizedGLVulkanFSR.java:199`）检查 GL / Vulkan 的 external memory、semaphore 扩展，缺失时退回非零拷贝路径（带同步拷贝的降级实现）。配置项 `enableZeroCopy` 默认 `true`。
- **历史**: 2026-03-11 首次提交零拷贝内存导入；2026-11-04 B8b-1 把 4244 行的 `fsr3_zerocopy_impl.cpp` 拆为 7 个 TU（`fsr3_zerocopy_internal.h` 共享内部声明，公开 JNI 不变）。FSR4 在同一 command buffer / timeline 内完成 dispatch 与写回。旧名 `ZeroCopyFSRRenderer`、`ZeroCopyFrameSync` 类已作为死代码删除，与现实现无关。

## 构建与测试

```bash
./gradlew build -PskipNative=true      # 仅 Java，用 resources/native/windows/x64 预编译输入
./gradlew build                        # 完整构建（需 VS2022 + Vulkan SDK 1.4.x + FidelityFX SDK）
./gradlew test -PskipNative=true       # Java 单测（JUnit 5）

cmake -S src/main/cpp -B build -G "Visual Studio 17 2022" -A x64 -DFSR_BUILD_TESTS=ON
cmake --build build --config Release
ctest -C Release --output-on-failure   # C++ 单测（GoogleTest）
```

- 版本来源: `gradle.properties`（`mod_version=1.2.1`）→ JAR 名 / manifest；`mods.toml`、Java `FSR3Constants.MOD_VERSION`、C++ `fsr3_constants.h` 的 `MOD_VERSION` 三处保持 1.2.1 一致。
- Native 运行时打包: 两种模式都把运行时暂存到 `build/native-runtime/`；`generateNativeBuildInfo` 从暂存 DLL 计算 SHA-256 生成 `FSR3NativeBuildInfo`；`processResources` 只打包暂存目录；`requiredShaderResources`（`build.gradle`）校验并生成 `ShaderResourceManifest`。

## 规模与验证现状（2026-12-29 统计）

| 项 | 数值 |
|---|---:|
| Java 主代码 | 177 文件 / 46,935 行 |
| Java 测试 | 43 文件 |
| C++ 主代码（不含 `fidelityfx-official/`、测试） | 396 个 `.cpp/.h` |
| C++ 测试 | `src/main/cpp/tests/` 下 49 个文件 |
| Mixin | 14 个 |

已记录的验证基线:

- Java 测试: 744 用例 / 0 失败 / 0 错误 / 9 跳过（40 个测试类，记录于提交 `2d476ef`）
- C++ 警告门禁: B8a 后全量构建 198 → 0 条，`FSR_WARNINGS_AS_ERRORS` 默认 `ON`，CI 阈值 0
- JNI 绑定: 对 `dist_native/fsr_native.dll` 校验 268/268；预编译资源 DLL 可能滞后（见技术债）
- **已知缺口**: FSR4 与官方 OF/FI 双 blit 的真实驱动视觉链路、GL↔VK 共享纹理的真实驱动集成测试仍缺失（需 mock Vulkan 或真实驱动）

## 关键文件

| 文件 | 作用 |
|---|---|
| `gradle.properties` | 版本矩阵：`mod_version`、`forge_version`、`minecraft_version`、`fidelityfx_sdk_version` |
| `build.gradle` | ForgeGradle 6.0.24；prebuilt/full 模式选择；native 暂存与 SHA-256 生成；shader 清单校验 |
| `src/main/cpp/CMakeLists.txt` | 原生构建、VS/Vulkan SDK 探测、`FSR_BUILD_TESTS`、依赖告警 |
| `src/main/java/com/framegeneration/FSR3Mod.java` | `@Mod` 入口、生命周期、命令与按键注册 |
| `src/main/java/com/framegeneration/fsr3/FSR3Native.java` | JNI 桥与公开 Facade 入口（实现分在同包 `FSR3Native*Facade.java`） |
| `src/main/java/com/framegeneration/fsr3/FSR3GLVulkanInterop.java` | 零拷贝 GL-Vulkan 互操作入口（实现分在 `GLVulkanInterop{Initialization,Textures,Lifecycle}.java`） |
| `src/main/java/com/framegeneration/fsr3/interop/GLInteropConstants.java` | GL_EXT_external_objects 布局/句柄常量唯一出处 |
| `src/main/java/com/framegeneration/render/FSRRenderer.java` | 渲染生命周期/状态（拆出 `FSRRendererEnvironment/Geometry/Pipeline.java`） |
| `src/main/cpp/fsr_jni_shared_globals.h` | FencePool / CommandBufferPool / HistoryBufferPool / UICompositeResources 唯一权威 |
| `src/main/cpp/NATIVE_STATUS.md` | 原生层实际状态（编译内容、排除项、依赖缺失后果、警告门禁） |
| `src/main/resources/mixins.framegeneration.json` | Mixin 主配置（14 client，唯一注册文件） |

## 技术债与待办

1. **分发形态与官方相悖**: upscaler/Vulkan backend 仍静态链接 `src/main/cpp/lib/ffx_*_x64.lib`；官方 FidelityFX SDK 2.0+ 要求预构建签名 DLL，迁移未闭合（本地 `signedbin` 只有 DX12 2.3.0，不能替换 Vulkan 主链 2.2.0 依赖）。
2. **超大单体**: 当前最大 C++ 单体 `fsr3_gl_impl.cpp`（3058 行），最大 Java 单体 `OptimizedGLVulkanFSR.java`（1111 行），后续拆分需独立批次（B9）。
3. **预编译资源 DLL 可能滞后**: `AGENTS.md` 记录 `src/main/resources/native/windows/x64/fsr_native.dll` 落后于源码构建产物（2026-11-04 时资源文件 18,840,064 字节，`dist_native/fsr_native.dll` 18,882,048 字节，SHA-256 不同；`-PskipNative=true` 下 `tools/verify_jni_bindings.ps1` 可能报缺失导出），计划在 B9 刷新并重新校验。该条依据 `AGENTS.md` 技术债 #6，具体缺失符号清单未在新构建上复测。
4. **依赖状态**: `external/onnxruntime` 缺失 → FSR4 走非 ML 回退并产生 CMake `WARNING`；`FSR_ENABLE_FFX_OFFICIAL_SOURCE=OFF` 会显式配置失败（预构建 FI 库缺 `ffxFrameInterpolationPrepare`）。
5. **git 历史断裂**: 2026-11-04 对象库丢失，507 条历史提交仅以无 blob 的 `fast-export.original` 留存于 `.git.broken-orig/`（已 gitignore）；历史中仍带一个 53.4 MB 的该文件，超出 GitHub 建议上限。
6. **文档漂移**: 本目录（overview）与 `NATIVE_STATUS.md`、`AGENTS.md` 为较新描述；`README.md`（仍写 v1.2.0、164 文件、16 mixin）、`memory/MEMORY.md`（仍写 Android）等为过期表述，引用时注意。

## 相关文档

- 开发历史: [`development-history.md`](development-history.md)
- 原生层实际状态: [`../src/main/cpp/NATIVE_STATUS.md`](../../src/main/cpp/NATIVE_STATUS.md)
- 项目协作指南: [`../../AGENTS.md`](../../AGENTS.md)
- 零拷贝同步需求: [`../technical/zerocopy-sync-requirements.md`](../technical/zerocopy-sync-requirements.md)
- 审计/重构历史: [`../audits/INDEX.md`](../audits/INDEX.md)、[`../plans/INDEX.md`](../plans/INDEX.md)、[`../reports/INDEX.md`](../reports/INDEX.md)
