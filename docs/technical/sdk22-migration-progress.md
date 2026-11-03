# SDK 2.2.0 Migration Progress Report

> Generated: 2026-06-05 01:23
> Build: `build_sdk22_test` — 0 errors, all targets link

---

## SDK Directory Structure

```
amdsdk/fsr-sdk/
├── sdk_1.x/      ← 187 files (SDK 1.x host + GPU headers)
├── sdk_2.x/      ← 28 files (SDK 2.2.0 API headers + sources)
│   ├── api/
│   │   ├── include/       # Public API headers (ffx_api.h, ffx_api_types.h, dx12/)
│   │   └── internal/      # Internal headers + sources (ffx_api.cpp, ffx_interface.h, etc.)
│   └── upscalers/
│       └── include/       # ffx_upscale.h
├── fsr4-gpu/      ← 9 files (FSR4 GPU shader headers)
```

**Note**: SDK 2.2.0 only includes the Upscaling module (`ffx_upscale.h`).
Frame Generation (`ffx_framegeneration.h`) and Optical Flow (`ffx_opticalflow.h`)
are NOT included in this SDK copy.

---

## Dual-Domain Build Architecture

Three CMake targets, two SDK domains:

```
SDK 1.x Domain                    SDK 2.2.0 Domain
(fsr_shared + fsr_native)          (ffx_sdk22 static lib)
─────────────────────              ─────────────────────
COMPILE WITH:                      COMPILE WITH:
- fidelityfx-official headers      - amdsdk/fsr-sdk/sdk_2.x/api/include
- lib/ffx_backend_vk_x64.lib       - amdsdk/fsr-sdk/sdk_2.x/api/internal
                                    - amdsdk/fsr-sdk/sdk_2.x/upscalers/include

                                     COMPILE DEFS: FFX_STATIC_LIB, FFX_UPSCALER, NOMINMAX

LINKED INTO: fsr3_vulkanmod.dll   LINKED INTO: fsr3_vulkanmod.dll
```

---

## SDK 2.2.0 Domain — 11 Files (All Compiling ✓)

### 1. SDK 2.2.0 API Surface (5 files, from `sdk_2.x/api/internal/`)
```
ffx_api.cpp              — Core API (ffxCreateContext, ffxDispatch, ffxDestroyContext)
ffx_assert.cpp           — Assertion handling
ffx_message.cpp          — Message/callback system
ffx_object_management.cpp — Object lifecycle management
ffx_query_fallback.cpp   — Query fallback implementation
```

### 2. Custom Vulkan Provider (1 file)
```
fsr_backend_vk_register.cpp  — GetProvider/GetProviderVersions/GetDevice
                               Registration API: fsrInitVulkanBackend()
```
- Implements `ffxProvider` subclass for Vulkan
- Handles context create/destroy lifecycle
- Registered via `ffxCreateContext()` → `GetProvider()` callback

### 3. Migrated Project Files (5 files)

| File | Lines | Original API | New API |
|------|-------|-------------|---------|
| `fsr3_context.cpp` | 193 | `ffxGetInterfaceVK`, `ffxFsr3UpscalerContextCreate/Dispatch` | `ffxCreateContext`, `ffxDispatch` |
| `fsr3_official_backend.cpp` | ~610 | `ffxGetInterfaceVK`, `ffxFsr3UpscalerContextCreate/Dispatch/Destroy` | `ffxCreateContext`, `ffxDispatch`, `ffxDestroyContext` |
| `fsr3_sdk_impl.cpp` | 298 | `ffxGetInterfaceVK`, `ffxFsr3ContextCreate/Dispatch` | `ffxCreateContext`, `ffxDispatch` (JNI bridge) |
| `fsr3_sdk_integration.cpp` | 229 | `ffxGetInterfaceVK`, `ffxFsr3ContextCreate/Dispatch/Destroy` | `ffxCreateContext`, `ffxDispatch`, `ffxDestroyContext` (extern C API) |
| `vulkan_shared_image.cpp` | ~1080 | `ffxGetInterfaceVK`, `ffxFsr3ContextCreate/Destroy/DispatchUpscale` | `ffxCreateContext`, `ffxDestroyContext`, `ffxDispatch` |

### 4. Vulkan Helper Library (1 file)
```
fsr3_vulkan_helpers_sdk22.h/cpp  — Deprecated/not used by new code
                                   (was early prototype, kept for reference)
```

---

## SDK 1.x Domain — Remaining Files (~96 Files)

### Need Frame Generation / Optical Flow API (CANNOT migrate — SDK 2.2.0 lacks headers)

| File | Lines | Frame Gen Calls | Reason |
|------|-------|-----------------|--------|
| `fsr3_official_framegen.cpp` | 611 | `ffxOpticalflowContext*`, `ffxFrameInterpolationContext*` | Missing SDK 2.2.0 optional flow + frame interpolation |
| `fsr3_core_manager.cpp` | 681 | `ffxFsr3DispatchFrameGeneration` | Missing SDK 2.2.0 frame generation |
| `render_backends.cpp` | 1571 | `ffxFsr3DispatchFrameGeneration` | Mixed upscale + frame gen |
| `fsr3_temporal_framegen.cpp` | 1131 | `ffxFsr3DispatchFrameGeneration` (×9) | Primarily frame generation |

### Deeply Coupled with OpenGL Backend (need manual refactoring)

| File | Lines | Dependency Chain |
|------|-------|-----------------|
| `fsr3_zerocopy_impl.cpp` | 3711 | → `fsr3_zerocopy_impl.h` (9× `FfxResource`) → `ffx_opengl_backend.h` (SDK 1.x types) |
| `fsr3_gl_impl.cpp` | 3041 | OpenGL FSR implementation |
| `ffx_opengl_backend.h` | ~200 | Full OpenGL ↔ FFX bridge structs |

