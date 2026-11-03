#!/usr/bin/env python3
"""Extract Safe inner class and deprecated methods from FSR3Native.java."""
import re

SRC = "src/main/java/com/framegeneration/fsr3"

# Read FSR3Native.java
with open(f"{SRC}/FSR3Native.java", "r", encoding="utf-8") as f:
    content = f.read()

lines = content.split("\n")

# Find Safe class boundaries (line numbers in file)
safe_start = None
safe_end = None
dep_start = None
dep_end = None

for i, line in enumerate(lines):
    stripped = line.strip()
    if stripped == "public static class Safe {" and safe_start is None:
        safe_start = i
    if safe_start is not None and safe_end is None:
        if i > safe_start and re.match(r"^    }$", line):
            safe_end = i
            break

# Find deprecated block: lines 1864-2307 (0-indexed: 1863-2306)
for i, line in enumerate(lines):
    if i < 1863:
        continue
    if i > 2310:
        break
    stripped = line.strip()
    if "// DEPRECATED" in stripped and dep_start is None:
        dep_start = i
    if dep_start is not None and dep_end is None:
        if i > dep_start and stripped == "}" and i > 2100:
            # This is the end of the last deprecated method
            # Actually find the real end of deprecated section (line before Safe)
            if safe_start is not None:
                dep_end = safe_start - 1
            break

print(f"Safe class: lines {safe_start+1}-{safe_end+1}")
print(f"Deprecated block: lines {dep_start+1}-{dep_end+1}")

# Extract Safe class body (without the class declaration line)
safe_body_lines = []
for i in range(safe_start + 1, safe_end):
    line = lines[i]
    # Remove one level of indentation
    if line.startswith("        "):
        safe_body_lines.append(line[4:])
    elif line.strip() == "":
        safe_body_lines.append("")
    else:
        safe_body_lines.append(line)

# Get package name
pkg_line = lines[0]

# Build SafeNative.java
safe_class = f"""{pkg_line}

import com.framegeneration.fsr3.FSR3Native;

/**
 * Safe wrapper around {@link FSR3Native} native methods.
 * All methods catch {@link UnsatisfiedLinkError} and return safe defaults.
 *
 * <p>Extracted from FSR3Native.Safe inner class (was 376 lines).
 * Backward compatible: {@code FSR3Native.Safe} delegates here.</p>
 */
public class SafeNative {{
{chr(10).join(safe_body_lines)}
}}
"""

with open(f"{SRC}/SafeNative.java", "w", encoding="utf-8") as f:
    f.write(safe_class)
print(f"Written SafeNative.java ({len(safe_class)} bytes)")

# Build FSR3NativeCompat.java for deprecated block
dep_body_lines = []
for i in range(dep_start, dep_end + 1):
    dep_body_lines.append(lines[i])

# Extract just the method bodies (skip the section header)
compat_body = []
in_header = True
for line in dep_body_lines:
    stripped = line.strip()
    if in_header and (stripped.startswith("@Deprecated") or stripped.startswith("public static")):
        in_header = False
    if not in_header:
        compat_body.append(line)

compat_class = f"""{pkg_line}

import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.backend.VulkanBackend;
import com.framegeneration.fsr3.framegen.FrameGenerator;
import com.framegeneration.fsr3.ui.UICompositor;
import com.framegeneration.fsr3.upscale.UpscaleManager;

/**
 * Deprecated convenience methods from FSR3Native, extracted 2026-07.
 * All methods delegate to {@link FSR3Native} facade classes.
 *
 * <p>Extracted from FSR3Native (was ~443 lines of deprecated methods).
 * Backward compatible: public static delegation is preserved.</p>
 *
 * @deprecated Use facade classes directly (FSR3Native.BackendFacade, etc.)
 */
@Deprecated
public class FSR3NativeCompat {{
{chr(10).join(compat_body)}
}}
"""

with open(f"{SRC}/FSR3NativeCompat.java", "w", encoding="utf-8") as f:
    f.write(compat_class)
print(f"Written FSR3NativeCompat.java ({len(compat_class)} bytes)")

