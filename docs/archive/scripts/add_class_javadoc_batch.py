#!/usr/bin/env python3
"""
Add concise English class-level Javadoc to all remaining Java public classes.
Idempotent: only inserts when no class-level Javadoc exists.
"""
import re
from pathlib import Path

# Auto-generated javadoc for each public class file.
# Format: one-liner or two-liner. English only.
DOCS = {
    # config
    'src/main/java/com/framegeneration/config/PathConstants.java':
        'Filesystem paths for native library resolution (bin/, runtime/, config/).',
    # fsr (older API)
    'src/main/java/com/framegeneration/fsr/FSR2Context.java':
        'Legacy FSR2 context handle and config. Used when the user pins FSR2 via the FSR version manager.',
    'src/main/java/com/framegeneration/fsr/FSRAdapter.java':
        'Compatibility shim that re-exports the old com.framegeneration.fsr.* API on top of the new fsr3.* managers.',
    'src/main/java/com/framegeneration/fsr/FSRNative.java':
        'Legacy FSR1/FSR2 JNI bridge. New code should use com.framegeneration.fsr3.FSR3Native.',
    'src/main/java/com/framegeneration/fsr/FSRPerformanceStats.java':
        'Snapshot of per-frame FSR1/FSR2 timing (upscale, sharpen). Used by legacy perf HUD.',
    'src/main/java/com/framegeneration/fsr/FSRUnifiedManager.java':
        'Legacy unified manager that selects FSR1/FSR2/FSR3 at runtime. Superseded by FSR3Manager + FSRVersionManager.',
    'src/main/java/com/framegeneration/fsr/OfficialFSRManager.java':
        'Wrapper around AMD official FSR libraries loaded at runtime (FSR2 API).',
    # fsr3 - pacing and stats
    'src/main/java/com/framegeneration/fsr3/AdaptiveFramePacingController.java':
        'Frame pacing controller. Inserts sleeps / present-time waits so the swapchain present cadence matches the user-configured FPS target (30/60/120/144/uncapped).',
    'src/main/java/com/framegeneration/fsr3/AFMFStatistics.java':
        'AFMF (driver-level frame generation) statistics exposed to /fsr3 afmf.',
    'src/main/java/com/framegeneration/fsr3/FramePacingAnalyzer.java':
        'Frame pacing analyzer. Computes 1% / 0.1% lows, jitter, and stalls from a rolling frame-time window.',
    'src/main/java/com/framegeneration/fsr3/FrameTimingStats.java':
        'Immutable frame timing snapshot (frame index, CPU time, GPU time, present time).',
    # fsr3 - native bridges
    'src/main/java/com/framegeneration/fsr3/FSR1Native.java':
        'FSR1-only JNI bridge (EASU + RCAS). Kept for users who pin FSR1 in the version manager.',
    'src/main/java/com/framegeneration/fsr3/FSR1OfficialAPI.java':
        'AMD official FSR1 library bridge.',
    'src/main/java/com/framegeneration/fsr3/FSR3CameraJitter.java':
        'Java-side mirror of the native FSR3JitterSystem. Owns the per-frame Halton camera jitter that FSR3 needs to break TAA banding.',
    'src/main/java/com/framegeneration/fsr3/FSR3ColorTextureManager.java':
        'Pool of GL color attachments and matching VkImage handles for the FSR3 swap path.',
    'src/main/java/com/framegeneration/fsr3/FSR3DataCollector.java':
        'Background collector that aggregates frame counters + GPU/CPU timings for /fsr3 stats and the diagnostics dump.',
    # fsr3 - depth
    'src/main/java/com/framegeneration/fsr3/FSR3DepthBuffer.java':
        'GL depth attachment + matching VkImage handle. Reverse-Z and infinite-far configurations supported.',
    'src/main/java/com/framegeneration/fsr3/FSR3DepthBufferManager.java':
        'Lifecycle manager for the depth buffer: create / resize / destroy, plus the Java<->native handle mapping.',
    'src/main/java/com/framegeneration/fsr3/FSR3DepthBufferScanner.java':
        'CPU-side scan of the GL depth attachment to recover near / far planes for FSR3 dispatch params.',
    # fsr3 - error / recovery
    'src/main/java/com/framegeneration/fsr3/FSR3ErrorRecovery.java':
        'Error recovery strategy: classify native errors, pick a degradation step, and decide whether to retry the dispatch or fully reset the FSR3 context.',
    'src/main/java/com/framegeneration/fsr3/FSR3ExceptionHandler.java':
        'Top-level UnsatisfiedLinkError / RuntimeException handler for native bridge failures. Logs and forwards to FSR3ErrorRecovery.',
    # fsr3 - extended / fallback
    'src/main/java/com/framegeneration/fsr3/FSR3ExtendedManager.java':
        'Extended manager that wraps FSR3Manager and adds the extended config surface (sharpness curve, motion vector scale, debug toggles).',
    'src/main/java/com/framegeneration/fsr3/FSR3ExtensionDiagnostics.java':
        'Extended diagnostics dump (per-shader timings, pipeline cache stats, device caps).',
    'src/main/java/com/framegeneration/fsr3/FSR3FallbackManager.java':
        'Lightweight fallback manager (no state machine). Just downgrades on repeated failures. SmartFallbackManager is preferred.',
    'src/main/java/com/framegeneration/fsr3/FSR3FileIntegrityChecker.java':
        'Verifies the native DLL hash against a known-good list at startup. Refuses to load tampered binaries.',
    # fsr3 - frame processing
    'src/main/java/com/framegeneration/fsr3/FSR3FrameProcessor.java':
        'Per-frame orchestrator: collects inputs (color, depth, motion vectors), runs the upscale, then either presents or hands off to frame generation.',
    'src/main/java/com/framegeneration/fsr3/FSR3GLVulkanInterop.java':
        'GL<->VK interop helpers specific to FSR3 (timeline semaphore import, shared memory objects).',
    'src/main/java/com/framegeneration/fsr3/FSR3Logger.java':
        'FSR3-specific log facade. All Java-side log lines from this mod go through here so the prefix and level are consistent.',
    # fsr3 - matrix
    'src/main/java/com/framegeneration/fsr3/FSR3MatrixHistory.java':
        'Rolling history of the last N view * projection matrices. Used by the motion vector generator and the smart fallback controller.',
    'src/main/java/com/framegeneration/fsr3/FSR3MatrixProvider.java':
        'Abstraction over the matrix source. FSR3 pulls current / previous matrices per frame from this provider.',
    # fsr3 - motion vectors
    'src/main/java/com/framegeneration/fsr3/FSR3MotionVectorManager.java':
        'Motion vector texture pool and lifecycle. Created/destroyed with the FSR3 context.',
    'src/main/java/com/framegeneration/fsr3/FSR3MotionVectors.java':
        'Motion vector data wrapper: GL texture + matching VkImage + accessors for read/write.',
    'src/main/java/com/framegeneration/fsr3/FSR3MRTManager.java':
        'Multiple-render-target setup. Coordinates the GL FBO layout that feeds FSR3 (color + motion vectors + reactive mask in one pass).',
    'src/main/java/com/framegeneration/fsr3/FSR3OfficialBackend.java':
        'Backend selector for the official AMD FFX SDK vs. the open-source implementation. Compile-time + runtime choice.',
    # fsr3 - performance
    'src/main/java/com/framegeneration/fsr3/FSR3PerformanceMonitor.java':
        'Per-frame performance monitor. Records frame time, GPU time, upscale time, frame gen time; rolls up into the diagnostics dump.',
    'src/main/java/com/framegeneration/fsr3/FSR3Profiler.java':
        'Scope-based profiler: push/pop named regions, dump on /fsr3 profile. Thread-safe.',
    'src/main/java/com/framegeneration/fsr3/PerformanceMonitor.java':
        'Alias facade of FSR3PerformanceMonitor. Kept for backward compatibility.',
    # fsr3 - reactive mask
    'src/main/java/com/framegeneration/fsr3/FSR3ReactiveMask.java':
        'Reactive mask wrapper (GL texture + VkImage + threshold config).',
    'src/main/java/com/framegeneration/fsr3/FSR3ReactiveMaskManager.java':
        'Generates the reactive mask each frame: combines transparency buffer (if any) with the particle / decal mask.',
    'src/main/java/com/framegeneration/fsr3/FSR3ReactiveMaskRenderer.java':
        'GPU pass that renders the reactive mask into the FSR3 input slot.',
    'src/main/java/com/framegeneration/fsr3/FSR3ReactiveMaskScanner.java':
        'CPU-side scanner: reads back the previous frame to refine the reactive mask heuristics.',
    'src/main/java/com/framegeneration/fsr3/FSR3ReactiveMaskShader.java':
        'GLSL source + compiled VkShaderModule for the reactive mask pass.',
    # fsr3 - render
    'src/main/java/com/framegeneration/fsr3/FSR3Renderer.java':
        'Core FSR3 renderer. Owns the GL state and issues one FSR3 dispatch per frame.',
    'src/main/java/com/framegeneration/fsr3/FSR3RenderPipeline.java':
        'Full render pipeline: scene -> reactive mask -> motion vectors -> FSR3 upscale -> frame generation -> present.',
    'src/main/java/com/framegeneration/fsr3/FSR3ResourceManager.java':
        'Java-side registry of GL + Vulkan resources held by FSR3. Pairs with the native ResourceManager for lifetime tracking.',
    'src/main/java/com/framegeneration/fsr3/FSR3ScreenPresenter.java':
        'Swapchain presenter. Handles vsync, present mode, and tearing modes.',
    'src/main/java/com/framegeneration/fsr3/FSR3SDKManager.java':
        'Top-level manager that owns the FFX SDK context (singleton) and exposes per-version dispatch entry points.',
    # fsr3 - shader / texture
    'src/main/java/com/framegeneration/fsr3/FSR3ShaderCompiler.java':
        'On-the-fly GLSL -> SPIR-V compiler (uses glslang). Cached by (source hash, defines).',
    'src/main/java/com/framegeneration/fsr3/FSR3ShaderManager.java':
        'Loads, compiles, and caches the FSR3 compute pipelines (EASU/RCAS/upsampler).',
    'src/main/java/com/framegeneration/fsr3/FSR3TexturePool.java':
        'Pool of GL textures (color, depth, motion vectors, reactive mask) keyed by (width, height, format).',
    'src/main/java/com/framegeneration/fsr3/FSR3UIComposite.java':
        'UI composite resource: FBO + texture for the overlay layer drawn on top of the upscaled frame.',
    'src/main/java/com/framegeneration/fsr3/FSR3UIRenderer.java':
        'Renders Minecraft HUD + FSR3 debug overlays into the UI composite FBO.',
    'src/main/java/com/framegeneration/fsr3/FSR3UISeparation.java':
        'Tracks the region of the swapchain image that belongs to the UI vs. the 3D world. Required so the FSR3 pass does not sharpen the HUD.',
    'src/main/java/com/framegeneration/fsr3/FSR3Upscaler.java':
        'Java facade for the upscale dispatch. Picks EASU+RCAS (FSR1) vs. FSR2/3/4 based on the active version.',
    'src/main/java/com/framegeneration/fsr3/FSR3Utils.java':
        'Misc helpers: math, GL enum translation, reflection-friendly accessors.',
    # fsr3 - validation
    'src/main/java/com/framegeneration/fsr3/FSR3ValidationSystem.java':
        'Runtime validation: GL state, Vulkan state, FSR3 parameter sanity. Triggered by /fsr3 validate.',
    'src/main/java/com/framegeneration/fsr3/FSR3Validator.java':
        'Per-dispatch validator: checks the dispatch parameters before submitting to the native side.',
    'src/main/java/com/framegeneration/fsr3/FSR3Verifier.java':
        'End-to-end verifier: replays a saved frame set and compares FSR3 output to a known-good reference.',
    'src/main/java/com/framegeneration/fsr3/FSR3Version.java':
        'FSR3 versioning constants. Mirrored from the native FFX SDK headers.',
    'src/main/java/com/framegeneration/fsr3/FSR3VulkanUtils.java':
        'Java-side Vulkan utility wrappers (format queries, barrier insertion, error code translation).',
    # fsr4
    'src/main/java/com/framegeneration/fsr3/FSR4AIModelLoader.java':
        'Loads the FSR4 ONNX model file from the mod jar / runtime dir. Verifies the model hash at load time.',
    # hardware / manager
    'src/main/java/com/framegeneration/fsr3/FSRHardwareManager.java':
        'Hardware capability snapshot: vendor, device id, VRAM, FP8 support, mesh shader support, etc.',
    'src/main/java/com/framegeneration/fsr3/FSRInitializationManager.java':
        'Top-level initialization orchestrator. Runs the staged bring-up (native load -> GPU profile -> context -> renderer).',
    'src/main/java/com/framegeneration/fsr3/GLVulkanInterop.java':
        'GL<->VK interop utility facade. Wraps the lower-level GLVulkanInterop primitives for the FSR3 path.',
    'src/main/java/com/framegeneration/fsr3/GPUInfo.java':
        'Read-only GPU info snapshot. Cached at startup, refreshed on /fsr3 gpudump.',
    'src/main/java/com/framegeneration/fsr3/NativeAFMF.java':
        'AFMF (driver-level frame generation) JNI bridge. Optional path on AMD drivers that support it.',
    'src/main/java/com/framegeneration/fsr3/OptimizedFallbackRenderer.java':
        'CPU-fallback renderer used when no GPU path is available. Renders a checker pattern + warning overlay.',
    'src/main/java/com/framegeneration/fsr3/OptimizedGLVulkanFSR.java':
        'Optimized GL->VK dispatch path. Combines texture import, FSR3 dispatch, and present in one call.',
    'src/main/java/com/framegeneration/fsr3/SelfContainedNativeLoader.java':
        'Loads fsr_native.dll from the mod jar, the mod config dir, or a user-specified override. Handles dependency DLLs (Vulkan, FFX SDK).',
    'src/main/java/com/framegeneration/fsr3/SemaphorePool.java':
        'Pool of Vulkan timeline semaphores used for GL<->VK zero-copy sync. Acquire / release semantics, ref-counted.',
    'src/main/java/com/framegeneration/fsr3/ZeroCopyFrameSync.java':
        'GL<->VK zero-copy frame sync: imports a GL memory object into Vulkan, hands off a timeline semaphore.',
    'src/main/java/com/framegeneration/fsr3/ZeroCopyFSRRenderer.java':
        'Renderer that uses the zero-copy sync path. Skips the readback step for color/depth/motion textures.',
    # gpu
    'src/main/java/com/framegeneration/gpu/FrameGenInterceptor.java':
        'Intercepts Minecraft frame presentation to insert a frame generation step before the final blit.',
    'src/main/java/com/framegeneration/gpu/GPUProfileCommands.java':
        'Chat commands under /gpuprofile: dump, reset, switch. Backed by GPUProfileManager.',
    'src/main/java/com/framegeneration/gpu/GPUProfileManager.java':
        'Caches the active GPU profile (FSR version, quality, render scale) and broadcasts profile-changed events to subscribers.',
    # hud
    'src/main/java/com/framegeneration/hud/FSR3PerformanceHUD.java':
        'On-screen HUD: FPS, frame time, GPU time, upscale time, FSR version. Toggled by a hotkey.',
    # input
    'src/main/java/com/framegeneration/input/FSR3HotkeyManager.java':
        'Hotkey bindings (toggle FSR, cycle quality, dump perf). Registered with Minecraft KeyBinding.',
    'src/main/java/com/framegeneration/input/FSRInputHandler.java':
        'Per-frame input handler: reads hotkey state, dispatches to the appropriate manager.',
    # mixin
    'src/main/java/com/framegeneration/mixin/GameRendererAccessor.java':
        'Accessor mixin for Minecraft GameRenderer (private fields via reflection-style accessors).',
    'src/main/java/com/framegeneration/mixin/MixinBlockRenderer.java':
        'Mixin into the block renderer to hook world rendering start / end (drives the FSR3 dispatch window).',
    'src/main/java/com/framegeneration/mixin/MixinCamera.java':
        'Mixin into Camera to read / cache view matrices for FSR3 motion vectors.',
    'src/main/java/com/framegeneration/mixin/MixinLevelRenderer.java':
        'Mixin into LevelRenderer to drive the FSR3 frame lifecycle (pre / post render hooks).',
    'src/main/java/com/framegeneration/mixin/MixinMinecraftAccessor.java':
        'Accessor mixin for Minecraft client private fields (framebuffer, delta tracker, etc.).',
    'src/main/java/com/framegeneration/mixin/MixinModelBlockRenderer.java':
        'Mixin into the model block renderer to capture the motion vector pass output.',
    'src/main/java/com/framegeneration/mixin/MixinMotionVectorGeneration.java':
        'Mixin into the motion vector pass to redirect output into the FSR3 input texture.',
    'src/main/java/com/framegeneration/mixin/MixinOfficialFSRIntegration.java':
        'Mixin glue for the optional AMD official FSR SDK path.',
    'src/main/java/com/framegeneration/mixin/MixinParticleEngine.java':
        'Mixin into the particle engine to mark transparent particles into the reactive mask.',
    'src/main/java/com/framegeneration/mixin/MixinUISeparation.java':
        'Mixin into the UI rendering pass so the HUD can be excluded from the FSR3 input.',
    'src/main/java/com/framegeneration/mixin/MixinWindowAccessor.java':
        'Accessor mixin for the Minecraft Window (private width / height getters).',
    'src/main/java/com/framegeneration/mixin/ParticleAccessor.java':
        'Accessor mixin for particle fields (count, texture bindings).',
    # render
    'src/main/java/com/framegeneration/render/FSRFrameBuffer.java':
        'GL FBO wrapper for the FSR3 color attachment. Owns color texture, depth renderbuffer, FBO handle.',
    'src/main/java/com/framegeneration/render/FSRMotionVectorGenerator.java':
        'Standalone motion vector generator (CPU fallback). Used when the GPU MV pass is unavailable.',
    'src/main/java/com/framegeneration/render/FSROpticalFlow.java':
        'Optical flow estimator (CPU). Optional supplement to GPU-generated motion vectors.',
    'src/main/java/com/framegeneration/render/FSRRenderer.java':
        'Render layer above FSR3Renderer. Handles blend mode, render scale, and present.',
    'src/main/java/com/framegeneration/render/FSRRenderTarget.java':
        'Render target wrapper (color + depth + resolve).',
    'src/main/java/com/framegeneration/render/FSRShaderManager.java':
        'Loader / cache for the legacy FSR1/FSR2 GLSL shader set.',
    'src/main/java/com/framegeneration/render/FSRTemporalAccumulator.java':
        'CPU temporal accumulator used by the FSR2 CPU path.',
    'src/main/java/com/framegeneration/render/GLStateManager.java':
        'Global GL state manager. Push / pop state across FSR3 dispatch so the mod cannot leak state into Minecraft.',
    'src/main/java/com/framegeneration/render/SimpleRenderTarget.java':
        'Lightweight render target for offscreen passes (motion vectors, reactive mask).',
    # util
    'src/main/java/com/framegeneration/util/MinecraftHelper.java':
        'Cross-version Minecraft helpers: window, options, framebuffer access via reflection. Bridges the SRG mappings Minecraft uses for obfuscation.',
    'src/main/java/com/framegeneration/util/RenderTargetHelper.java':
        'RenderTarget field access via reflection (Mojang obfuscation compatibility).',
    'src/main/java/com/framegeneration/utils/ModPathFinder.java':
        'Mod installation path discovery: game dir, mods dir, config dir.',
    # official
    'src/main/java/com/framegeneration/fsr3/official/FSR3OfficialFrameGen.java':
        'Official AMD FSR3 frame generation entry point (FFX SDK 3.1+). Identical semantics to FrameGenerator but uses the SDK API.',
    # performance (simple data)
    'src/main/java/com/framegeneration/fsr3/performance/CounterInfo.java':
        'Static description of a single performance counter (name, unit, GPU vs CPU).',
    'src/main/java/com/framegeneration/fsr3/performance/CounterResult.java':
        'Immutable value of a single performance counter at a single point in time.',
    'src/main/java/com/framegeneration/fsr3/performance/FrameMetrics.java':
        'Aggregated frame metrics snapshot used by the FSR3 diagnostics dump.',
}


