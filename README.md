# FrameGeneration Mod

Minecraft 1.20.1 / Forge 47.4.16 客户端模组，把 AMD FidelityFX Super Resolution（FSR 1/2/3/4）超分与帧生成功能接入 Minecraft 渲染管线。MIT 协议，当前版本 `1.2.1`。

## 架构

```
Java 层 (src/main/java/com/framegeneration/, 177 文件 / 46,935 行)
  Mixin 注入 (mixin/, 14 个) → FSR 管理器 (fsr3/, render/) → JNI 桥 (fsr3/FSR3Native.java + 12 个 Facade)
                              ↕ JNI
C++ 原生层 (src/main/cpp/, 396 个 .cpp/.h，不含 fidelityfx-official/ 与测试)
  JNI 模块 (fsr_jni_*.cpp 36 个 + 5 个头文件) + Vulkan 后端
  + Zero-copy GL 互操作 (fsr3_zerocopy_*.cpp 共 7 个 TU) + FSR3/FSR4 核心
  + FidelityFX SDK (fidelityfx-official/ 源码 + lib/ffx_*_x64.lib 预编译库)
```

- Java 规范：`camelCase` 方法、`PascalCase` 类；`fsr3` 包用 `FSR3Logger`（SLF4J 封装），其他包用 Log4j2 `LogManager.getLogger()`。
- C++ 规范：`snake_case` 函数，全局 `g_` 前缀，成员 `m_` 前缀；Vulkan 调用必查 `VkResult`。
- 可调常量集中在 `config/FSR3Constants.java`，用户设置走 Forge config（`config/FSR3Config.java`）。
- 项目总览：[docs/overview/project-overview.md](docs/overview/project-overview.md)；开发历史：[docs/overview/development-history.md](docs/overview/development-history.md)。
- 详细项目指南见 [AGENTS.md](./AGENTS.md)，构建与开发约定见 [CLAUDE.md](./CLAUDE.md)，原生层实际状态见 [src/main/cpp/NATIVE_STATUS.md](src/main/cpp/NATIVE_STATUS.md)。

## 构建

前置：Visual Studio 2022、Vulkan SDK 1.4.x、Java 17、CMake 3.20+。

```bash
# 只构建 Java（跳过原生 DLL，使用 src/main/resources/native/windows/x64/ 预编译输入）
./gradlew build -PskipNative=true

# 完整构建（CMake 构建 fsr_native.dll，需 VS2022 + Vulkan SDK + FidelityFX SDK）
./gradlew build

# 仅原生库（产物在 src/main/cpp/dist_native/）
cmake -S src/main/cpp -B build_native -G "Visual Studio 17 2022" -A x64
cmake --build build_native --config Release

# 测试
./gradlew test -PskipNative=true                                   # Java（JUnit 5）
cmake -S src/main/cpp -B build -G "Visual Studio 17 2022" -A x64 -DFSR_BUILD_TESTS=ON
cmake --build build --config Release
ctest -C Release --output-on-failure                               # C++（GoogleTest）
```

Windows 快捷脚本：`build_full.ps1`（完整）、`build_native.ps1`（仅原生）、`DEPLOY_TO_MINECRAFT.ps1`（部署到游戏目录）、`update_mod.bat`（更新 mods 文件夹内 JAR）。

## 使用

按键：`F1` 性能（50%）/ `F2` 均衡（59%）/ `F3` 质量（67%）/ `F4` 超级质量（77%）/ `F5` 性能 HUD / `F6` 开关 FSR / `F7` 对比模式（FSR vs 原生）。配置项见 `config/FSR3Config.java`（`fsrVersion`、`fsr3RenderScale`、`enableZeroCopy`、`enableFSR3FrameGeneration` 等）。

底层 JNI 调用形态（零拷贝路径）：

```java
import com.framegeneration.fsr3.FSR3Native;

// [instance, physicalDevice, device, graphicsQueue]
long[] handles = FSR3Native.initializeVulkanBackend();
// 建立 GL↔Vulkan 共享纹理与 timeline semaphore
boolean zeroCopy = FSR3Native.initializeFSR3ZeroCopy(renderWidth, renderHeight, displayWidth, displayHeight);
long context = FSR3Native.createFSR3Context(
    handles[0], handles[1], handles[2],
    renderWidth, renderHeight, displayWidth, displayHeight,
    false);  // frameGenEnabled
boolean dispatched = FSR3Native.dispatchFSR3(
    context, colorTexture, depthTexture, motionVectorTexture, outputTexture);
FSR3Native.resetHistory();
FSR3Native.destroyFSR3Context(context);
```

## 目录

| 路径 | 说明 |
|------|------|
| `src/main/java/` | Java 层：Mixin、FSR 管理器、JNI 桥、配置、命令、HUD |
| `src/main/cpp/` | C++ 层：JNI 模块、Vulkan 后端、FSR 核心、GL 互操作 |
| `src/main/resources/` | `mods.toml`、Mixin 配置、着色器（`shaders/` 与 `shaders/spirv/`）、预编译运行时 DLL（`native/windows/x64/`） |
| `src/test/` | Java 测试；C++ 测试在 `src/main/cpp/tests/` |
| `tools/` | 构建辅助与检查脚本（`*.py` / `*.ps1`） |
| `docs/` | 项目总览、开发历史、指南与审计文档（根目录 `FRAMEWORK_LIBRARY/` 为模块详解） |
| `config/` | Checkstyle / SpotBugs 规则 |

版本来源：`gradle.properties`（`mod_version=1.2.1`）→ JAR 名与 manifest；`mods.toml`、Java `FSR3Constants.MOD_VERSION`、C++ `fsr3_constants.h` 的 `MOD_VERSION` 三处保持 1.2.1 一致。SDK 版本由 `gradle.properties` 的 `fidelityfx_sdk_version=2.2.0` 唯一定义。
