# SDK 整合文档

> **历史记录（2026-11-04 标注）**：本文记录一次已结束的目录整合，旧路径和 `consolidate_sdk.ps1` 用法都不是当前构建步骤。当前版本来源与 native 打包链路以 `gradle.properties`、`AGENTS.md` 和 `src/main/cpp/NATIVE_STATUS.md` 为准。

## 概述

本文件记录了项目所有 AMD FidelityFX SDK 的整合清理工作，包括统一目录结构、删除冗余副本和更新构建配置。

## SDK 目录结构

```
amdsdk/fsr-sdk/                 ← 统一 SDK 目录（由 scripts/consolidate_sdk.ps1 生成）
├── sdk_1.x/                    ← 旧版 SDK 头文件（FSR1/2/3 + FrameInterpolation）
│   └── include/FidelityFX/
│       ├── host/               ← CPU 端 API 头文件（ffx_fsr3upscaler.h 等 22 个）
│       │   └── backends/vk/    ← Vulkan 后端头文件（ffx_vk.h）
│       └── gpu/
│           ├── fsr3/           ← FSR3 GPU 着色器头文件（3 个）
│           └── fsr3upscaler/   ← FSR3 Upscaler GPU 头文件（15 个）
├── sdk_2.x/                    ← 新版 SDK 头文件（FSR4 + Redstone）
│   └── include/FidelityFX/
│       ├── ffx_api.h           ← 新统一 API 头文件（4 个）
│       ├── dx12/               ← DX12 后端头文件（2 个）
│       ├── upscalers/          ← 新版升频 API（2 个）
│       └── framegeneration/    ← 新版帧生成 API（2 个）
└── fsr4-gpu/                   ← FSR4 专用 GPU 头文件（用于 SPIR-V 着色器编译）
    └── gpu/
        ├── fsr1/               ← FSR1 GPU 头
        ├── fsr4/               ← FSR4 GPU 头 + HLSLi 着色器（7 个）
        └── spd/                ← SPD GPU 头
```

### 保留的原始 SDK 副本

| 路径 | 版本 | 原因 |
|------|------|------|
| `amdsdk/amdsdk/FidelityFX-SDK-release-FSR3-3.0.4/` | FSR SDK 1.x | 原版 SDK 完整发行包，保留以备参考 |
| `amdsdk/amdsdk/FidelityFX-SDK-2.2.0/` | FSR SDK 2.2.0 | 最新版 SDK 完整发行包，保留以备参考 |
| `amdsdk/amdsdk/FidelityFX-SDK-FSR4-SOURCE-CODE/` | FSR4 源码 | FSR4 着色器源码，保留以备参考 |

### 已删除的冗余副本

| 路径 | 大小 | 删除原因 |
|------|------|----------|
| `amdsdk/FidelityFX-SDK-release-FSR3-3.0.4/` | 28K | 空壳目录，仅有 sdk/src/components/ 无头文件 |
| `amdsdk/amdsdk/FidelityFX-SDK/` | 42M | 与 FSR3-3.0.4 内容重复（嵌套 FidelityFX-SDK-release-FSR3-3.0.4） |
| `external/FidelityFX-SDK-2.1.1/` | 188M | 旧版 SDK，compile_flags.txt 引用路径实际不存在 |

### 项目内嵌 SDK 副本

项目有自己内嵌的精选 SDK 副本，这些不受本次整理影响：

| 路径 | 内容 | 用途 |
|------|------|------|
| `src/main/cpp/fidelityfx-official/include/FidelityFX/` | SDK 1.x 头文件 | 实际 C++ 源码引用的主 SDK |
| `src/main/cpp/include/FidelityFX/` | SDK 2.x API 头 | FSR4 代码引用的新 API |

## 版本对照

| SDK 版本 | 发布日期 | 包含的 FSR 技术 |
|----------|----------|----------------|
| FSR SDK 1.x (FSR3 3.0.4) | 2024 | FSR1, FSR2, FSR3 Upscaler 3.0.4, Frame Interpolation |
| FSR SDK 2.0 | 2025-08 | FSR4.0.2, FSR Redstone |
| FSR SDK 2.1.0 | 2025-12 | FSR4.0.3, Ray Regeneration, ML Frame Gen |
| **FSR SDK 2.2.0** | **2026-03** | **Redstone ML 改进, 光追增强（最新）** |

## 构建配置变更

### CMakeLists.txt（根目录）
```
旧: amdsdk/amdsdk/FidelityFX-SDK-release-FSR3-3.0.4/sdk
新: amdsdk/fsr-sdk/sdk_1.x
```

### compile_flags.txt
```
旧: external/FidelityFX-SDK-2.1.1/sdk/include （已删除）
旧: amdsdk/amdsdk/FidelityFX-SDK-FSR4-SOURCE-CODE/.../gpu
新: amdsdk/fsr-sdk/fsr4-gpu/gpu
```

## 整合脚本

整合工作由 `scripts/consolidate_sdk.ps1` 脚本完成。如需重新生成统一 SDK 目录，可运行：

```powershell
.\scripts\consolidate_sdk.ps1
```

该脚本从 `amdsdk/amdsdk/` 下的各 SDK 副本中复制所需的头文件到 `amdsdk/fsr-sdk/`。
