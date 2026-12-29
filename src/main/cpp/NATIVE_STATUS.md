# Native Layer Status

> Last verified: 2026-11-04, against the working tree at commit `799ca54` plus the
> dependency-visibility, B1 native-packaging, B2 interop/lifecycle, B3
> frame-state/shutdown, B4 dispatch/shader-resource, B5 official
> optical-flow/frame-interpolation, B6 FSR4-main-chain, B7 legacy/JNI closure,
> and B8a dead-code-removal/warning-gate/test-hardening changes, followed by
> the B8b-1 zero-copy split/hot-path allocation changes and the B8b-2 Java
> facade/interop/renderer splits in the same series.

This file replaces an earlier "Project Code Completeness Report" that stated
"All core components are present and complete". That claim was not accurate;
the sections below describe what is actually built, compiled out, or missing.

## What the build produces

| Target | Source | Notes |
|---|---|---|
| `fsr_native.dll` | `SOURCES` in `CMakeLists.txt` | The JNI library the mod loads. |
| `framegen_interceptor.dll` | `framegen_interceptor.cpp` + deps | Separate DLSS-masquerade DLL. |
| `fsr_shared` (static) | subset of `SOURCES` | Shared helpers. |
| `ffx_official` (static) | OF/FI/SPD and support sources under `fidelityfx-official/` | **Built by default** (`FSR_ENABLE_FFX_OFFICIAL_SOURCE=ON`). |

Native sources in `src/main/cpp/` (excluding `fidelityfx-official/`):
151 top-level `.cpp` and 144 top-level `.h`.

## Native runtime packaging and integrity

`gradle.properties:fidelityfx_sdk_version` is the only SDK version definition. The
root CMake build derives the C++ version macros from it, and Gradle generates
`build/generated/sources/nativeBuildInfo/com/framegeneration/config/FSR3NativeBuildInfo.java`
for Java.

A full Gradle build takes native binaries from `src/main/cpp/dist_native/`.
`-PskipNative=true` takes the canonical prebuilt inputs from
`src/main/resources/native/windows/x64/`. In both modes `prepareNativeRuntime`
stages one runtime set in `build/native-runtime/`; missing main/Vulkan runtime
DLLs, duplicate inputs, or the legacy `fsr3_vulkanmod.dll` fail the build.
`generateNativeBuildInfo` hashes the staged `fsr_native.dll` and
`amd_fidelityfx_vk.dll`; no manually synchronized `SHA256_BUILT_WINDOWS`
constant remains. `processResources` packages only this staged directory and
its generated `sdk_manifest.txt`. The duplicate legacy resource
`native/windows/fsr_native.dll`, the old-name x64 DLL, and the unreferenced,
unsigned `amd_fidelityfx_dx12.dll` 1.0.1 copy were removed. The signed
`amd_fidelityfx_vk.dll` remains because the Java loader explicitly extracts it.

## Zero-copy synchronization and lifecycle — B2

- `initializeVulkanBackend` is the sole Java-facing Vulkan initialization entry.
  The unreachable `nativeInitializeVulkanBackendAlt` export was removed. The
  logical device enables `timelineSemaphore` only when the physical device
  reports support, leaving standard rendering available on other devices.
- The zero-copy shared semaphore is a Vulkan timeline semaphore with initial
  value 0 and an explicitly timeline-typed GL import. Signal values increase by
  two per frame (GL then Vulkan) and allocation fails instead of overflowing.
  The separate public Win32 import entry remains explicitly binary and now
  validates GL errors; it is not used as the zero-copy timeline.
- Every zero-copy queue submission goes through `FSRCommandPool::Submit`. Each
  submission owns one `FencePool` fence from before `vkQueueSubmit` until
  reclamation; fences and command buffers are reused only after their fences
  signal. Failed unsubmitted fences are reset before returning to the pool.
  The in-flight pool is capped; its dedicated zero-copy fence pool rejects
  reuse across different VkDevices and is independent of the Vulkan backend.