def add_javadoc(relpath: str, javadoc_body: str) -> bool:
    p = Path(relpath)
    if not p.exists():
        return False
    raw = p.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return False
    lines = text.splitlines(keepends=True)
    class_idx = -1
    for i, l in enumerate(lines):
        s = l.strip()
        if re.match(r'^(public\s+)?(class|interface|enum)\s+', s):
            class_idx = i
            break
    if class_idx == -1:
        return False
    # 跳过已存在 /** */ 块的
    j = class_idx - 1
    while j >= 0 and lines[j].strip() == '':
        j -= 1
    if j >= 0 and lines[j].strip().endswith('*/'):
        return False
    indent = re.match(r'^(\s*)', lines[class_idx]).group(1)
    javadoc = f'{indent}/**\n{indent} * {javadoc_body.strip()}\n{indent} */\n'
    javadoc_bytes = javadoc.replace('\n', nl).encode('utf-8')
    new_text = ''.join(lines[:class_idx]).encode('utf-8') + javadoc_bytes + ''.join(lines[class_idx:]).encode('utf-8')
    if isinstance(new_text, bytes):
        new_text = new_text.decode('utf-8')
    if new_text == text:
        return False
    p.write_bytes(new_text.encode('utf-8'))
    return True


if __name__ == '__main__':
    added = 0
    failed = []
    for rel, doc in DOCS.items():
        if add_javadoc(rel, doc):
            added += 1
        else:
            failed.append(rel)
    print(f'Total: {added} javadoc added, {len(failed)} failed/skipped')
    if failed:
        print('Failed:')
        for f in failed:
            print(f'  {f}')
