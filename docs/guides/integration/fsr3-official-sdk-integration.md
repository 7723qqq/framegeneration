# FSR3  SDK 

## 
2026321

## 

 FSR3  SDK ，。

## 

### 1.  SDK 
```
d:\framegeneration\src\main\cpp\fidelityfx-official
```

### 2. 
```
src/backends/dx12/shaders/fsr3upscaler/
```

：
- `ffx_fsr3upscaler_accumulate_pass.hlsl`
- `ffx_fsr3upscaler_autogen_reactive_pass.hlsl`
- `ffx_fsr3upscaler_compute_luminance_pyramid_pass.hlsl`
- `ffx_fsr3upscaler_depth_clip_pass.hlsl`
- `ffx_fsr3upscaler_lock_pass.hlsl`
- `ffx_fsr3upscaler_rcas_pass.hlsl`
- `ffx_fsr3upscaler_reconstruct_previous_depth_pass.hlsl`

### 3. 
```
external\FidelityFX-SDK-2.1.1\Kits\FidelityFX\tools\ffx_sc\bin\FidelityFX_SC.exe
```

## 

###  1：
```batch
BuildFSR3UpscalerShaders.bat projectdir outputdir filename
```

：
- `projectdir`: 
- `outputdir`: 
- `filename`: 

：
```batch
cd d:\framegeneration\src\main\cpp\fidelityfx-official\src\backends\dx12
BuildFSR3UpscalerShaders.bat "." "build/shaders" "fsr3upscaler"
```

###  2： Python 
```python
python scripts/compile_shaders.py --backend dx12 --output build/shaders
```

。

## 

###  FSR3 
1. ****
   - （Reprojection）
   - （Luminance Pyramid）
   - （Auto-generate Reactivity）

2. ****
   - RCAS（）

3. ****
   - Wave32 / Wave64（）
   - 16bit（）
   - Lanczos （）

4. **HDR **
   - 

## 

### 
- ✅ ， AMD 
- ✅ 
- ✅ 
- ✅ 

### 
- ✅ 
- ✅ 
- ✅ Lanczos 

### 
- ✅  Vulkan 1.2+
- ✅  DirectX 12
- ✅  HDR 

## 

### （）
- ❌ 
- ❌ 
- ❌ 
- ❌  RCAS 
- ❌ 

### （）
- ✅  FSR3 
- ✅ 
- ✅ 
- ✅ RCAS 
- ✅ 
- ✅ Lanczos 

## 

### 1. 
```batch
cd d:\framegeneration\src\main\cpp\fidelityfx-official\src\backends\dx12
BuildFSR3UpscalerShaders.bat "." "build/shaders" "fsr3upscaler"
```

### 2.  JNI 
 `nativeRunFSR` JNI  FSR3 API 。

### 3. 
- 
- 
- 
- 

## 

### FSR3 
```
external\FidelityFX-SDK-2.1.1\docs\getting-started\sdk-structure.md
```

### FSR3 
```
external\FidelityFX-SDK-2.1.1\docs\techniques\super-resolution.md
```

## 

 FidelityFX SDK ：
- Copyright (c) 2023 Advanced Micro Devices, Inc.
- All rights reserved.

，（`.clinerules/fsr3-mod-rules.md` P0-02）。

## 
2026321 12:45

## 
Cline（AI Assistant）