- Initialization has one RAII rollback path that also covers FFX backend/context
  failures. Cleanup runs even when initialization never completed. In-flight
  waits in the zero-copy command-pool/lifecycle/manager TUs are bounded; timeout/device-loss paths retain
  resource ownership for a later cleanup and enter the existing fallback chain.
- `generateMotionVectors` releases pinned JNI arrays and partial Vulkan resources
  through scope guards on every exit. The two public MVP setters validate both
  arrays before reading and update each matrix pair atomically.
- `SharedResourceManager.getSharedImageSize`, `NativeResource`, and
  `FSR3Native.ResourceFacade` now return `long` containing the actual allocation
  byte count. Native `VulkanSharedImageInfo::memorySize` is `VkDeviceSize`; the
  unused width/height-array JNI export was removed.
- `tests/interop_lifecycle_test.cpp` covers scope cleanup, in-flight ownership,
  mixed/partial fence reclamation, drain idempotency, single timeline turns,
  timeline exhaustion, `TextureRegistry` register/remove/clear pairing, and a
  partially initialized resource set rolling back in reverse order. GL/Vulkan
  type constants and JNI array capacities are also covered.
  `FSRCommandPool` itself needs a real Vulkan device, so its fence ownership is
  exercised through `InFlightCommandTracker` (the pool's ownership mechanism)
  rather than through driver-backed submission. Real-driver GL/Vulkan
  integration coverage remains absent as noted below.

## Zero-copy maintainability and hot-path allocation — B8b-1

The former 4244-line `fsr3_zerocopy_impl.cpp` is split by responsibility without
changing public JNI signatures. `fsr3_zerocopy_internal.h` (141 lines) owns only
cross-TU declarations and shared resource tracking; `fsr3_zerocopy_impl.h`
remains the public native interface. CMake `SOURCES` contains all seven TUs and
the header list contains the internal header.

| Translation unit | Responsibility | Measured lines |
|---|---|---:|
| `fsr3_zerocopy_impl.cpp` | Shared globals, GL error helpers, `FSRCommandPool` | 297 |
| `fsr3_zerocopy_resources.cpp` | Vulkan/GL shared image and semaphore creation | 496 |
| `fsr3_zerocopy_lifecycle.cpp` | Initialization, teardown, resource accessors | 554 |
| `fsr3_zerocopy_sync.cpp` | GL/Vulkan semaphore operations, verification, texture import/export | 772 |
| `fsr3_zerocopy_manager.cpp` | Frame statistics and `ZeroFrameSyncManager` | 538 |
| `fsr3_zerocopy_pipeline.cpp` | FSR3/FSR4 zero-copy dispatch and submission chain | 613 |
| `fsr3_zerocopy_frame.cpp` | Framebuffer, fallback, layout and shared-texture dispatch | 913 |

`fsr_missing_impl.{h,cpp}` and its CMake entry were deleted. The duplicate
`FSR3InitError` enum had no source or test consumer and was deleted with them;
no migration was needed. Repository references in stale test comments were
also removed.

Hot-path allocation behavior now matches the ownership model:

- Submit/reclaim no longer calls `vkCreateFence`/`vkDestroyFence` per command.
  `FSRCommandPool` acquires and resets pooled fences. Reclamation releases only
  fences already observed as signaled; tracking or queue-submit failure uses
  the distinct unsubmitted reset path. A dedicated zero-copy pool avoids
  cross-backend destruction and is destroyed after the bounded in-flight drain.
- `WaitForInflight` fills a `waitFences` member reserved to the command-pool
  cap instead of returning a fresh vector. The existing command-pool mutex
  protects both the tracker and reusable vector. `CopyFencesTo` has a red/green
  unit test proving that repeated fills retain caller storage and do not append
  duplicates.
- Batch layout barriers use a thread-local vector whose capacity grows only to
  the per-thread high-water mark. The function has no callback/re-entry path;
  separate threads own separate buffers.
- GL color/mask signal and output/mask wait use fixed three-element stack
  arrays. They perform zero heap allocation and are thread/re-entry safe.

No performance percentage is claimed; only the allocation sites above were
changed and source/build behavior was verified.

## Frame state and shutdown — B3

- Java `FSR3Manager` owns initialization on the render thread. Only the Vulkan
  probe runs on a daemon worker; the render thread polls without `join`, creates
  the FSR3 context itself, and uses generation tags plus a single-claim CAS to
  discard and clean late worker results.
- `MixinGameRenderer` is the sole `GameRenderer.render` wrapper. Its normal
  callback order is begin → Minecraft render → end → UI composite; exceptional
  exits abort without compositing UI. The
  same lifecycle lock covers dispatch, resize, and render-thread close. The old
  priority-dependent `MixinUISeparation` RETURN callback was removed.
- Depth blit, native dispatch, and output blit return real success values. A
  failure skips completion statistics and interpolation. Consecutive errors are
  reset only after a complete successful frame. `MixinGuiGraphics` wraps the
  managed draw in `try/finally`, including nested-call depth handling.
- The JVM shutdown hook only signals stopping. `GameRenderer.close` performs GL
  and native cleanup on the render thread under the lifecycle lock. Cleanup
  steps are independent and aggregate failures; success is logged only when all
  steps succeed.
- `nativeCleanupSwapChain` is implemented in `fsr_jni_native_stubs.cpp`: it waits
  for the device, destroys image views, swapchain, and surface in that order,
  clears both global and manager state, and is safe to call repeatedly. Wait
  failure or a missing required device/instance handle returns without clearing
  ownership, so a later cleanup can retry.
- MixinExtras 0.4.1 is compiled with its annotation processor and packaged via
  `jarJar`; generated refmaps cover `GameRenderer.render` and
  `GuiGraphics.drawManaged`.

## FSR3 dispatch inputs and shader resources — B4

- The zero-copy dispatch has distinct R8 shared images for `reactive` and
  `transparencyAndComposition`. Java generates the former from current
  color/depth/motion and the latter from transparent/particle/UI regions, then
  copies both into imported GL textures. Color and masks share one GL→VK
  timeline signal; output and both masks share the VK→GL wait before their next
  GL write. The Vulkan images, GL imports, and bookkeeping are destroyed on
  zero-copy teardown and resolution rebuild.
- `dispatchFSR3ZeroCopy` now carries both Vulkan mask handles, both GL mask
  ids, and the current camera near/far/vertical-FOV radians in addition to the
  existing inputs. The formal path takes these from one
  `FSR3CameraJitter.FrameSnapshot`; native code validates them and no longer
  substitutes the old 60.0-as-radians global default. `upscaleSize` is set
  explicitly from the current output dimensions.
- The same snapshot drives the actual `RenderSystem` projection, motion-vector
  jitter delta, and FSR dispatch. Engine texture binds apply the current
  render/display mip bias through `MixinGlStateManager`. Motion-vector image
  binding and GLSL are both RG16F/`rg16f`, with an immediate GL error check.
- FSR frame delta is measured between adjacent render HEAD timestamps. CPU
  dispatch work, other render work, and intentional pacing waits are recorded
  separately; sleep is no longer treated as inference or GPU execution.
  Upscaling reset comes from initialization/resolution rebuild, scene/dimension,
  respawn, teleport, and large camera discontinuities, not a periodic frame
  counter. Official frame interpolation uses the same reset snapshot (see B5).
- `build.gradle:requiredShaderResources` is the sole required SPIR-V manifest.
  `generateShaderResourceManifest` rejects missing/undeclared files and invalid
  headers, then generates the Java manifest used by `ShaderResourceExtractor`.
  Extraction is all-or-nothing from `/shaders/spirv/`; partial directories are
  never published. FSR3/FSR4 compiler managers and the frame-generation manager
  resolve the same canonical basenames through `LoadSPIRVFile`.
- The previous `fsr3_upscale.comp.spv` payload was a data-URI text file. It was
  replaced by a real compute shader compiled for Vulkan 1.2 and renamed to the
  canonical `fsr3_upscale.spv`; the build now rejects such invalid payloads.
- These are compiled and statically verified paths. Real-driver mask/dispatch,
  GL↔VK sharing, and projection/jitter visual integration coverage is still
  absent, as noted below.

## Official optical flow and frame interpolation — B5

- `nativeIsOpticalFlowInitialized` and `nativeIsFrameInterpolationInitialized`
  query the real manager/context flags. Both individual destroy entries and the
  common cleanup entry drain the official `FSRCommandPool` with a bounded fence
  wait, propagate FFX destroy failures, and are idempotent. Java updates its
  cached state only after a successful native destroy.
- The formal path is `nativeProcessOfficialFrameInterpolation`: one Vulkan
  command buffer records current-frame feed, `ffxFrameInterpolationPrepare`,
  optical-flow dispatch, frame-interpolation dispatch, and present-back copy.
  The current color and interpolated output are distinct images, not SRV/UAV
  aliases. One tracked submission replaces the former per-stage queue-idle
  submissions.
- The shared resources match the FFX declarations: optical-flow vectors are
  ceil(display/8) `R16G16_SINT`, SCD is 3x1 `R32_UINT`, dilated depth is
  `R32_FLOAT`, reconstructed previous depth is `R32_UINT`, and dilated motion
  vectors are `R16G16_SFLOAT`. Layout transitions account for FFX unregistering
  dynamic resources back to their declared input states.
- Jitter, delta milliseconds, near/far, vertical-FOV radians, camera pose, and
  reset come from the same `FSR3CameraJitter.FrameSnapshot` as upscaling.
  Camera reset is event-driven. The FI-only frame ID increments by one only
  after a successful native submission, so disabling FI does not create a
  required-frame sequence gap.
- Presentation is real-frame GL blit → native OF/FI chain → interpolated-frame
  GL blit. A GL timeline signal orders the real-frame read before Vulkan feed;
  the native submission signals the value awaited by GL before the interpolated
  blit. No `vkQueueWaitIdle` remains in the official bridge. Resize/close
  destroys OF/FI before the zero-copy output and timeline it references.
- These paths are compiled and statically reviewed. Real-driver optical-flow,
  interpolation-quality, and two-blit visual integration coverage remains
  absent; the unit tests do not create a Vulkan device.

## FSR4 main chain and complete frame inputs — B6

- Java `FSR4Manager` is called by `OptimizedGLVulkanFSR` for configured FSR4
  4.0/4.1. The old registration-only `FSRUnifiedManager` path is no longer used.
  FSR4 context creation runs after zero-copy images/timeline are ready;
  resize/close destroys official OF/FI, then FSR4, then the zero-copy set.
  `FSR4Manager.cleanup()` returns the native boolean result and a failed release
  blocks zero-copy teardown so shared ownership is retained.
  Present remains the existing GL output blit. The unused official-FG/CNN/GL
  fallback implementations were removed from `FSR4Manager`.
- `ExecuteZeroCopyFSRPipelineEx` keeps the existing GL signal, command buffer,
  timeline submission, and GL wait. A non-null `FSR4ZeroCopyDispatch` replaces
  only the FSR3 dispatch inside that sequence; FSR3 callers retain their prior
  signature through a default optional argument. FSR4.0 accepts RDNA4 only;
  FSR4.1 accepts RDNA4/RDNA3. Unsupported hardware or dispatch failure enters
  the explicit FSR4→FSR3 path before the existing FSR1/disabled cascade.
- The project-owned `fsr4_ai_upscale.comp` contract binds constants at 0 and
  color/motion/depth/exposure/reactive/transparency/output/history at 1–8.
  exposure, both masks, preExposure, MV scale, reset, and frameIndex reach real
  descriptors/UBO fields. Camera transform reaches the Strapdown INS update.
  Reset clears history before compute; each successful dispatch records an
  output→history copy in the same command buffer. The backend tracks external
  command-pool ownership and does not destroy the zero-copy pool.
- The independent AI entry uses the same complete frame description through
  `FSR4DispatchParams`, with its own integrated Vulkan backend/context. Its JNI
  path performs one output-layout submission and one dispatch/present
  submission. Missing temporal textures or a missing command buffer fails
  explicitly; raw `VkImage` handles are never treated as CPU float buffers.
  Legacy wrappers without temporal textures therefore reject rather than
  fabricate inputs.
- These paths are compiled, their production parameter contracts and JNI
  bindings are checked, and the shader is compiled to real SPIR-V. No
  real-driver FSR4 visual/dispatch integration test has been run.

## Legacy fallback and public JNI closure — B7

- The standard OpenGL path is named FSR1 because it executes only the EASU and
  RCAS spatial passes. `FSR3FallbackManager` no longer advertises an FSR2 level;
  its cascade is FSR4→FSR3→FSR1→disabled, and temporal support is reported only
  for FSR3/FSR4. This does not remove the independent FSR2 hardware/context
  implementations elsewhere in the tree.
- `FSR1_OPENGL_SUPPORT=1` builds the unique FSR1 OpenGL exports in
  `fsr1_official_api.cpp`; the three long-name placeholder exports were removed.
  Copy uses distinct read/draw FBOs and both copy/upscale return the actual GL
  result. Cleanup is mutex-protected and idempotently releases the program,
  VAO, VBO, and read/draw FBOs.
- Legacy semaphore creation returns real exportable Vulkan binary/timeline
  handles and tracks them for idempotent destruction and backend teardown.
  Signal and wait return `boolean` through `FSR3Native`, `NativeSync`,
  `FSR3Native.SyncFacade`, and `SyncManager`; wait distinguishes timeout from
  success and other Vulkan errors. Window/swapchain/query aliases forward to
  their canonical implementations.
- Present mode applies vsync through `wglSwapIntervalEXT` and fails explicitly
  (`JNI_FALSE` with a log) when `WGL_EXT_swap_control` is unavailable instead of
  reporting success. `SyncManager.recreateSwapChain` propagates the boolean
  result from `recreateSwapChainWithResult` and keeps the previous dimensions on
  failure.
- `nativeExportGLSemaphore` was removed from Java and C++ together. Its only
  repository caller was `SyncManager.exportGLSemaphore` itself, GL_EXT_semaphore
  exposes import rather than GL-to-external export, and a boolean API cannot
  return an exported handle.
- `nativeShutdown` was removed from Java and C++ together: it had no call sites
  and duplicated `shutdown`, which remains the canonical teardown entry. HUD GPA
  initialization now requires the actual Vulkan instance, physical device, and
  device instead of three zero handles, and `FSR3Native.shutdownAll` invokes GPA
  shutdown before backend teardown.
- `nativeImportGLTexture` and `importGLTexture` share one real interop import and
  registration path. It records the VkImage/allocation plus the imported GL
  texture/memory-object ownership, rolls back all four on registration failure,
  and releases them through the texture destruction entries. The `handle`
  registry field is reserved for external OS handles; VkImage identity remains
  in `vkImageId`.
- These paths are compiled and statically reviewed. No real-driver FSR1
  OpenGL, legacy semaphore/swapchain, GPA, or imported-texture visual
  integration test has been run.

## Dependency status — NOT silently degraded

ONNX Runtime is absent and emits a CMake `WARNING`. The OF/FI sources are
present and required by the formal frame-interpolation chain; their build state
is explicit rather than silently downgraded.

### ONNX Runtime — absent

`external/onnxruntime/` does not exist. Consequences:

- `USE_ONNXRUNTIME` is never defined.
- `fsr4_onnx_inference.cpp` is still compiled but its ONNX code paths are
  compiled out; `Ort::Session` inference does not run.
- FSR4 therefore executes its non-ML fallback path.
- `CMakeLists.txt:234` emits the warning describing exactly this.

To enable: place the ONNX Runtime SDK at `external/onnxruntime` with
`include/onnxruntime_cxx_api.h` and `lib/`.

### Vendored OF/FI/SPD sources — required and enabled

`FSR_ENABLE_FFX_OFFICIAL_SOURCE` defaults to `ON`. Eleven sources compile the
optical-flow, frame-interpolation, SPD, message/breadcrumbs, and matching shader
blob accessors into `ffx_official`. The prebuilt FI library does not export
`ffxFrameInterpolationPrepare`; configuring the formal chain with
`FSR_ENABLE_FFX_OFFICIAL_SOURCE=OFF` therefore fails explicitly instead of
linking an incomplete implementation.

FSR1/2/3 upscalers and the Vulkan backend continue to use the prebuilt libraries
in `src/main/cpp/lib/`. The overlapping prebuilt OF/FI/SPD libraries are not
linked alongside `ffx_official`. The vendored FSR3-upscaler shader blobs and
public pass enum are different generations, so this is deliberately a scoped
OF/FI/SPD source build, not a claim that the entire vendored SDK is compiled.

## Removed from the tree — B8a

These sources were deleted (headers, translation units, CMake `SOURCES`/header
lists, and umbrella includes together). Each was verified to have zero includers
and zero symbol references inside `src/main/cpp/` before removal.

| Deleted file | Reason |
|---|---|
| `fsr3_integration_manager.{h,cpp}` | No translation unit included its header; no symbol referenced. The live FSR3 managers are `fsr3_core_manager` (context/config) and `fsr3_manager` (pipeline). |
| `render_backend_manager.{h,cpp}` | Zero includers, zero references. `render_backends.cpp` is the registry actually used by `fsr3_render_pipeline`. |
| `fsr3_complete_implementation.{h,cpp}` | `FSR3Context` namespace conflict with FFX SDK types; translation unit was already excluded from `SOURCES`, only the header remained listed. |
| `fsr3_real_implementation.{h,cpp}` | Depended on the file above; translation unit was already excluded from `SOURCES`. |
| `zerocopy_degradation_manager.{h,cpp}` | `SmartDegradationManager` had no call sites but was compiled and included by the `fsr3_zerocopy_impl.h` umbrella header. |

`hybrid_fsr4_impl.cpp` was removed earlier (its PascalCase JNI exports could
never be linked by the JVM) and is archived to `archived_cpp/`.

## Compiler warnings — B8a: 198 → 0 (measured, not inferred)

Baseline was taken with a **full clean native build** (`cmake --clean-first`
into an empty build directory, `FSR_BUILD_TESTS=ON`): **198 `warning C####`
lines** (152 unique warning texts; the rest are duplicate reports of the same
diagnostic from both the compiler and the code-generation phase).

| Code | Baseline count | Resolution |
|---|---|---|
| C4005 (macro redefinition) | 51 | `#ifndef` guards in `include/FidelityFX/ffx_upscale.h`; removed the duplicate `FSR4_LOG_*` macro block in `fsr4/fsr4_context.h` (now includes `fsr4_log.h`). |
| C4996 (deprecated CRT) | 43 | `_CRT_SECURE_NO_WARNINGS` on the project target only (`fsr3_compiler_flags`); the SDK mirror test keeps a local `#pragma warning(disable:4996)`. |
| C4505 (unreferenced static function) | 25 | Dead helpers deleted in `fsr_version_manager`, `fsr2_vulkan`, `fsr2_validation`, `fsr3_official_backend`, `fsr3_reactive_mask{,_impl}`, `fsr3_temporal_framegen`, `fsr3_zerocopy_impl`, `gl_hijack_layer`, `vulkan_resource_manager`, `vulkan_hook`, `fsr4/fsr4_vulkan_backend`, `fsr4/fsr4_ml_impl`, `fsr_missing_impl`, `fsr_missing_native_methods`, `fsr_jni_fsr4`. |
| C4819 (non-UTF-8 source) | 21 | `/utf-8` added to project and test compile options. |
| C4189 (unused local) | 18 | Removed (e.g. `fsr_debug_utils.cpp`, `fsr_jni_interpolation.cpp`, `fsr3_hybrid_spinlock.cpp`, `fsr2_validation.cpp`, `fsr4_frame_pacing.cpp`). |
| C4244 (narrowing) | 16 | Explicit `static_cast` / `f`-suffixed literals / `uint8_t{0}` at each site. |
| C4100 (unreferenced parameter) | 7 | Commented-out parameter names; `fsr4_strapdown_inertial_system.h` and `src/main/cpp/tests` only. |
| C4458 / C4456 (shadowing) | 7 | Renamed locals (`fsr3_resource_manager`, `fsr4_vulkan_backend`, `fsr4_ml_impl`). |
| C4312 (int → larger pointer) | 4 | `reinterpret_cast<VkDevice>(static_cast<uintptr_t>(0xDEADBEEFu))` in test fixtures. |
| C4065 (switch without case) | 2 | `/wd4065` scoped to the vendored `ffx_official` target only. |
| C4324 (padding in alignas struct) | 2 | Local `#pragma warning(push/disable:4324/pop)` around `LateLatchData` (64-byte alignment is intentional). |
| C4840 (class passed as vararg) | 2 | `toVariadicArg()` overloads in `fsr_log.h` convert `std::string` to `const char*`. |

**After:** full clean rebuild (`fg_b8a_build3`, same flags) = **0 `warning C####`
lines**, 0 errors. The only remaining `warning` string in the log is CMake's
configuration message for the absent `external/onnxruntime` (a documented
dependency, item 5 of the technical debt list).

Gate: `FSR_WARNINGS_AS_ERRORS` now defaults to `ON` (`/WX` on `fsr_native`,
`ffx_official` and `framegen_interceptor`; `/WX` also on GoogleTest targets).
CI `.github/workflows/build.yml` greps `warning C[0-9]+` with threshold 0.

Two additional dead blocks were removed while chasing C4505: the eleven
unreferenced `Hooked_vk*` trampolines in `vulkan_hook.cpp` (the hook layer was
never installed — `InstallVulkanHook` has no callers) and the static
`createLightweightNNPipelineInternal` duplicate in `fsr_jni_fsr4.cpp` (the
canonical 5-arg implementation lives in `fsr_jni_fsr4_ai_v2.cpp`).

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

## Signed DLL distribution — not migrated

The local `amdsdk/FidelityFX-SDK/Kits/FidelityFX/signedbin/` directory contains
Authenticode-valid AMD DX12 binaries, but their loader product version is 2.3.0
(upscaler 4.1.1, frame generation 4.0.1), not this project's 2.2.0 distribution.
That directory is not a build input and those 2.3.0 files are not shipped.

The canonical prebuilt resource directory contains a separate, Authenticode-valid
2.2.0 DX12 set (upscaler 4.1.0, frame generation 4.0.0), which is staged into the
mod artifact. These DX12 files do not replace the Vulkan static link path.

The official-DLL migration is therefore **not complete**: no matching signed
Vulkan loader/upscaler/frame-generation set exists in the local SDK distribution,
and the current FSR1/2/3 upscalers plus Vulkan backend still resolve FFX entry
points through `src/main/cpp/lib/ffx_*_x64.lib`. B5 moved only OF/FI/SPD and
their support code to `ffx_official`; this hybrid link does not complete the
signed-DLL migration.

## Large-file maintainability debt — B9

- `fsr3_gl_impl.cpp` is currently the largest C++ translation unit at 3058
  measured lines. Its responsibility split remains a separate future batch.
- `OptimizedGLVulkanFSR.java` is the next large Java orchestration unit at 1111
  measured lines after the B8b-2 facade/interop/renderer splits. B9 does not
  split either file or change their public behavior.
