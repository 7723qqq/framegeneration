#!/usr/bin/env python3
"""
Add concise English Javadoc to public methods in selected core Java files
where they are missing. Idempotent: only inserts when no method-level Javadoc exists.
"""
import re
from pathlib import Path

# Format: { relpath: { method_name: javadoc_body } }
# javadoc_body is the text after "/** " (no leading slash-star).
DOCS = {
    'src/main/java/com/framegeneration/fsr3/FSR3FrameProcessor.java': {
        'getInstance': 'Lazy singleton accessor. The instance is created on first call and\n'
        ' * lives for the lifetime of the JVM.',
        'initialize': 'Set the swapchain (output) dimensions. Must be called before the first\n'
        ' * processFrame. Resizes internal FBOs and the reactive mask pool.',
        'processFrame': 'Run one FSR3 dispatch.\n'
        ' * @param colorTexture GL color attachment handle (the rendered Minecraft frame)\n'
        ' * @param depthTexture GL depth attachment handle (or 0 to use the implicit depth)\n'
        ' * @param motionTexture GL motion vector handle (or 0 to compute from depth + camera)\n'
        ' * @param outputTexture GL output attachment handle (must match outputW x outputH)\n'
        ' * @param frameTimeMs delta time of the current frame in milliseconds\n'
        ' * @return true if the dispatch succeeded',
        'setQualityPreset': 'Switch the active quality preset. Triggers a history reset to avoid\n'
        ' * ghosting on the first frame of the new preset.',
        'getQualityPreset': 'Current quality preset.',
        'setCustomRenderScale': 'Override the render scale derived from the quality preset. Clamped\n'
        ' * to [SCALE_ULTRA_PERFORMANCE, SCALE_NATIVE].',
        'setSharpness': 'Set the RCAS sharpness (0 = off, 1 = max).',
        'setFrameGenerationEnabled': 'Toggle frame generation. Disable to save GPU when the\n'
        ' * user is on a fixed-refresh display and wants pure low-latency upscale.',
        'getRenderWidth/getRenderHeight': 'Internal render-target dimensions (computed from output\n'
        ' * size and the current render scale).',
        'getOutputWidth/getOutputHeight': 'Swapchain / output dimensions.',
        'getRenderScale': 'Effective render scale (preset or custom override).',
        'getSharpness': 'Current sharpness setting.',
        'isFrameGenerationEnabled': 'True if frame generation is active AND not degraded.',
        'getFrameCount': 'Total number of frames dispatched since initialization.',
        'getLastFrameTime': 'Last dispatch time in milliseconds (CPU side, including JNI overhead).',
        'getAverageFrameTime': 'Rolling average frame time (60-frame window).',
        'resetHistory': 'Drop the temporal history. Use after a large camera cut, shader hot-reload,\n'
        ' * or texture pool flush to avoid one frame of ghosting.',
        'shutdown': 'Release FBO + texture + native resources. Idempotent.',
    },
    'src/main/java/com/framegeneration/fsr3/AdaptiveFramePacingController.java': {
        'update': 'Feed the latest frame time to the controller. Call once per frame from the\n'
        ' * render thread. Returns the recommended sleep time in milliseconds before the\n'
        ' * next present, or 0 if no pacing is needed.',
        'setTargetFps': 'Set the target frame rate (e.g. 60, 120, 144). Pass 0 to disable pacing.',
        'getTargetFps': 'Current target frame rate. 0 = disabled.',
        'reset': 'Drop the rolling history. Call after a pause / unpause or window focus change.',
    },
    'src/main/java/com/framegeneration/fsr3/FramePacingAnalyzer.java': {
        'recordFrame': 'Record one frame time sample. Cheap (O(1) per call).',
        'getOnePercentLow': '1% low frame time in milliseconds (99th percentile from above).',
        'getPointOnePercentLow': '0.1% low frame time in milliseconds.',
        'getAverage': 'Arithmetic mean of all recorded samples.',
        'getStallCount': 'Number of frames exceeding the stall threshold (configurable, default 33ms).',
        'reset': 'Drop all recorded samples.',
    },
    'src/main/java/com/framegeneration/fsr3/FSR3Profiler.java': {
        'begin': 'Start a named profiling scope. Pairs with end(). Supports nesting. Thread-safe\n'
        ' * (uses a thread-local stack).',
        'end': 'Close the most recent begin() on this thread.',
        'dump': 'Write all collected scopes + their totals to the FSR3 logger. Triggered by\n'
        ' * /fsr3 profile.',
        'reset': 'Discard all collected samples. Useful in benchmarks.',
    },
    'src/main/java/com/framegeneration/fsr3/SelfContainedNativeLoader.java': {
        'loadNativeLibrary': 'Locate and load fsr_native.dll (and its dependencies). Searches:\n'
        ' * 1. The path in {@code -Dfsr3.native.path} system property (if set)\n'
        ' * 2. The mod config dir ({@code config/framegeneration/native/})\n'
        ' * 3. The bundled native in the mod jar (classpath)\n'
        ' * @return true on success',
        'isNativeLoaded': 'True once loadNativeLibrary has succeeded at least once.',
        'getFailureReason': 'Last failure reason string from a load attempt, or empty on success.',
        'getLoadedPath': 'Absolute path to the loaded .dll, or null if not loaded.',
    },
    'src/main/java/com/framegeneration/fsr3/SemaphorePool.java': {
        'acquire': 'Get a timeline semaphore (creates one if the pool is empty). Ref-counted.',
        'release': 'Return a semaphore to the pool. The actual VkSemaphore is destroyed when\n'
        ' * the ref count hits zero.',
        'trimToSize': 'Destroy idle semaphores down to {@code targetSize}. Called periodically\n'
        ' * to bound memory usage.',
    },
    'src/main/java/com/framegeneration/fsr3/ZeroCopyFrameSync.java': {
        'importTexture': 'Import a GL texture as a Vulkan VkImage with shared memory object.\n'
        ' * Returns the VkImage handle usable for FSR3 dispatch.',
        'signalSemaphore': 'Signal the GL->Vulkan timeline semaphore after the GL render pass.',
        'waitSemaphore': 'Block the GL thread until the Vulkan FSR3 pass signals completion.',
        'release': 'Free the shared memory object + VkImage. Idempotent.',
    },
    'src/main/java/com/framegeneration/hud/FSR3PerformanceHUD.java': {
        'render': 'Draw the HUD overlay (FPS, frame time, GPU time, FSR version, render scale).\n'
        ' * Call from the post-render event after the upscaled frame has been blitted.',
        'toggle': 'Show / hide the HUD.',
        'isVisible': 'True if the HUD is currently shown.',
    },
    'src/main/java/com/framegeneration/input/FSR3HotkeyManager.java': {
        'register': 'Register the hotkeys with Minecraft. Call from FMLClientSetupEvent.',
        'tick': 'Poll hotkey state and dispatch to the appropriate handler. Called per\n'
        ' * client tick.',
    },
    'src/main/java/com/framegeneration/util/MinecraftHelper.java': {
        'getMinecraft': 'Reflection-friendly Minecraft client accessor. Caches the Field lookup.',
        'getWindow': 'Reflection-friendly Window accessor.',
        'getMainWindowHandle': 'Win32 HWND of the Minecraft window, or 0 if not available.',
        'getRenderWidth/getRenderHeight': 'Minecraft render target dimensions, accounting for GUI scale.',
    },
    'src/main/java/com/framegeneration/util/RenderTargetHelper.java': {
        'getColorTextureId': 'Reflection-friendly color texture accessor on the current RenderTarget.',
        'getDepthTextureId': 'Reflection-friendly depth texture accessor on the current RenderTarget.',
    },
    'src/main/java/com/framegeneration/render/GLStateManager.java': {
        'push': 'Snapshot the current GL state onto the stack. Pairs with pop().',
        'pop': 'Restore the most recently pushed GL state. Must be paired with a prior push().',
        'validateNoLeaks': 'Assert that no GL resource is bound that would leak into Minecraft\n'
        ' * after pop(). Called on debug builds.',
    },
}


