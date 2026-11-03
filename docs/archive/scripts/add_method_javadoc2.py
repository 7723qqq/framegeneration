#!/usr/bin/env python3
"""
Add concise English Javadoc to public methods in additional high-value Java files.
"""
import re
from pathlib import Path

DOCS = {
    'src/main/java/com/framegeneration/fsr3/FSR3CameraJitter.java': {
        'getInstance': 'Lazy singleton accessor. Caches the jitter state across frames.',
        'initialize': 'Bind to a render target size. Triggers a re-seed of the Halton sequence.\n'
        ' * Call once on resolution change.',
        'shutdown': 'Release any cached state. Idempotent.',
        'getRenderWidth/getRenderHeight': 'The render target size used to scale the jitter to pixel units.',
        'getCurrentJitterX/getCurrentJitterY': 'Camera jitter offset in NDC ([-0.5, 0.5] for the current frame).\n'
        ' * Multiply by the projection matrix to apply the offset.',
        'isInitialized': 'True after a successful initialize() call.',
        'getLastFrameId': 'Frame index used to compute the current jitter. Useful to detect frame\n'
        ' * wrapping (Halton is periodic with sampleCount).',
    },
    'src/main/java/com/framegeneration/fsr3/fallback/SmartFallbackManager.java': {
        'updatePerformance': 'Feed the most recent frame time in milliseconds. Called once per\n'
        ' * frame. Maintains a rolling counter of slow / fast frames and triggers\n'
        ' * a quality preset change when the configured thresholds are crossed.',
        'getPerformanceLevel': 'Current performance level (0 = Ultra Performance, MAX = Native).',
        'getDowngradeReason': 'Human-readable explanation of the most recent downgrade, empty if\n'
        ' * the active preset is at the user-requested level.',
        'getConsecutiveSlowFrames': 'Count of consecutive frames exceeding the slow-frame threshold.\n'
        ' * Reset to 0 when a fast frame is observed.',
        'getConsecutiveFastFrames': 'Count of consecutive frames below the slow-frame threshold.',
        'getLastDowngradeTime': 'Wall-clock millis of the most recent downgrade, or 0 if none.',
        'isEnabled': 'True if the fallback controller is active. When false, updatePerformance is a no-op.',
        'getMaxPerformanceLevel': 'Upper bound on the performance level (mirrors FSR3Constants).',
    },
    'src/main/java/com/framegeneration/gpu/GPUProfileManager.java': {
        'getInstance': 'Lazy singleton accessor.',
        'initializeOnRenderThread': 'Initialize the GPU profile (vendor, capability, device name).\n'
        ' * Must be called from the render thread, NOT the main thread.',
        'getActiveProfile': 'Return the cached active GPU profile. Returns null before initialization.',
        'setActiveProfile': 'Switch the active GPU profile. Fires a profile-changed event to subscribers.',
        'subscribe': 'Add a listener for profile-changed events. Returns a handle for unsubscribe().',
        'unsubscribe': 'Remove a previously subscribed listener by handle.',
    },
    'src/main/java/com/framegeneration/fsr3/FSR3ValidationSystem.java': {
        'validate': 'Run the full validation pass on the current FSR3 state. Returns a list of\n'
        ' * human-readable issues, empty if everything is healthy. Triggered by\n'
        ' * /fsr3 validate.',
        'validateParameter': 'Validate a single FSR3 dispatch parameter (e.g. sharpness range,\n'
        ' * render scale range, viewport dims). Returns null on success or a\n'
        ' * description of the issue.',
    },
    'src/main/java/com/framegeneration/fsr3/FSR3ErrorRecovery.java': {
        'attemptRecovery': 'Try to recover from the last error. Returns true if recovery succeeded\n'
        ' * and the caller may retry the operation.',
        'classifyError': 'Map a FFX error code to a RecoveryAction (RETRY / DEGRADE / RESET / ABORT).',
        'getLastError': 'Last recorded error context, or null if no error.',
        'reset': 'Drop the error state. Call after a successful operation that was a retry.',
    },
    'src/main/java/com/framegeneration/fsr3/FSR3DepthBufferManager.java': {
        'configure': 'Configure the depth buffer for FSR3 dispatch. Must be called once per context.',
        'updateResolution': 'Push the new depth buffer resolution to the native side. Call on window resize.',
        'getCurrentConfig': 'Active depth buffer config (near, far, reverse-Z, infinite-far).',
        'isValid': 'True if a valid depth buffer has been bound since the last configure() call.',
    },
    'src/main/java/com/framegeneration/fsr3/FSR3ReactiveMaskManager.java': {
        'update': 'Compute / refresh the reactive mask for the current frame. Called once per\n'
        ' * frame from the render thread.',
        'bind': 'Bind the reactive mask texture as input for the next FSR3 dispatch.',
        'unbind': 'Unbind the reactive mask. Subsequent dispatches will use an implicit "all opaque"\n'
        ' * mask.',
    },
    'src/main/java/com/framegeneration/fsr3/FSR3MotionVectorManager.java': {
        'update': 'Refresh the motion vector texture for the current frame.',
        'bind': 'Bind as FSR3 input.',
        'unbind': 'Unbind. Dispatches will use the previous frame as a reference (skip motion vectors).',
    },
    'src/main/java/com/framegeneration/fsr3/FSR3ShaderManager.java': {
        'reload': 'Recompile all FSR3 GLSL/SPIR-V pipelines. Call after a shader hot-reload or\n'
        ' * when the user changes a quality preset that uses different compute paths.',
        'getPipeline': 'Get the compiled VkPipeline for a named FSR3 pass (EASU / RCAS / upsampler / ...).',
        'warmUp': 'Pre-compile all pipelines. Reduces first-dispatch hitch on slow GPUs.',
    },
    'src/main/java/com/framegeneration/command/FSR3Commands.java': {
        'register': 'Register the /fsr3 command tree. Call from FMLClientSetupEvent.',
        'execute': 'Handle a /fsr3 subcommand invocation. Routes to the appropriate subsystem.',
    },
    'src/main/java/com/framegeneration/render/FSRRenderer.java': {
        'render': 'Top-level render entry. Called from the Minecraft render pipeline\n'
        ' * (via Mixin) once per frame. Performs the FSR3 dispatch and writes\n'
        ' * the upscaled frame to the swapchain attachment.',
        'setRenderScale': 'Override the auto-computed render scale. Clamped to the configured range.',
        'setQualityMode': 'Switch quality preset. Triggers a history reset.',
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
        m = re.match(r'^(\s*)public\s+(?:static\s+)?(?:final\s+)?(\S+(?:<[^>]+>)?(?:\[\])*)\s+(\w+)\s*\(', line)
        if m:
            indent, ret_type, method_name = m.group(1), m.group(2), m.group(3)
            j = len(out) - 1
            while j >= 0 and out[j].strip() == '':
                j -= 1
            if j >= 0 and out[j].strip().endswith('*/'):
                out.append(line)
                i += 1
                continue
            doc = None
            if method_name in method_docs:
                doc = method_docs[method_name]
            else:
                for k, v in method_docs.items():
                    if method_name in k.split('/'):
                        doc = v
                        break
            if doc is None:
                out.append(line)
                i += 1
                continue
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
