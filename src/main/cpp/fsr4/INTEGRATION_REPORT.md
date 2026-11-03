# FSR SDK 2.2 Integration Report

## Version Information

| Component | Version | Source |
|-----------|---------|--------|
| FidelityFX SDK | 2.2.0 | AMD GPUOpen |
| FSR 4.1 Upscaler | 4.1.0 | AMD FidelityFX SDK 2.2 |
| FSR 4.0 ML-FG | 4.0.0 | AMD FidelityFX SDK 2.2 |
| FSR 3.1 FG | 3.1.0 | AMD FidelityFX SDK 2.2 |
| OptiScaler | 0.9.0 | Community |
| XeSS SDK | 3.0.0 | Intel |

## Integrated Components

### FSR4 Source Code
- Location: `src/main/cpp/official/components/fsr4/`
- Includes:
  - FSR4 main header and implementation
  - FSR4 Provider for FFX API
  - DX12 backend with ML2Code runtime
  - Shader selector and permutations

### ML2Code Runtime
- Location: `src/main/cpp/official/components/fsr4/dx12/ml2code_runtime/`
- Supported data types:
  - float16_NHWC (25+ operators)
  - float32 (20+ operators)
  - float32_NHWC (6 operators)
  - float8_NHWC (6 operators) - RDNA4 native
  - int8_NHWC (15+ operators) - Community fallback
  - uint8_NHWC (4 operators)

### FSR4 Models
- Location: `src/main/cpp/official/components/fsr4/internal/shaders/`
- INT8 Models (for non-RDNA4 GPUs):
  - fsr4_model_v07_i8_native
  - fsr4_model_v07_i8_quality
  - fsr4_model_v07_i8_balanced
  - fsr4_model_v07_i8_performance
  - fsr4_model_v07_i8_ultraperf
  - fsr4_model_v07_i8_drs
- FP8 Models (for RDNA4 GPUs):
  - fsr4_model_v07_fp8_no_scale_native
  - fsr4_model_v07_fp8_no_scale_quality
  - fsr4_model_v07_fp8_no_scale_balanced
  - fsr4_model_v07_fp8_no_scale_performance
  - fsr4_model_v07_fp8_no_scale_ultraperf
  - fsr4_model_v07_fp8_no_scale_drs

### Signed Binaries
- Location: `src/main/resources/native/windows/x64/`
- Files:
  - amd_fidelityfx_upscaler_dx12.dll
  - amd_fidelityfx_loader_dx12.dll
  - amd_fidelityfx_framegeneration_dx12.dll

### Import Libraries
- Location: `src/main/cpp/official/lib/windows/x64/`
- Files:
  - amd_fidelityfx_upscaler_dx12.lib
  - amd_fidelityfx_loader_dx12.lib
  - amd_fidelityfx_framegeneration_dx12.lib

### OptiScaler Driver Interface
- Location: `src/main/cpp/fsr4/driver/`
- Files:
  - fsr4_driver_interface.h/cpp
  - fsr4_model_selection.h/cpp

### Project Wrapper
- Java: `src/main/java/com/framegeneration/fsr4/FSR4Context.java`
- JNI: `src/main/cpp/fsr4/fsr4_jni.cpp`
- C++: `src/main/cpp/fsr4/fsr4_context.h/cpp`

## Hardware Support Tiers

| Tier | GPU | Format | Model Source |
|------|-----|--------|--------------|
| 1 | RX 9000 Series | FP8 | Driver-embedded |
| 2 | RX 6000/7000 Series | INT8 | SDK embedded |
| 3 | NVIDIA RTX 20+ | INT8 | SDK embedded |
| 4 | Other Vulkan 1.2+ | FSR 3.1 | Compute Shader |

## Update URLs

| Resource | URL |
|----------|-----|
| FidelityFX SDK | https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases |
| OptiScaler | https://github.com/optiscaler/OptiScaler/releases/tag/v0.9 |
| OptiScaler Wiki | https://github.com/optiscaler/OptiScaler/wiki |

## Integration Date
- Date: 2026-04-03
- SDK Version: FidelityFX SDK 2.2.0
- OptiScaler Version: 0.9.0
