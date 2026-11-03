# 08_FSR_Versions - FSR 版本实现

## 目录文件

| 文件 | 描述 |
|------|------|
| [fsr1-upscale.md](fsr1-upscale.md) | FSR1 上采样器 |
| [fsr2-temporal.md](fsr2-temporal.md) | FSR2 时域上采样 |
| [fsr3-framegen.md](fsr3-framegen.md) | FSR3 帧生成 |
| [fsr4-ml.md](fsr4-ml.md) | FSR4 ML 推理 |

---

## 概述

FSR 版本实现包含 FSR1 (EASU/RCAS)、FSR2 (时域上采样)、FSR3 (帧生成) 和 FSR4 (ML 推理)。

### 版本对比

| 特性 | FSR1 (EASU/RCAS) | FSR2 Temporal | FSR3 FrameGen | FSR4 ML |
|------|-----------------|---------------|---------------|---------|
| **类型** | 空间上采样 | 时域上采样 | 时域帧生成 | AI 超分 |
| **depth-buffer** | 不需要 | 可选 | 需要 | 需要 |
| **motion-vector** | 不需要 | 需要 | 需要 | 需要 |
| **PSNR 目标** | 30-35 dB | 35-40 dB | 40+ dB | 40+ dB |
| **SSIM 目标** | 0.90-0.94 | 0.94-0.98 | 0.98+ | 0.98+ |

---

## 实际 C++ 源文件

| 文件 | 行数 | 状态 | 描述 |
|------|------|------|------|
| `fsr3_frame_generation_manager.cpp` | 24271 | ✅ | FSR3 帧生成管理器 (最大文件) |
| `fsr3_reactive_mask.cpp` | 1804 | 🔶 | 响应掩码生成 |
| `fsr2_vulkan.cpp` | 1871 | ✅ | FSR2 Vulkan 实现 |
| `fsr4_ml_impl.cpp` | 2884 | 🔶 | FSR4 ML 实现 |
| `fsr_all_versions.cpp` | 2628 | ✅ | 全版本统一接口 |
| `fsr2_temporal_upscale.cpp` | 1268 | 🔶 | FSR2 时域上采样 |
| `fsr1_upscale.cpp` | 1258 | 🔶 | FSR1 上采样 |
| `fsr3_temporal_framegen.cpp` | 1136 | 🔶 | FSR3 时域帧生成 |
| `fsr4_onnx_inference.cpp` | 1490 | 📋 | ONNX 推理框架 (框架占位) |

---

## Shader 文件

| 文件 | 用途 |
|------|------|
| `fsr1_easu_compute.glsl` | FSR1 EASU 上采样着色器 |
| `fsr1_rcas_compute.glsl` | FSR1 RCAS 锐化着色器 |

---

## 实现状态提醒

> **注意**: FSR4 ML (`fsr4-ml.md`) 相关文档为框架占位，实际 ONNX 推理尚未完整实现。
> 详细实现状态请查看 [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md)
