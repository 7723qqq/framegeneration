# FrameGeneration Mod

Minecraft 1.20.1 / Forge 47.4.16 模组，把 AMD FidelityFX Super Resolution（FSR 1/2/3/4）超分与帧生成功能接入 Minecraft 渲染管线。MIT 协议，当前版本 `1.2.0`。

## 架构

```
Java 层 (src/main/java/com/framegeneration/, ~164 文件)
  Mixin 注入 (mixin/, 16 个) → FSR 管理器 (fsr/, fsr3/) → JNI 桥 (fsr3/FSR3Native.java)
                              ↕ JNI
C++ 原生层 (src/main/cpp/, ~220 文件)
  JNI 模块 (fsr_jni_*.cpp, 35 个) + Vulkan 后端 (vulkan_*.cpp)
  + FSR3 核心 (fsr3_*.cpp) + GL 互操作 (gl_*.cpp) + FidelityFX SDK (fidelityfx-official/)
```

- Java 规范：`camelCase` 方法、`PascalCase` 类；`fsr3` 包用 `FSR3Logger`，其他包用 Log4j2。
- C++ 规范：`snake_case` 函数，全局 `g_` 前缀，成员 `m_` 前缀；Vulkan 调用必查 `VkResult`。
- 可调常量集中在 `config/FSR3Constants.java`，用户设置走 Forge config（`config/FSR3Config.java`）。
- 详细项目指南见 [AGENTS.md](./AGENTS.md)，构建与开发约定见 [CLAUDE.md](./CLAUDE.md)。

## 构建

前置：Visual Studio 2022、Vulkan SDK 1.4.341+、Java 17、CMake 3.15+。

```bash
# 只构建 Java（跳过原生 DLL）
./gradlew build -PskipNative=true

# 完整构建（含 fsr_native.dll）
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

质量预设：F1 性能（50%）/ F2 均衡（59%）/ F3 质量（67%）/ F4 超级质量（77%），F7 对比模式（FSR vs 原生）。

```java
import com.framegeneration.fsr3.FSR3Native;

FSR3Native.nativeVulkanInitialize(device, physicalDevice);
long context = FSR3Native.nativeSdkUpscalerCreate(
    renderWidth, renderHeight, displayWidth, displayHeight,
    false,  // depthInverted
    true);  // hdrEnabled
FSR3Native.nativeSdkUpscalerDispatch(context,
    colorImage, depthImage, motionImage, reactiveImage, outputImage,
    jitterX, jitterY, sharpness, deltaTimeMs,
    cameraNear, cameraFar, cameraFovY, reset);
```

## 目录

| 路径 | 说明 |
|------|------|
| `src/main/java/` | Java 层：Mixin、FSR 管理器、JNI 桥、配置、命令、HUD |
| `src/main/cpp/` | C++ 层：JNI 模块、Vulkan 后端、FSR 核心、GL 互操作 |
| `src/main/resources/` | `mods.toml`、Mixin 配置、着色器（`assets/framegeneration/shaders/`） |
| `src/test/` | Java 测试；C++ 测试在 `src/main/cpp/tests/` |
| `tools/` | 构建辅助与检查脚本（`*.py` / `*.ps1`） |
| `docs/` | 指南与审计文档；`FRAMEWORK_LIBRARY/` 为模块详解 |
| `config/` | Checkstyle / SpotBugs 规则 |

版本唯一来源：`gradle.properties`（`mod_version`）→ JAR 名与 manifest；`mods.toml`、`FSR3Constants.MOD_VERSION`、C++ `FRAMEGENERATION_MOD_VERSION` 与之保持一致。
