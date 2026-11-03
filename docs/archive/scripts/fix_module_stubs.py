#!/usr/bin/env python3
"""
Fix unclosed @brief/@details doxygen stubs left over from auto-generation,
replace with concise English class-level Javadoc.
"""
import re
from pathlib import Path

EXT = {'.java'}
SKIP = {'build', 'dist_native', 'amdsdk', 'external', 'fidelityfx-official', 'cmake_test'}

# (file path, replacement javadoc - English only)
REPLACEMENTS = {
    'src/main/java/com/framegeneration/fsr3/fallback/SmartFallbackManager.java':
        'Adaptive quality controller. Monitors per-frame GPU time and downgrades\n'
        ' * the active FSR quality preset (Quality -> Balanced -> Performance -> Ultra)\n'
        ' * when consecutive slow frames exceed the threshold, and upgrades back when\n'
        ' * fast frames are sustained. Cooldown prevents flapping.\n',
    'src/main/java/com/framegeneration/fsr3/sync/SyncManager.java':
        'Cross-API sync primitives. Tracks the active GL/Vulkan timeline semaphores\n'
        ' * and the swapchain lifecycle (create / resize / destroy).\n',
    'src/main/java/com/framegeneration/fsr3/ui/UICompositor.java':
        'UI overlay compositor: renders HUD / debug widgets on top of the upscaled\n'
        ' * frame using a dedicated FBO and alpha-blends into the swapchain image.\n',
    'src/main/java/com/framegeneration/fsr3/upscale/UpscaleManager.java':
        'Single entry point for the FSR upscale dispatch. Wraps the native\n'
        ' * FSR3Native.upscale() call with the current sharpness setting and\n'
        ' * exception handling.\n',
    'src/main/java/com/framegeneration/fsr3/debug/DebugVisualization.java':
        'Debug overlay toggles (motion vectors, depth, reactive mask, performance HUD).\n'
        ' * State is forwarded to the native side which renders the overlay.\n',
    'src/main/java/com/framegeneration/fsr3/performance/PerformanceMonitor.java':
        'Per-frame performance monitor: tracks FPS, frame time, GPU time, upscale time,\n'
        ' * and frame generation time. Exposes rolling averages for /fsr3 perf.\n',
    'src/main/java/com/framegeneration/fsr3/glstate/GLStateValidator.java':
        'GL state validator: snapshots GL state before / after FSR3 dispatch to detect\n'
        'leaks (unbound VAOs, FBOs, textures, programs) that could corrupt Minecraft\n'
        'rendering.\n',
    'src/main/java/com/framegeneration/fsr3/glstate/GLStateSnapshot.java':
        'Immutable snapshot of GL state (bindings, enables, viewport, scissors).\n'
        'Used by GLStateValidator and as a debugging aid for /fsr3 glstate.\n',
    'src/main/java/com/framegeneration/fsr3/matrix/MatrixManager.java':
        'Camera matrix tracking: current and previous view * projection matrices,\n'
        'pushed to the native side each frame for motion vector generation.\n',
    'src/main/java/com/framegeneration/fsr3/framegen/FrameGenerator.java':
        'Frame generation orchestrator. Coordinates the temporal frame interpolation\n'
        'pipeline: motion vectors + previous frame + current frame -> output frame.\n',
    'src/main/java/com/framegeneration/fsr3/fsr4/FSR4Pipeline.java':
        'FSR4 (AI) upscaler pipeline. Wraps the native FSR4 dispatch and provides\n'
        'a Java-side cache for per-context state (input/output textures, dims).\n',
    'src/main/java/com/framegeneration/fsr3/official/FidelityFXOfficialSDK.java':
        'Optional bridge to the official AMD FSR3 SDK (FFX SDK 3.1+). Used when the\n'
        'project is built with FFX_FSR3_OFFICIAL=1 to bypass the open-source impl.\n',
    'src/main/java/com/framegeneration/fsr3/official/FSR3OfficialFrameGen.java':
        'Official FSR3 frame generation entry point (AMD FFX SDK). Provides identical\n'
        'semantics to the open-source FrameGenerator but uses the SDK API.\n',
    'src/main/java/com/framegeneration/fsr3/context/FSR3ContextManager.java':
        'Single-source-of-truth for the global FSR3 context. Java side mirror of the\n'
        'native fsr3::FSR3ContextManager singleton.\n',
    'src/main/java/com/framegeneration/fsr3/backend/VulkanBackend.java':
        'Java-side facade for the native Vulkan backend. Mirrors the device handle and\n'
        'provides a clean API for the Java managers to query capability / reconfigure.\n',
    'src/main/java/com/framegeneration/fsr3/resource/ResourceManager.java':
        'Resource lifetime manager: VkBuffer, VkImage, and memory objects allocated\n'
        'by the FSR3 path. Tracks handles to free on context teardown.\n',
}


def fix_file(relpath: str, javadoc_body: str) -> bool:
    p = Path(relpath)
    if not p.exists():
        return False
    raw = p.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return False
    orig = text
    # 模式: /** \n * @brief XXX - yyy\n * @details ZZZ\npublic class XXX {
    # 替换为 /** \n * body\n */\npublic class XXX {
    pattern = re.compile(
        r'/\*\*\s*\n\s*\*\s*@brief\s+[^\n]*\n\s*\*\s*@details\s+[^\n]*\npublic\s+(class|interface|enum)\s+',
        re.MULTILINE
    )
    def repl(m):
        decl_type = m.group(1)
        return f'/**\n * {javadoc_body} */\npublic {decl_type} '
    new_text = pattern.sub(repl, text)
    if new_text == orig:
        return False
    if nl == '\r\n':
        new_text = new_text.replace('\r\n', '\n').replace('\n', '\r\n')
    p.write_bytes(new_text.encode('utf-8'))
    return True


if __name__ == '__main__':
    fixed = 0
    for rel, body in REPLACEMENTS.items():
        if fix_file(rel, body):
            fixed += 1
            print(f'  FIXED  {rel}')
    print(f'\nTotal: {fixed} stubs replaced')
