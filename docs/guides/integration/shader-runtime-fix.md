# Shader Blob Runtime Fix - 

## 📋 

### 
FSR3 SDK  Shader Blob，（ MB），。 5 **（stub）**，：

- `ffx_fsr3upscaler_shaderblobs_stub.cpp`
- `ffx_frameinterpolation_shaderblobs_stub.cpp`
- `ffx_opticalflow_shaderblobs_stub.cpp`
- `ffx_fsr2_shaderblobs_stub.cpp`
- `ffx_fsr1_shaderblobs_stub.cpp`

### 
- ❌  GPU ，/
- ❌ 

## ✅ 

### 1.  Shader 
 stub  **runtime **，：

1. ** SPIR-V**（）
   - ：`build/shaders/*.comp.spv`  `dist_native/shaders/*.comp.spv`
2. ****（）
3. ** fallback**（，）

### 2. 
```
fidelityfx-official/src/backends/shared/blob_accessors/
├── ffx_fsr3upscaler_shaderblobs_runtime.cpp (6KB)
├── ffx_frameinterpolation_shaderblobs_runtime.cpp (2.3KB)
├── ffx_opticalflow_shaderblobs_runtime.cpp (2.6KB)
├── ffx_fsr2_shaderblobs_runtime.cpp (2.1KB)
└── ffx_fsr1_shaderblobs_runtime.cpp (2.1KB)
```

### 3.  CMakeLists.txt
 `.stub.cpp` → `.runtime.cpp`（5 ）

## 🛠️ 

###  1： Shader（）
```bash
#  SPIR-V 
mkdir build/shaders
#  .comp.spv 

# 
mkdir dist_native/shaders
```

###  2：（）
，，：

1.  **glslang** 
2.  `compileShaderToSpirv()` 

## 📊 

|  |  |  |
|-----|-------|-------|
|  | ✅  | ✅  |
| Shader  | ❌  | ✅  |
|  | ❌ / | ✅  Shader  |
|  | ❌ 0% Shader | ⚠️  |
|  | ⚠️  | ✅  |

## 🔧 

1. ** Shader**
   ```bash
   #  FSR3 SDK  SPIR-V
   #  glslang  HLSL/GLSL
   ```

2. ** glslang**（）
   ```cmake
   # CMake  glslang
   ```

3. ****
   - Shader （）
   -  SPIR-V 
   - 

## 🔍 

### 
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target FrameGeneration -j$(nproc)
```

### 
```bash
# ，
#  "[FSR3 Runtime] Loaded..." 
```

### 
-  demo，
-  Vulkan 
-  `renderdoc` 

## 📝 

- ⚠️ **Shader ，，**
- ✅ **，**
- ✅ **，**

## 🫐 

！～  
 SPIR-V ！

---
：2026-03-16
： 🫐
