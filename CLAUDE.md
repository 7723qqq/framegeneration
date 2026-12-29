# CLAUDE.md

给 AI 编码助手（Claude/Agent）的仓库速查。完整规范见 [`AGENTS.md`](./AGENTS.md)；细则见 `.clinerules/`（code-editing-guidelines / code-writing-guidelines / fsr3-dev-guidelines / fsr3-development-rules / fsr3-mod-rules）。

## 项目身份

**Minecraft Forge 1.20.1 mod**（id=`framegeneration`），把 AMD FSR 1/2/3/4 上采样 + 帧生成接入 Minecraft 渲染管线。**Windows-only**：MSVC 17 2022 + Vulkan 1.4.x + OpenGL 4.5 互操作；JDK 17 / Forge 47.4.16 / C++20 / CMake。当前版本 **1.2.1**。

## 常用命令（PowerShell）

```powershell
.\gradlew.bat build -PskipNative=true   # Java 仅（跳过 native）
.\gradlew.bat build                     # 完整构建
.\gradlew.bat test -PskipNative=true    # Java 单测（JUnit 5）
.\build_native.ps1                      # 仅 C++ native（自动注入 vcvarsall + WindowsSdkVersion）
.\build_full.ps1                        # 全套：Java + C++ + clang-format + clang-tidy + SpotBugs
```

Native 手动等价：

```powershell
cmake -S src/main/cpp -B build_native -G "Visual Studio 17 2022" -A x64
cmake --build build_native --config Release
# C++ 单测：加 -DFSR_BUILD_TESTS=ON，再 ctest -C Release --output-on-failure
```

**注意**：`checkstyleMain` 未声明（勿调用）；Error Prone 已 `enabled=false`（Guava 冲突）。

## 环境变量

| 变量                  | 必需 | 说明                                     |
| ------------------- | -- | -------------------------------------- |
| `JAVA_HOME`         | ✓  | 脚本自动检测（Temurin/Microsoft/AdoptOpenJDK） |
| `VULKAN_SDK`        | ✓  | 未设则 CMake `FATAL_ERROR`                |
| `WindowsSdkVersion` | ✓  | 脚本从 `Windows Kits\10\Include\*` 取最新    |

## 强制规则（P0 速查）

1. **零占位符**：禁 TODO/FIXME/XXX/HACK、空函数、stub、模拟实现
2. **完整错误处理**：Vulkan 查 `VkResult`、GL 查 `glGetError()`、JNI 查 exception；失败输出 错误码+函数+文件+行号
3. **RAII 资源顺序**：Vulkan 销毁与创建相反（ImageView/Framebuffer → Image/Buffer → Memory → Device → Instance）
4. **线程安全**：`std::mutex`/`lock_guard` + `std::call_once`；Java 用 `Atomic*`/`volatile`，禁裸 `int` 跨线程
5. **降解链**：FSR4 → FSR3 → FSR2 → FSR1 → disabled（必须保留）
6. **Git**：`<type>(<scope>): <subject>` 提交规范

## 禁区（写代码前必看）

* **`fsr_jni_impl.cpp`** **不加新 JNI**（现为纯协调文件；新 JNI 进对应主题 `fsr_jni_*.cpp`）

* **不动** **`fsr_jni_shared_globals.h`** 中的 FencePool/CommandBufferPool/HistoryBufferPool/UICompositeResources 权威定义

* **不改** **`archived_cpp/`**（历史归档）

* **不启用** **`fsr_jni_missing_impl.cpp`**（设计上不加入 CMake）

* **不用** **`VK_EXTERNAL_MEMORY_HANDLE_TYPE_WIN32_BIT`**（正确名 `_OPAQUE_WIN32_BIT`）

* **GL 核心函数直调** **`<GL/gl.h>`**；扩展函数才走 `FSR3OpenGL::GLExtensions::` 前缀

* **`WIN32_LEAN_AND_MEAN`** **必须先于** **`<uxtheme.h>`/`<commctrl.h>`**（复制 `fsr_jni_frame_sync.cpp` 的 header 包含模式）

* **`upscaler.h`** **不直接持有** **`std::unique_ptr<FSR3Context>`** **成员**（pimpl：声明在 .h、定义在 .cpp）

## 关键路径

| 路径                                                                | 说明                                          |
| ----------------------------------------------------------------- | ------------------------------------------- |
| `src/main/java/com/framegeneration/FSR3Mod.java`                  | @Mod 入口                                     |
| `src/main/java/com/framegeneration/fsr3/FSR3Native.java`          | JNI 桥（1091 行，含内部 Facade；**不要新加 JNI 方法到这里**） |
| `src/main/java/com/framegeneration/fsr3/FSR3GLVulkanInterop.java` | GL-Vulkan 零拷贝互操作（952 行）                     |
| `src/main/java/com/framegeneration/mixin/`                        | 16 个 Mixin（全 `@Inject`）                     |
| `src/main/cpp/fsr_jni_impl.cpp`                                   | JNI 协调（无 JNI 函数）                            |
| `src/main/cpp/fsr_jni_shared_globals.h`                           | 同步原语池唯一权威                                   |
| `src/main/cpp/CMakeLists.txt`                                     | 原生构建                                        |
| `gradle.properties`                                               | `fidelityfx_sdk_version` 是 Java/C++/清单的唯一 SDK 版本来源 |

## 已知技术债（摘要，详见 AGENTS.md）

1. 版本号三处分裂（Java 1.2.1 / C++ 1.2.0 / JNI "3.0.4"），需构建期统一注入
2. FidelityFX SDK 2.0+ 官方要求预构建签名 DLL，项目仍静态链接本地编译 FFX 静态库
3. `fsr3_zerocopy_impl.cpp` ≈3500 行，最大单体待拆分
4. 死代码：`zerocopy_degradation_manager.*`（`SmartDegradationManager` 无调用点）、CMake 禁用的 `fsr3_real/complete_implementation.*`
5. 仓库卫生：`参考mod/` 第三方源码被 git 跟踪；`renderdoc0.dll` 大二进制未跟踪
6. `ShaderResourceExtractor` 硬编码 39 个 shader 名，需与 C++ `LoadSPIRVFile` 人工同步

## 异常惯例 / 背景

* 一个 `FSR3Native` 文件承载 200+ native 方法 + 12 个 Facade — 历史包袱，新 JNI 应走 `fsr_jni_*.cpp` 主题模块

* 上方架构细节、测试清单、CI 说明、AMD 规范对齐表见 [`AGENTS.md`](./AGENTS.md)

