#!/usr/bin/env python3
"""
Add concise English class-level Javadoc to key Java files.
Only inserts when the class declaration has no preceding Javadoc block.
"""
import re
from pathlib import Path

# (file path, javadoc text - English only, 1-3 lines)
DOCS = {
    'src/main/java/com/framegeneration/FSR3Mod.java':
        '/**\n'
        ' * Mod entry point. Wires up the FSR3 client proxy, native loader, config,\n'
        ' * and registers Mixins. FML lifecycle is handled here.\n'
        ' */\n',

    'src/main/java/com/framegeneration/command/FSR3Commands.java':
        '/**\n'
        ' * Client-side /fsr3 chat commands for runtime tuning and diagnostics.\n'
        ' * Registered in FSR3Mod on client startup.\n'
        ' */\n',

    'src/main/java/com/framegeneration/config/FSR3Config.java':
        '/**\n'
        ' * Mod configuration: enable flags, render scale, sharpness, quality mode,\n'
        ' * frame generation toggle. Backed by Forge config so it round-trips to disk.\n'
        ' */\n',

    'src/main/java/com/framegeneration/config/VideoSettingsIntegration.java':
        '/**\n'
        ' * Mirrors a subset of FSR3Config into Minecraft\'s Video Settings screen so\n'
        ' * users can toggle upscaling / frame generation without opening the mod menu.\n'
        ' */\n',

    'src/main/java/com/framegeneration/config/FSR3ConfigScreen.java':
        '/**\n'
        ' * Cloth Config / Forge config screen exposing every FSR3Config field with\n'
        ' * validation and live preview of render scale.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/FSR3Native.java':
        '/**\n'
        ' * JNI bridge to fsr_native.dll.\n'
        ' *\n'
        ' * Every public static native method maps 1:1 to a C entry point in\n'
        ' * src/main/cpp/fsr_jni_*.cpp. Java side only marshals arguments and forwards;\n'
        ' * no business logic here.\n'
        ' *\n'
        ' * Thread-safety: native side serializes GPU work; Java methods may be called\n'
        ' * from any thread but callers are responsible for ordering via the Java\n'
        ' * managers (FSR3ContextManager, FrameGenerator, etc.).\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/FSR3Context.java':
        '/**\n'
        ' * Java-side FSR3 context handle backed by a native FfxFsr3Context. Owns the\n'
        ' * config (render/display size, sharpness, quality, HDR) and is the single\n'
        ' * source of truth for dispatch parameters.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/FSR3Manager.java':
        '/**\n'
        ' * Singleton that owns the FSR3Context and runs the upscale pipeline per\n'
        ' * frame. Coordinates with the FSR3RenderCoordinator for stage tracking.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/FSR4Manager.java':
        '/**\n'
        ' * Manages FSR4 (AI upscaler) when the device supports it. Falls back to\n'
        ' * FSR3 via the SmartFallbackManager when FP8 / matrix cores are unavailable.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/FSR3FrameGeneration.java':
        '/**\n'
        ' * Frame generation entry point: receives current + previous frame textures\n'
        ' * and produces an interpolated intermediate frame. Wraps the native\n'
        ' * FrameGenerator.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/FSRUnifiedManager.java':
        '/**\n'
        ' * Single facade selecting between FSR1 / FSR2 / FSR3 / FSR4 at runtime based\n'
        ' * on device capability and user preference.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/HybridFSR4Manager.java':
        '/**\n'
        ' * Hybrid FSR4 pipeline: ML inference (when available) + algorithmic fallback\n'
        ' * inside the same FfxFsr3Context, so callers see a single dispatch path.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/EnhancedSemaphoreManager.java':
        '/**\n'
        ' * Manages Vulkan timeline semaphores / Win32 handles used for zero-copy\n'
        ' * synchronization between the GL render thread and the FSR3 native pipeline.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/FSR3Diagnostics.java':
        '/**\n'
        ' * One-shot diagnostic dump (init stage, degradation level, frame counters,\n'
        ' * last error) logged to the FSR3 logger. Invoked from /fsr3 diag.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/interop/GLInterop.java':
        '/**\n'
        ' * OpenGL <-> Vulkan interop primitives: texture handle conversion,\n'
        ' * memory object import, semaphore signalling.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/resource/ShaderResourceLoader.java':
        '/**\n'
        ' * Loads and caches compiled FSR3 / FSR4 compute pipelines and their\n'
        ' * descriptor sets. Resource key is the pipeline name + config hash.\n'
        ' */\n',

    'src/main/java/com/framegeneration/fsr3/resource/SharedResourceManager.java':
        '/**\n'
        ' * Owns the lifetime of GL textures, VkImages, and memory objects that are\n'
        ' * shared between the Minecraft render thread and the native FSR3 pipeline.\n'
        ' */\n',

    'src/main/java/com/framegeneration/mixin/MixinGameRenderer.java':
        '/**\n'
        ' * Mixin into Minecraft\'s GameRenderer. Hooks the render + end-of-frame\n'
        ' * callbacks to drive FSR3 dispatch and frame generation.\n'
        ' */\n',
}


def add_javadoc(relpath: str, javadoc: str) -> bool:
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
    class_line_idx = -1
    for i, l in enumerate(lines):
        s = l.strip()
        if re.match(r'^(public\s+)?(class|interface|enum)\s+', s):
            class_line_idx = i
            break
    if class_line_idx == -1:
        return False
    j = class_line_idx - 1
    while j >= 0 and lines[j].strip() == '':
        j -= 1
    if j >= 0 and lines[j].strip().endswith('*/'):
        return False
    javadoc_lines = javadoc.split('\n')
    javadoc_with_nl = [(l + nl) for l in javadoc_lines if l]
    indent = re.match(r'^(\s*)', lines[class_line_idx]).group(1)
    new_javadoc = [indent + l for l in javadoc_with_nl]
    new_lines = lines[:class_line_idx] + new_javadoc + lines[class_line_idx:]
    new_text = ''.join(new_lines)
    if new_text == text:
        return False
    p.write_bytes(new_text.encode('utf-8'))
    return True


if __name__ == '__main__':
    added = 0
    for rel, doc in DOCS.items():
        if add_javadoc(rel, doc):
            added += 1
            print(f'  OK  {rel}')
    print(f'\nTotal: {added} javadoc blocks added')