def add_method_javadoc(relpath: str, method_docs: dict) -> int:
    p = Path(relpath)
    if not p.exists():
        return 0
    raw = p.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    orig = text
    lines = text.splitlines(keepends=True)
    out = []
    added = 0
    i = 0
    while i < len(lines):
        line = lines[i]
        # 找 public 方法行
        m = re.match(r'^(\s*)public\s+(?:static\s+)?(?:final\s+)?(\S+(?:<[^>]+>)?(?:\[\])*)\s+(\w+)\s*\(', line)
        if m:
            indent, ret_type, method_name = m.group(1), m.group(2), m.group(3)
            # 检查是否已有 javadoc
            j = len(out) - 1
            while j >= 0 and out[j].strip() == '':
                j -= 1
            if j >= 0 and out[j].strip().endswith('*/'):
                out.append(line)
                i += 1
                continue
            # 找 doc
            doc = None
            if method_name in method_docs:
                doc = method_docs[method_name]
            else:
                # 处理合并的 key: 'foo/bar' -> 拆开检查
                for k, v in method_docs.items():
                    if method_name in k.split('/'):
                        doc = v
                        break
            if doc is None:
                out.append(line)
                i += 1
                continue
            # 插入 javadoc
            javadoc_lines = doc.strip().split('\n')
            out.append(f'{indent}/**\n')
            for jl in javadoc_lines:
                out.append(f'{indent} * {jl.strip()}\n')
            out.append(f'{indent} */\n')
            out.append(line)
            i += 1
            added += 1
            continue
        out.append(line)
        i += 1
    if added == 0:
        return 0
    new_text = ''.join(out)
    if nl == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    p.write_bytes(new_text.encode('utf-8'))
    return added


if __name__ == '__main__':
    total = 0
    files = 0
    for rel, docs in DOCS.items():
        n = add_method_javadoc(rel, docs)
        if n:
            total += n
            files += 1
            print(f'  {n:3d}  {rel}')
    print(f'\nTotal: {files} files, {total} method javadoc added')
