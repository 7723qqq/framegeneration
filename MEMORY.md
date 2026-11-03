# MEMORY.md - Long-Term Memory

## Project: FrameGeneration — Windows-only Minecraft Forge Mod

### Goal
AMD FSR3/FSR4 frame generation mod for Minecraft 1.20.1 (Forge). Windows-only project using MSVC + Vulkan compute.

### Key Decisions
1. Windows-only platform — no Linux/macOS build targets
2. MSVC (Visual Studio 2022) as the sole C++ compiler
3. Vulkan compute pipeline for GPU-based frame interpolation
4. Zero-copy GL-Vulkan interop via VK_KHR_external_memory
5. JNI bridge between Java (Minecraft mod) and C++ (native DLL)

### Completed Work
- FSR1/FSR2/FSR3/FSR4 implementations all functional
- fsr3_vulkanmod.dll + fsr_native.dll build with MSVC
- 14 Mixin classes hook Minecraft rendering pipeline
- FSR4 AI module with neural radiance cache and ray denoiser
- Error recovery and fallback chain (FSR4 -> FSR3 -> FSR2 -> FSR1 -> disabled)

### Architecture
```
Java Layer (Mixin + Forge)
    |
    v
JNI Bridge (FSR3Native.java -> fsr3_jni_bridge.cpp)
    |
    v
C++ Native (Vulkan + FidelityFX SDK)
    |
    v
GPU Compute Shaders
```

### Constraints
- Build on Windows (MSVC 2022, CMake, Vulkan SDK)
- C++20 required
- Minecraft Forge 47.4.16
- Java 17