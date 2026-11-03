# Native Layer Status

> Last verified: 2026-11-04, against the working tree at commit `799ca54` plus the
> dependency-visibility changes in the same series.

This file replaces an earlier "Project Code Completeness Report" that stated
"All core components are present and complete". That claim was not accurate;
the sections below describe what is actually built, compiled out, or missing.

## What the build produces

| Target | Source | Notes |
|---|---|---|
| `fsr_native.dll` | `SOURCES` in `CMakeLists.txt` | The JNI library the mod loads. |
| `framegen_interceptor.dll` | `framegen_interceptor.cpp` + deps | Separate DLSS-masquerade DLL. |
| `fsr_shared` (static) | subset of `SOURCES` | Shared helpers. |
| `ffx_official` (static) | `fidelityfx-official/` | **Only when `FSR_ENABLE_FFX_OFFICIAL_SOURCE=ON`** (default `OFF`). |

Native sources in `src/main/cpp/` (excluding `fidelityfx-official/`):
151 `.cpp` and 145 `.h`.

## Dependency status — NOT silently degraded

Two optional dependencies are absent in a default checkout. Both now print a
CMake `WARNING` instead of a `STATUS` line, so the state is visible in the
configure log:

### ONNX Runtime — absent

`external/onnxruntime/` does not exist. Consequences:

- `USE_ONNXRUNTIME` is never defined.
- `fsr4_onnx_inference.cpp` is still compiled but its ONNX code paths are
  compiled out; `Ort::Session` inference does not run.
- FSR4 therefore executes its non-ML fallback path.
- `CMakeLists.txt:213` emits the warning describing exactly this.

To enable: place the ONNX Runtime SDK at `external/onnxruntime` with
`include/onnxruntime_cxx_api.h` and `lib/`.

### Vendored FidelityFX sources — not compiled

`FSR_ENABLE_FFX_OFFICIAL_SOURCE` defaults to `OFF` (`CMakeLists.txt:205`).
The 78 sources under `fidelityfx-official/` stay on disk but are excluded.
FFX entry points resolve against the prebuilt libraries in `src/main/cpp/lib/`
(`ffx_backend_vk_x64.lib`, `ffx_backend_dx12_x64.lib`, and the
`amd_fidelityfx_*.lib` import libraries).

To enable: configure with `-DFSR_ENABLE_FFX_OFFICIAL_SOURCE=ON`.

## Excluded from compilation

Sources that remain on disk but are not built. Each was verified to have zero
includers and zero symbol references inside `src/main/cpp/`.

| File | Reason |
|---|---|
| `fsr3_integration_manager.cpp` | No translation unit includes its header. The live FSR3 managers are `fsr3_core_manager` (context/config) and `fsr3_manager` (pipeline). |
| `render_backend_manager.cpp` | Zero includers, zero references. `render_backends.cpp` is the registry actually used by `fsr3_render_pipeline`. |
| `hybrid_fsr4_impl.cpp` | Removed earlier: its PascalCase JNI exports could never be linked by the JVM (Java uses camelCase). Archived to `archived_cpp/`. |
| `fsr3_complete_implementation.cpp` | Disabled: `FSR3Context` namespace conflict with FFX SDK types. |
| `fsr3_real_implementation.cpp` | Disabled: depends on the file above. |

## FSR4 model data — present, but not in the JAR

Six INT8 model files exist under `src/main/resources/`:

```
fsr4_model_v07_i8_native
fsr4_model_v07_i8_quality
fsr4_model_v07_i8_balanced
fsr4_model_v07_i8_performance
fsr4_model_v07_i8_ultraperf
fsr4_model_v07_i8_drs
```

`bin/main/models/` (under `build/`-style Gradle output, and gitignored) holds
only the INT8 subset plus a README. The FP8 variants and the "ML2Code runtime
operators" listed in the previous version of this file are **not** present in
this repository.

## Java classes referenced by the old report

| Claimed | Actual |
|---|---|
| `FSR4Context.java` | Does not exist. |
| `FSRVersionManager.java` | Does not exist. |
| `FSR3Constants.java` | Exists at `config/FSR3Constants.java`. |

## DX12 signed DLLs

`amdsdk/FidelityFX-SDK/Kits/FidelityFX/signedbin/` contains
`amd_fidelityfx_upscaler_dx12.dll`, `amd_fidelityfx_loader_dx12.dll`, and
`amd_fidelityfx_framegeneration_dx12.dll`. These are **not** shipped in the mod
artifact, and the mod's runtime path is Vulkan (`fsr_native.dll`), not DX12.