# Now replace in FSR3Native.java:
# 1. Replace Safe inner class with delegation
safe_class_decl_line = lines[safe_start]
indent = "    "
safe_replacement = f"""{indent}/**
{indent} * Safe error-tolerant wrappers around native methods.
{indent} * @deprecated Use {@link SafeNative} directly for new code.
{indent} */
{indent}@Deprecated
{indent}public static final class Safe {{
{indent}    public static float[] getStats(long contextHandle) {{ return SafeNative.getStats(contextHandle); }}
{indent}    public static float[] getStats() {{ return SafeNative.getStats(); }}
{indent}    public static float[] getJitterOffset(long contextHandle, int frameIndex) {{ return SafeNative.getJitterOffset(contextHandle, frameIndex); }}
{indent}    public static String getLastError() {{ return SafeNative.getLastError(); }}
{indent}    public static String getVersion() {{ return SafeNative.getVersion(); }}
{indent}    public static boolean isNativeLibraryLoaded() {{ return SafeNative.isNativeLibraryLoaded(); }}
{indent}    public static boolean isInitialized() {{ return SafeNative.isInitialized(); }}
{indent}    public static boolean isFrameGenerationSupported() {{ return SafeNative.isFrameGenerationSupported(); }}
{indent}    public static boolean isUpscaleSupported() {{ return SafeNative.isUpscaleSupported(); }}
{indent}    public static boolean isFSR4Supported() {{ return SafeNative.isFSR4Supported(); }}
{indent}    public static boolean isFallbackActive() {{ return SafeNative.isFallbackActive(); }}
{indent}    public static int[] getSupportedFSRVersions() {{ return SafeNative.getSupportedFSRVersions(); }}
{indent}    public static String getFallbackReason() {{ return SafeNative.getFallbackReason(); }}
{indent}    public static boolean dispatchFSR3(long context, long color, long depth,
{indent}            long motion, long reactive, long output, int w, int h, float jx, float jy, float s) {{
{indent}        return SafeNative.dispatchFSR3(context, color, depth, motion, reactive, output, w, h, jx, jy, s);
{indent}    }}
{indent}    public static boolean dispatchFSR3WithReactive(long context, long color, long depth,
{indent}            long motion, long reactive, long output) {{
{indent}        return SafeNative.dispatchFSR3WithReactive(context, color, depth, motion, reactive, output);
{indent}    }}
{indent}    public static boolean waitDeviceIdle(long device) {{ return SafeNative.waitDeviceIdle(device); }}
{indent}    public static boolean initializeSwapChain(long window, int w, int h, boolean vsync) {{
{indent}        return SafeNative.initializeSwapChain(window, w, h, vsync);
{indent}    }}
{indent}    public static boolean recreateSwapChainWithResult(int w, int h) {{ return SafeNative.recreateSwapChainWithResult(w, h); }}
{indent}    public static long importGLTexture(long ctx, int tex, int w, int h, int fmt, long handle) {{
{indent}        return SafeNative.importGLTexture(ctx, tex, w, h, fmt, handle);
{indent}    }}
{indent}}}"""

new_lines = lines[:safe_start] + safe_replacement.split("\n") + lines[safe_end + 1:]

# 2. Replace deprecated section with delegation comment
dep_replacement = f"""    /**
     * @deprecated Use facade classes directly or see {@link FSR3NativeCompat}.
     */
    // All deprecated methods moved to FSR3NativeCompat.java"""

# Find where deprecated section actually ends (line before Safe start)
real_dep_end = None
for i in range(len(new_lines) - 1, -1, -1):
    if "// All deprecated methods moved" in new_lines[i]:
        real_dep_end = i
        break

if real_dep_end is None:
    # Find the deprecated header line position in new_lines
    for i, line in enumerate(new_lines):
        if "// DEPRECATED" in line:
            dep_repl_start = i
            break
    # Find the next "public static class Safe" or similar
    for i in range(dep_repl_start, len(new_lines)):
        if "public static final class Safe" in new_lines[i] or "public static class Safe" in new_lines[i]:
            new_lines = new_lines[:dep_repl_start] + dep_replacement.split("\n") + new_lines[i:]
            break

with open(f"{SRC}/FSR3Native.java", "w", encoding="utf-8") as f:
    f.write("\n".join(new_lines))

new_count = len(new_lines)
print(f"FSR3Native.java: {len(lines)} -> {new_count} lines (-{len(lines) - new_count})")
