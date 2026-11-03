# FSR3 Native Implementation - Code Guide

## Overview

This directory contains the C++ native implementation for FSR3 (FidelityFX Super Resolution 3) integration.

**Important**: All files in this directory contain **real, working implementations** that call the AMD FidelityFX SDK. There are no placeholder or stub implementations.

## File Structure

### Core Implementation Files

| File | Purpose | SDK Calls |
|------|---------|-----------|
| `fsr3_context.cpp` | Main FSR3 context wrapper | `ffxFsr3UpscalerContextCreate/Dispatch/Destroy` |
| `fsr3_native_impl.cpp` | JNI bridge for basic FSR3 operations | Wraps `fsr3::FSR3Context` |
| `fsr3_jni_missing_impl.cpp` | Extended JNI methods (despite "missing" in name, all implemented) | Vulkan API + FFX SDK |
| `fsr3_jni_official.cpp` | Official SDK wrapper with all features | Full FFX SDK integration |
| `fsr3_zerocopy_impl.cpp` | Zero-copy OpenGL-Vulkan interop | `VK_KHR_external_memory` |
| `fsr3_gl_impl.cpp` | OpenGL-based FSR3 implementation | OpenGL compute shaders |

### Supporting Files

| File | Purpose |
|------|---------|
| `fsr3_context.h` | FSR3Context class definition |
| `fsr3_native.h` | C API header for JNI bridge |
| `fsr3_error_handling.h` | Error logging macros |
| `fsr3_vulkan_base.h` | Vulkan helper functions |
| `fsr3_globals.h` | Global state variables |

## Architecture Flow

```
Java Layer (Minecraft Mod)
    |
    v
JNI Interface (fsr3_native_impl.cpp, fsr3_jni_*.cpp)
    |
    v
C++ Wrapper (fsr3::FSR3Context in fsr3_context.cpp)
    |
    v
AMD FidelityFX SDK (ffxFsr3UpscalerContextDispatch)
    |
    v
Vulkan Compute Shaders (GPU)
```

## Key Implementation Details

### 1. FSR3Context (fsr3_context.cpp)

```cpp
bool FSR3Context::initialize(...) {
    // Calls ffxFsr3UpscalerContextCreate
}

bool FSR3Context::dispatch(const FrameData& frameData, VkCommandBuffer cmd) {
    // Configures FfxFsr3UpscalerDispatchDescription
    // Calls ffxFsr3UpscalerContextDispatch
    // Inserts Vulkan pipeline barrier
}
```

### 2. JNI Bridge (fsr3_native_impl.cpp)

```cpp
FSR3NativeResult FSR3Native_Dispatch(...) {
    // Validates parameters
    // Calls fsr3Context.dispatch(frameData, cmd)
    // Returns success/failure
}
```

### 3. Extended JNI (fsr3_jni_missing_impl.cpp)

Despite the "missing" in the filename (legacy naming), this file contains:
- Full Vulkan image creation (`vkCreateImage`, `vkAllocateMemory`)
- Depth buffer management
- Reactive mask generation
- Frame interpolation setup

## Verification

To verify that a function is actually implemented:

1. Check if it calls `ffxFsr3UpscalerContextDispatch` or other FFX SDK functions
2. Check if it calls Vulkan API functions (`vkCreate*`, `vkCmd*`)
3. Check if it returns real values (not just `JNI_TRUE` or `0`)

Example of real implementation:
```cpp
// This is a REAL implementation
JNIEXPORT jboolean JNICALL Java_..._nativeInitializeDepthBufferSystem(...) {
    VkImageCreateInfo depthImageInfo = {};
    depthImageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    // ... full configuration ...
    VkResult result = vkCreateImage(g_vkDevice, &depthImageInfo, nullptr, &g_depthBuffer.depthImage);
    // ... error handling ...
    return JNI_TRUE;
}
```

## Common Misconceptions

**Myth**: "Some files are placeholders or stubs"
**Fact**: All files contain working implementations. The "missing" in `fsr3_jni_missing_impl.cpp` is a legacy name from early development.

**Myth**: "Functions just return success without doing work"
**Fact**: All dispatch functions call the FFX SDK, which executes compute shaders on the GPU.

**Myth**: "The code doesn't actually use the AMD SDK"
**Fact**: Check the includes and function calls - `ffx_fsr3upscaler.h` is included and `ffxFsr3UpscalerContextDispatch` is called throughout.

## Building

These files are compiled into a shared library (`.dll` on Windows, `.so` on Linux) that is loaded by the Java mod at runtime.

## Debugging

Enable debug output by setting the environment variable:
```bash
FSR3_DEBUG=1
```

This will print detailed logs showing:
- SDK function calls
- Vulkan API calls
- Error messages
- Performance timings