### Not Applicable to SDK 2.2.0

| File | Lines | Reason |
|------|-------|--------|
| `fsr1_sdk_impl.cpp` | 283 | FSR1 not present in SDK 2.2.0 |

---

## Key Migration Patterns

### Pattern 1: Replace SDK 1.x Backend Init
```cpp
// OLD (SDK 1.x)
VkDeviceContext vkDeviceContext = {};
vkDeviceContext.vkDevice = device;
vkDeviceContext.vkPhysicalDevice = physicalDevice;
vkDeviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

FfxDevice ffxDevice = ffxGetDeviceVK(&vkDeviceContext);
size_t scratchSize = ffxGetScratchMemorySizeVK(physicalDevice, count);

FfxErrorCode result = ffxGetInterfaceVK(&backendInterface, ffxDevice,
    scratchBuffer, scratchSize, count);

// NEW (SDK 2.2.0)
size_t scratchSize = 16 * 1024 * 1024;  // or calculate dynamically
scratchBuffer.resize(scratchSize, 0);

memset(&backendInterface, 0, sizeof(FfxInterface));
backendInterface.device = device;
backendInterface.scratchBuffer = scratchBuffer.data();
backendInterface.scratchBufferSize = scratchSize;
```

### Pattern 2: Replace Context Create
```cpp
// OLD (SDK 1.x)
FfxFsr3UpscalerContextDescription contextDesc = {};
contextDesc.flags = FFX_FSR3_ENABLE_DEPTH_INVERTED;
contextDesc.maxRenderSize = { width, height };
contextDesc.displaySize = { displayW, displayH };
contextDesc.backendInterface = backendInterface;
ffxFsr3UpscalerContextCreate(&context, &contextDesc);

// NEW (SDK 2.2.0)
ffxCreateContextDescUpscale contextDesc = {};
contextDesc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
contextDesc.header.pNext = nullptr;
contextDesc.flags = FFX_UPSCALE_ENABLE_DEPTH_INVERTED;
contextDesc.maxRenderSize = { width, height };
contextDesc.maxUpscaleSize = { displayW, displayH };
contextDesc.fpMessage = nullptr;
ffxCreateContext(reinterpret_cast<ffxContext*>(&context),
    reinterpret_cast<ffxCreateContextDescHeader*>(&contextDesc), nullptr);
```

### Pattern 3: Replace Dispatch
```cpp
// OLD (SDK 1.x)
FfxFsr3DispatchUpscaleDescription dispatchDesc = {};
dispatchDesc.commandList = ffxGetCommandListVK(cmdBuffer);
dispatchDesc.color = colorResource;
dispatchDesc.upscaleOutput = outputResource;
// ... fill fields
ffxFsr3UpscalerContextDispatch(&context, &dispatchDesc);

// NEW (SDK 2.2.0)
ffxDispatchDescUpscale dispatchDesc = {};
dispatchDesc.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
dispatchDesc.header.pNext = nullptr;
dispatchDesc.commandList = reinterpret_cast<void*>(cmdBuffer);
dispatchDesc.color = colorResource;
dispatchDesc.output = outputResource;
// ... fill fields
ffxDispatch(reinterpret_cast<ffxContext*>(&context),
    reinterpret_cast<const ffxDispatchDescHeader*>(&dispatchDesc));
```

### Pattern 4: Replace Resource Wrapping
```cpp
// OLD (SDK 1.x)
FfxResource inputResource = ffxGetResourceVK(
    reinterpret_cast<void*>(image),
    desc, L"Name", FFX_RESOURCE_STATE_COMPUTE_READ);

// NEW (SDK 2.2.0)
FfxApiResource inputResource = {};
inputResource.resource = reinterpret_cast<void*>(image);
inputResource.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
inputResource.description.width = w;
inputResource.description.height = h;
inputResource.description.depth = 1;
inputResource.description.mipCount = 1;
inputResource.state = FFX_API_RESOURCE_STATE_COMPUTE_READ;
```

### Pattern 5: Replace Context Destroy
```cpp
// OLD (SDK 1.x)
ffxFsr3UpscalerContextDestroy(&context);
ffxFsr3ContextDestroy(&context);

// NEW (SDK 2.2.0)
ffxDestroyContext(reinterpret_cast<ffxContext*>(&context), nullptr);
```

### Pattern 6: Replace Error Codes
```cpp
// OLD → NEW
FfxErrorCode     → ffxReturnCode_t  (or keep FfxErrorCode = int32_t)
FFX_OK           → FFX_API_RETURN_OK
FFX_ERROR_INVALID_POINTER → FFX_API_RETURN_ERROR_PARAMETER
FFX_ERROR_OUT_OF_MEMORY  → FFX_API_RETURN_ERROR_MEMORY
```

---

## NOMINMAX Issue

When compiling SDK 2.2.0 files on Windows with `<windows.h>`,
the `min`/`max` macros conflict with `std::min`/`std::max`.
Fix: add `NOMINMAX` to `target_compile_definitions(ffx_sdk22 PRIVATE ...)`.

---

## Build Verification

```bash
cd D:\mc\mod\framegeneration
cmake -S src/main/cpp -B build_sdk22_test -G "Visual Studio 17 2022" -A x64
cmake --build build_sdk22_test --config Release --target fsr_native
```

Expected output:
```
ffx_sdk22.vcxproj -> Release/ffx_sdk22.lib
fsr_shared.vcxproj -> Release/fsr_shared.lib
fsr_native.vcxproj -> src/main/cpp/dist_native/fsr3_vulkanmod.dll
```
