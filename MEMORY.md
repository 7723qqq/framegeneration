# MEMORY.md - Long-Term Memory

## Project: FrameGeneration — Windows-only Minecraft Forge Mod

### Goal
把 AMD FidelityFX Super Resolution（FSR 1/2/3/4）上采样与帧生成接入 Minecraft 1.20.1（Forge）客户端 OpenGL 渲染管线的模组（v1.2.1，MIT）。
总览见 `docs/overview/project-overview.md`，开发历史见 `docs/overview/development-history.md`。

### Key Decisions
1. Windows-only 发布目标；部分核心 C++ 模块在 2026-05 曾做过 Linux 编译兼容
2. MSVC (Visual Studio 2022) 作为唯一的发布用 C++ 编译器
3. Minecraft 侧保持 OpenGL，FSR 上采样/帧生成运行在 Vulkan（FidelityFX SDK 2.2.0）
4. Zero-copy GL↔Vulkan 互操作：Win32 外部内存句柄共享纹理 + 共享 timeline semaphore 同步
5. JNI 桥连接 Java（Forge 模组）与 C++ 原生库 `fsr_native.dll`
6. SDK 版本只由 `gradle.properties` 的 `fidelityfx_sdk_version` 定义

### Completed Work
- FSR1/FSR2/FSR3/FSR4 实现与降级链（FSR4 → FSR3 → FSR2 → FSR1 → disabled）
- 构建产物：`fsr_native.dll`（主 JNI 库）、`framegen_interceptor.dll`（独立 DLSS 伪装 DLL）、`fsr_shared`、`ffx_official`
- 14 个 Mixin 钩子接入 Minecraft 渲染管线（单一注册文件 `mixins.framegeneration.json`）
- Zero-copy 链路（`fsr3_zerocopy_*.cpp` 7 个 TU）与 FSR4 共享 command buffer/timeline
- B1–B8b-2 加固批次：2026-11-04 工作区完成，2026-12-29 提交 `abb291e` 并推送 GitHub

### Architecture
```
Java Layer (Mixin + Forge, 177 files)
    |
    v
JNI Bridge (FSR3Native.java + 12 facade helpers)
    |
    v
C++ Native (fsr_jni_*.cpp, Vulkan backend, fsr3_zerocopy_*, FidelityFX SDK)
    |
    v
GPU Compute Shaders (SPIR-V under resources/shaders/spirv/)
```

### Constraints
- Build on Windows (MSVC 2022, CMake 3.20+, Vulkan SDK 1.4.x, Java 17 Temurin)
- C++20 required
- Minecraft Forge 47.4.16 / Minecraft 1.20.1
