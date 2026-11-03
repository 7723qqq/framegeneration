#!/usr/bin/env python3
"""
Add concise English Javadoc to selected public static native methods in
FSR3Native.java. Only the most important lifecycle / dispatch / config
methods - not all 261 of them.
"""
import re
from pathlib import Path

# Mapping: (method signature prefix, javadoc)
NATIVE_DOCS = {
    'public static native long[] initializeVulkanBackend':
        'Create the Vulkan instance, physical + logical device, queues, and command pool.\n'
        ' * Must be called once before any FSR3 dispatch. Returns the new context handle or 0 on failure.\n',
    'public static native void shutdown':
        'Tear down the FSR3 native library. Releases all contexts, pipelines, and Vulkan resources.\n',
    'public static native void cleanupVulkanBackend':
        'Tear down only the Vulkan backend (instance, device, queues). Use when the render\n'
        ' * context is being recreated (e.g. window resize).\n',
    'public static native boolean waitDeviceIdle':
        'Block until the Vulkan device finishes all in-flight work. Returns true on success.\n',
    'public static native long createFSR3Context':
        'Create an FSR3 context bound to the given Vulkan device. The returned handle is\n'
        ' * used for all subsequent dispatch calls and is independent from the global config.\n',
    'public static native void destroyFSR3Context':
        'Destroy a previously created FSR3 context and release its GPU resources.\n',
    'public static native boolean dispatchFSR3':
        'Run one FSR3 upscale + optional frame generation step.\n'
        ' * @return true if the dispatch completed without error\n',
    'public static native boolean dispatchUpscale':
        'Run an upscale-only dispatch (no frame generation). Cheaper path for menus / loading screens.\n',
    'public static native void resetHistory':
        'Reset the temporal history (jitter accumulation, motion vector field). Call after a\n'
        ' * large camera cut or shader hot-reload to avoid ghosting.\n',
    'public static native void cleanup':
        'Reset FSR3 runtime state. Keeps the Vulkan backend alive.\n',
    'public static native void cleanupFSR3Native':
        'Full native cleanup including backend teardown. Called on game shutdown.\n',
    'public static native boolean dispatchFSR3WithReactive':
        'Run a dispatch with a reactive mask input (separates transparency / particles from\n'
        ' * the opaque pass to avoid ghosting on UI / glass).\n',
    'public static native void updateFSR3Context':
        'Advance the per-frame state on a specific context: frame index and camera jitter.\n',
    'public static native void updateFSR3ContextDimensions':
        'Update render / display dimensions for the global FSR3 context. Call on window resize.\n',
    'public static native boolean getJitterOffset':
        'Retrieve the (x, y) camera jitter offset for the given frame index. The output array\n'
        ' * must have length >= 2; values are written into outXY[0] and outXY[1].\n',
    'public static native void setSharpnessForContext':
        'Set the RCAS sharpness (0 = no sharpening, 1 = maximum) for a specific context.\n',
    'public static native float getSharpness':
        'Get the current sharpness setting.\n',
    'public static native void setFSRVersion':
        'Switch the active FSR backend (1 / 2 / 3 / 4). Triggers context re-init.\n',
    'public static native void setMVPMatrices':
        'Push the current view * projection matrices so the FSR3 motion vectors are\n'
        ' * generated from the right world-space transform.\n',
    'public static native void setPreviousMVPMatrices':
        'Push the previous-frame view * projection matrices (used for reprojection).\n',
    'public static native float[] getStats':
        'Get the latest performance stats (frame time, GPU time, upscale time, frame gen time).\n'
        ' * Returned as a flat float[]. See FSR3Constants for the field layout.\n',
    'public static native String getLastError':
        'Last error message from the native side, or empty string if none.\n',
    'public static native String getVersion':
        'Native library version string (for diagnostics only).\n',
    'public static native void setRenderScale':
        'Set the internal render scale (1.0 = native, 0.5 = half-res). Triggers pipeline rebuild.\n',
    'public static native boolean isFSR4Supported':
        'True if the current device supports FSR4 (FP8 / matrix cores) and the user enabled it.\n',
    'public static native long getWindowHandle':
        'Return the Win32 HWND for the Minecraft window, or 0 if not on Windows.\n',
    'public static native boolean initializeSwapChain':
        'Create a Vulkan swapchain bound to the given window. Returns true on success.\n',
    'public static native void recreateSwapChain':
        'Recreate the swapchain at the new size. Old swapchain is implicitly destroyed.\n',
    'public static native boolean recreateSwapChainWithResult':
        'Variant of recreateSwapChain that returns a boolean for the Java caller to react to.\n',
    'public static native void presentFrame':
        'Present the most-recently dispatched frame to the swapchain.\n',
    'public static native boolean isFeatureSupported':
        'True if the named feature is supported on the current GPU (FP8, BC, mesh shaders, ...).\n',
    'public static native boolean isFrameGenerationSupported':
        'True if the GPU + driver support frame generation (timeline semaphores + correct queue).\n',
    'public static native boolean isUpscaleSupported':
        'True if the GPU supports at least FSR2-class upscaling.\n',
    'public static native boolean isNativeLibraryLoaded':
        'True once the native library has been successfully loaded into the JVM.\n',
    'public static native boolean isInitialized':
        'True once initialize() has succeeded and a context handle is valid.\n',
    'public static native int getSupportedFSRVersions':
        'Bitmask of FSR versions the active device can run (see FSR3Constants for bits).\n',
    'public static native int getCurrentFSRVersion':
        'Currently active FSR version (1 / 2 / 3 / 4).\n',
    'public static native String getBackendName':
        'Human-readable name of the active backend (e.g. "Vulkan/OpenGL Interop").\n',
    'public static native String getFSR3Version':
        'FFX SDK version string for FSR3 (used in crash reports / about dialog).\n',
    'public static native String getNativeBuildInfo':
        'Build info (compiler, build time, hash) for support tickets.\n',
}


def add_native_javadoc(path: Path) -> int:
    raw = path.read_bytes()
    nl = '\r\n' if b'\r\n' in raw[:200] else '\n'
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        return 0
    lines = text.splitlines(keepends=True)
    out = []
    i = 0
    added = 0
    while i < len(lines):
        line = lines[i]
        # Check if next non-blank line is one of our targets
        s = line.strip()
        if s.startswith('public static native'):
            # Find the method signature start
            sig_match = re.match(r'^(\s*)(public static native \S+\s+\S+)\s*\(', s)
            if sig_match:
                sig_prefix = sig_match.group(2)  # e.g. "public static native long[] initializeVulkanBackend"
                # Use just the first part as key
                key = sig_prefix
                # Find longer signature by looking at continuation if needed
                if key in NATIVE_DOCS:
                    # Check if previous line is already a javadoc close
                    j = len(out) - 1
                    while j >= 0 and out[j].strip() == '':
                        j -= 1
                    if j >= 0 and out[j].strip().endswith('*/'):
                        # Already has javadoc
                        out.append(line)
                        i += 1
                        continue
                    # Insert javadoc
                    indent = sig_match.group(1)
                    javadoc_text = NATIVE_DOCS[key]
                    javadoc_lines = javadoc_text.strip().split('\n')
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
    path.write_bytes(new_text.encode('utf-8'))
    return added


if __name__ == '__main__':
    p = Path('src/main/java/com/framegeneration/fsr3/FSR3Native.java')
    n = add_native_javadoc(p)
    print(f'Added {n} javadoc blocks to FSR3Native.java')
