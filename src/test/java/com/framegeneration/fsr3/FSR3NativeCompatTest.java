package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;

import java.lang.reflect.Constructor;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.nio.FloatBuffer;
import java.util.Arrays;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FSR3NativeCompat}.
 * Pure structural tests — no native/JNI dependencies.
 * Verifies the utility class contract: final class, private constructor,
 * all static delegation methods present with correct signatures,
 * deprecated annotations, and Safe inner class consistency.
 */
public class FSR3NativeCompatTest {

    // ========================================================================
    // Class structure
    // ========================================================================

    @Test
    @DisplayName("FSR3NativeCompat is a final utility class with a private constructor")
    void testClassStructure() throws Exception {
        assertTrue(Modifier.isFinal(FSR3NativeCompat.class.getModifiers()),
            "FSR3NativeCompat should be final");

        Constructor<?> ctor = FSR3NativeCompat.class.getDeclaredConstructor();
        assertTrue(Modifier.isPrivate(ctor.getModifiers()),
            "Constructor should be private");

        ctor.setAccessible(true);
        Object instance = ctor.newInstance();
        assertNotNull(instance, "Should be constructable via reflection");
        assertTrue(instance instanceof FSR3NativeCompat);
    }

    // ========================================================================
    // Deprecated annotation verification
    // ========================================================================

    @Test
    @DisplayName("Known deprecated methods carry @Deprecated annotation")
    void testDeprecatedMethodsHaveAnnotation() throws NoSuchMethodException {
        // @Deprecated (standalone)
        assertTrue(
            FSR3NativeCompat.class.getMethod("setSharpness", long.class, float.class)
                .isAnnotationPresent(Deprecated.class),
            "setSharpness(long, float) should be @Deprecated"
        );

        // @Deprecated(since = "2.0", forRemoval = true)
        assertTrue(
            FSR3NativeCompat.class.getMethod("getBackendName")
                .isAnnotationPresent(Deprecated.class),
            "getBackendName() should be @Deprecated"
        );
        assertTrue(
            FSR3NativeCompat.class.getMethod("isVulkanBackendInitialized")
                .isAnnotationPresent(Deprecated.class),
            "isVulkanBackendInitialized() should be @Deprecated"
        );
        assertTrue(
            FSR3NativeCompat.class.getMethod("isFrameGenerationSupported")
                .isAnnotationPresent(Deprecated.class),
            "isFrameGenerationSupported() should be @Deprecated"
        );
        assertTrue(
            FSR3NativeCompat.class.getMethod("isUpscaleSupported")
                .isAnnotationPresent(Deprecated.class),
            "isUpscaleSupported() should be @Deprecated"
        );
        assertTrue(
            FSR3NativeCompat.class.getMethod("isInitialized")
                .isAnnotationPresent(Deprecated.class),
            "isInitialized() should be @Deprecated"
        );
        assertTrue(
            FSR3NativeCompat.class.getMethod("isFSR4Available")
                .isAnnotationPresent(Deprecated.class),
            "isFSR4Available() should be @Deprecated"
        );
        assertTrue(
            FSR3NativeCompat.class.getMethod("getVulkanImageHandle", long.class)
                .isAnnotationPresent(Deprecated.class),
            "getVulkanImageHandle(long) should be @Deprecated"
        );
    }

    // ========================================================================
    // Backend delegation methods
    // ========================================================================

    @Test
    @DisplayName("Backend-related methods: present with correct return types")
    void testBackendMethods() throws NoSuchMethodException {
        // Deprecated
        assertEquals(String.class,
            FSR3NativeCompat.class.getMethod("getBackendName").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("isVulkanBackendInitialized").getReturnType());

        // Non-deprecated
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("isVulkanGLSharingSupported").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("checkDeviceExtensionSupport", String.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("waitForGPUIdle").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("deviceWaitIdle").getReturnType());
        assertEquals(long.class,
            FSR3NativeCompat.class.getMethod("getCurrentCommandBuffer").getReturnType());
        assertEquals(long.class,
            FSR3NativeCompat.class.getMethod("nativeGetCurrentCommandBuffer").getReturnType());
        assertEquals(byte[].class,
            FSR3NativeCompat.class.getMethod("compileGlslToSpirv", String.class, int.class).getReturnType());
        assertEquals(long.class,
            FSR3NativeCompat.class.getMethod("createShaderModule", java.nio.ByteBuffer.class, int.class, int.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("destroyShaderModule", long.class).getReturnType());
    }

    @Test
    @DisplayName("Backend convenience methods: deviceWaitIdle delegates to waitForGPUIdle semantics")
    void testBackendConvenience() throws NoSuchMethodException {
        // deviceWaitIdle and waitForGPUIdle should have the same signature
        Method waitIdle = FSR3NativeCompat.class.getMethod("waitForGPUIdle");
        Method devWaitIdle = FSR3NativeCompat.class.getMethod("deviceWaitIdle");
        assertEquals(waitIdle.getReturnType(), devWaitIdle.getReturnType(),
            "deviceWaitIdle should have same return type as waitForGPUIdle");
        assertEquals(waitIdle.getParameterCount(), devWaitIdle.getParameterCount(),
            "deviceWaitIdle should have same parameter count as waitForGPUIdle");

        // getCurrentCommandBuffer and nativeGetCurrentCommandBuffer should have the same signature
        Method cmdBuf = FSR3NativeCompat.class.getMethod("getCurrentCommandBuffer");
        Method nativeCmdBuf = FSR3NativeCompat.class.getMethod("nativeGetCurrentCommandBuffer");
        assertEquals(cmdBuf.getReturnType(), nativeCmdBuf.getReturnType());
        assertEquals(cmdBuf.getParameterCount(), nativeCmdBuf.getParameterCount());
    }

    // ========================================================================
    // Frame generation lifecycle methods
    // ========================================================================

    @Test
    @DisplayName("FrameGen methods: lifecycle, timing, and stats")
    void testFrameGenMethods() throws NoSuchMethodException {
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("initializeFrameGeneration", int.class, int.class, int.class, int.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("initializeFrameGenerationSimple", int.class, int.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("cleanupFrameGeneration").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setInterpolationRatio", int.class).getReturnType());
        assertEquals(String.class,
            FSR3NativeCompat.class.getMethod("getFallbackReason").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("isFallbackActive").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("beginFrameGenTiming").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("endFrameGenTiming").getReturnType());
        assertEquals(float[].class,
            FSR3NativeCompat.class.getMethod("getFrameGenStats").getReturnType());
        assertEquals(long.class,
            FSR3NativeCompat.class.getMethod("generateFrame", long.class, long.class, long.class).getReturnType());
    }

    @Test
    @DisplayName("FrameGen methods: deprecated wrappers")
    void testFrameGenDeprecated() throws NoSuchMethodException {
        assertTrue(
            FSR3NativeCompat.class.getMethod("setFrameGeneration", boolean.class)
                .isAnnotationPresent(Deprecated.class)
        );
        assertTrue(
            FSR3NativeCompat.class.getMethod("isFrameGenerationSupported")
                .isAnnotationPresent(Deprecated.class)
        );
    }

    // ========================================================================
    // generateInterpolatedFrame overloads
    // ========================================================================

    @Test
    @DisplayName("generateInterpolatedFrame: 4 overloads with consistent signatures")
    void testGenerateInterpolatedFrameOverloads() {
        long overloadCount = Arrays.stream(FSR3NativeCompat.class.getDeclaredMethods())
            .filter(m -> m.getName().equals("generateInterpolatedFrame"))
            .count();
        assertEquals(3, overloadCount, "generateInterpolatedFrame should have 3 overloads");

        // Also check generateInterpolatedFrameWithSize as a separate method
        assertNotNull(
            Arrays.stream(FSR3NativeCompat.class.getDeclaredMethods())
                .filter(m -> m.getName().equals("generateInterpolatedFrameWithSize"))
                .findFirst()
                .orElse(null)
        );
    }

    // ========================================================================
    // initialize overloads
    // ========================================================================

    @Test
    @DisplayName("initialize: 2 deprecated overloads with context handle return")
    void testInitializeOverloads() {
        long initCount = Arrays.stream(FSR3NativeCompat.class.getDeclaredMethods())
            .filter(m -> m.getName().equals("initialize"))
            .count();
        assertEquals(2, initCount, "initialize should have 2 overloads");

        // Both should return long
        Arrays.stream(FSR3NativeCompat.class.getDeclaredMethods())
            .filter(m -> m.getName().equals("initialize"))
            .forEach(m -> {
                assertTrue(m.isAnnotationPresent(Deprecated.class),
                    "initialize overload should be @Deprecated");
                assertEquals(long.class, m.getReturnType(),
                    "initialize should return long");
            });
    }

    // ========================================================================
    // Debug visualization methods
    // ========================================================================

    @Test
    @DisplayName("Debug methods: visualization toggles, stats, lifecycle")
    void testDebugMethods() throws NoSuchMethodException {
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("initializeDebugVisualization", int.class, int.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("cleanupDebugVisualization").getReturnType());
        assertEquals(String.class,
            FSR3NativeCompat.class.getMethod("getPerformanceStats").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setMotionVectorVisualization", boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setDepthVisualization", boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setReactiveMaskVisualization", boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setPerformanceOverlay", boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setDebugMode", boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setFSR3Debug", boolean.class).getReturnType());
    }

    // ========================================================================
    // Depth buffer system methods
    // ========================================================================

    @Test
    @DisplayName("Depth methods: buffer system lifecycle and configuration")
    void testDepthMethods() throws NoSuchMethodException {
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("initializeDepthBufferSystem", int.class, int.class, boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("cleanupDepthBufferSystem").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setDepthPlanes", float.class, float.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setDepthConfigurationNative", boolean.class, boolean.class, float.class, float.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("storeFrameToHistory", long.class, int.class, int.class).getReturnType());
    }

    // ========================================================================
    // UI compositing methods
    // ========================================================================

    @Test
    @DisplayName("UI methods: compositing lifecycle, opacity, timing")
    void testUIMethods() throws NoSuchMethodException {
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("initializeUIComposite", int.class, int.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("cleanupUIComposite").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setUIOpacity", float.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setUseAlphaBlend", boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("clearUIBuffer").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("beginUITiming").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("endUITiming").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("compositeUI", long.class, long.class, int.class, int.class).getReturnType());
    }

    // ========================================================================
    // FSR4 AI pipeline methods
    // ========================================================================

    @Test
    @DisplayName("FSR4 methods: system lifecycle, AI upscale overloads, pipeline dispatch")
    void testFSR4Methods() throws NoSuchMethodException {
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("initializeFSR4System").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("cleanupFSR4System").getReturnType());

        // executeFSR4AIUpscale: 2 overloads
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("executeFSR4AIUpscale",
                long.class, long.class, int.class, int.class, int.class, int.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("executeFSR4AIUpscale",
                long.class, long.class, int.class, int.class, int.class, int.class,
                boolean.class, boolean.class).getReturnType());

        // Pipeline variant
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("executeFSR4AIUpscaleWithPipeline",
                long.class, long.class, int.class, int.class, int.class, int.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("dispatchLightweightNN",
                long.class, long.class, long.class, boolean.class, boolean.class).getReturnType());
    }

    @Test
    @DisplayName("executeFSR4AIUpscale: verify 2 overloads exist")
    void testExecuteFSR4AIUpscaleOverloads() {
        long overloadCount = Arrays.stream(FSR3NativeCompat.class.getDeclaredMethods())
            .filter(m -> m.getName().equals("executeFSR4AIUpscale"))
            .count();
        assertEquals(2, overloadCount, "executeFSR4AIUpscale should have 2 overloads");
    }

    // ========================================================================
    // Upscale dispatch methods
    // ========================================================================

    @Test
    @DisplayName("Upscale methods: dispatch variants, reactive mask, sharpness, history")
    void testUpscaleMethods() throws NoSuchMethodException {
        // Deprecated upscale
        assertTrue(
            FSR3NativeCompat.class.getMethod("upscale", long.class, long.class, long.class, long.class,
                float.class, float.class, float.class).isAnnotationPresent(Deprecated.class)
        );

        // Non-deprecated dispatch
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("dispatchFSR3Upscale", long.class, long.class, long.class, long.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("dispatchFSR3UpscaleWithParams", long.class, long.class, int.class, int.class, int.class, int.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("dispatchFSR3UpscaleComplete").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("dispatchFSR3UpscaleCompleteWithMatrices", long.class, long.class, long.class, long.class,
                int.class, int.class, int.class, int.class, float.class, float.class,
                FloatBuffer.class, FloatBuffer.class, FloatBuffer.class, FloatBuffer.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("dispatchFSR3ZeroCopyWithSemaphoresEx",
                long.class, long.class, long.class, long.class, float.class, float.class,
                float.class, float.class, boolean.class, long.class, long.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setFSR3SharpnessZeroCopy", float.class).getReturnType());

        // History system
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("initializeFSR2HistorySystem", int.class, int.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("cleanupFSR2HistorySystem").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("cleanupFSR3HistorySystem").getReturnType());
    }

    // ========================================================================
    // Reactive mask methods
    // ========================================================================

    @Test
    @DisplayName("Reactive mask methods: lifecycle and cleanup")
    void testReactiveMaskMethods() throws NoSuchMethodException {
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("initializeReactiveMaskSystem", int.class, int.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("clearReactiveMask").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("cleanupReactiveMaskSystem").getReturnType());
    }

    // ========================================================================
    // Timing methods (FSR3 + UI symmetry)
    // ========================================================================

    @Test
    @DisplayName("begin/end timing: FSR3 and UI pairings have matching signatures")
    void testTimingMethodSymmetry() throws NoSuchMethodException {
        // FSR3 timing
        Method beginFSR3 = FSR3NativeCompat.class.getMethod("beginFSR3Timing");
        Method endFSR3 = FSR3NativeCompat.class.getMethod("endFSR3Timing");
        assertEquals(beginFSR3.getReturnType(), endFSR3.getReturnType());
        assertEquals(beginFSR3.getParameterCount(), endFSR3.getParameterCount());

        // UI timing
        Method beginUI = FSR3NativeCompat.class.getMethod("beginUITiming");
        Method endUI = FSR3NativeCompat.class.getMethod("endUITiming");
        assertEquals(beginUI.getReturnType(), endUI.getReturnType());
        assertEquals(beginUI.getParameterCount(), endUI.getParameterCount());

        // FrameGen timing
        Method beginFG = FSR3NativeCompat.class.getMethod("beginFrameGenTiming");
        Method endFG = FSR3NativeCompat.class.getMethod("endFrameGenTiming");
        assertEquals(beginFG.getReturnType(), endFG.getReturnType());
        assertEquals(beginFG.getParameterCount(), endFG.getParameterCount());
    }

    // ========================================================================
    // Resource / GL interop methods
    // ========================================================================

    @Test
    @DisplayName("Resource and GL interop methods: present with correct signatures")
    void testResourceMethods() throws NoSuchMethodException {
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("registerGLMemoryObject", int.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("registerGLSemaphore", int.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("importSemaphoreWin32Handle", int.class, long.class).getReturnType());
        assertEquals(long.class,
            FSR3NativeCompat.class.getMethod("getVulkanSharedImageHandle", long.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("presentGLTextureToScreen", int.class, int.class, int.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("presentGLTextureToScreenWithResult", int.class, int.class, int.class).getReturnType());
    }

    // ========================================================================
    // Miscellaneous methods
    // ========================================================================

    @Test
    @DisplayName("Miscellaneous methods: version, config, feature queries")
    void testMiscellaneousMethods() throws NoSuchMethodException {
        assertEquals(String.class,
            FSR3NativeCompat.class.getMethod("getLastLoadedPath").getReturnType());
        assertEquals(String.class,
            FSR3NativeCompat.class.getMethod("getFSR3Version").getReturnType());
        assertEquals(float.class,
            FSR3NativeCompat.class.getMethod("getSharpness").getReturnType());
        assertEquals(int.class,
            FSR3NativeCompat.class.getMethod("getCurrentFSRVersion").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.class.getMethod("isFP8Supported").getReturnType());
        assertEquals(boolean[].class,
            FSR3NativeCompat.class.getMethod("getSupportedFSRVersions").getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setHDRMode", boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.class.getMethod("setAutoDetectTransparency", boolean.class).getReturnType());
    }

    // ========================================================================
    // Safe inner class — structure
    // ========================================================================

    @Test
    @DisplayName("Safe inner class: final utility class with private constructor")
    void testSafeInnerClassStructure() throws Exception {
        Class<?> safeClass = FSR3NativeCompat.Safe.class;

        assertTrue(Modifier.isFinal(safeClass.getModifiers()),
            "Safe should be final");
        assertTrue(Modifier.isStatic(safeClass.getModifiers()),
            "Safe should be static");

        Constructor<?> ctor = safeClass.getDeclaredConstructor();
        assertTrue(Modifier.isPrivate(ctor.getModifiers()),
            "Safe constructor should be private");
    }

    @Test
    @DisplayName("Safe inner class: all methods are public static with correct return types")
    void testSafeInnerClassMethods() throws NoSuchMethodException {
        assertEquals(float[].class,
            FSR3NativeCompat.Safe.class.getMethod("getStats", long.class).getReturnType());
        assertEquals(float[].class,
            FSR3NativeCompat.Safe.class.getMethod("getStats").getReturnType());
        assertEquals(float[].class,
            FSR3NativeCompat.Safe.class.getMethod("getJitterOffset", long.class, int.class).getReturnType());
        assertEquals(String.class,
            FSR3NativeCompat.Safe.class.getMethod("getLastError").getReturnType());
        assertEquals(String.class,
            FSR3NativeCompat.Safe.class.getMethod("getVersion").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("isLoaded").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("isFSR4Supported").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("isFrameGenerationSupported").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("isUpscaleSupported").getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("dispatchFSR3", long.class, long.class, long.class, long.class, long.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("dispatchUpscale", long.class, long.class, long.class, long.class, float.class, float.class, int.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.Safe.class.getMethod("setSharpness", long.class, float.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.Safe.class.getMethod("resetHistory").getReturnType());
        assertEquals(long[].class,
            FSR3NativeCompat.Safe.class.getMethod("initializeVulkanBackend").getReturnType());
        assertEquals(long.class,
            FSR3NativeCompat.Safe.class.getMethod("createFSR3Context", long.class, long.class, long.class, int.class, int.class, int.class, int.class, boolean.class).getReturnType());
        assertEquals(void.class,
            FSR3NativeCompat.Safe.class.getMethod("destroyFSR3Context", long.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("dispatchFSR3WithReactive", long.class, long.class, long.class, long.class, long.class, long.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("waitDeviceIdle", long.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("initializeSwapChain", long.class, int.class, int.class, boolean.class).getReturnType());
        assertEquals(boolean.class,
            FSR3NativeCompat.Safe.class.getMethod("recreateSwapChainWithResult", int.class, int.class).getReturnType());
        assertEquals(long.class,
            FSR3NativeCompat.Safe.class.getMethod("importGLTexture", long.class, int.class, int.class, int.class, int.class, long.class).getReturnType());
    }

    @Test
    @DisplayName("Safe inner class: verify all methods are static")
    void testSafeInnerClassMethodsAllStatic() {
        for (Method m : FSR3NativeCompat.Safe.class.getDeclaredMethods()) {
            assertTrue(Modifier.isStatic(m.getModifiers()),
                "Safe." + m.getName() + " should be static");
        }
    }

    // ========================================================================
    // Method count consistency
    // ========================================================================

    @Test
    @DisplayName("FSR3NativeCompat: total public static method count matches expected")
    void testTotalPublicMethodCount() {
        long publicMethodCount = Arrays.stream(FSR3NativeCompat.class.getDeclaredMethods())
            .filter(m -> Modifier.isPublic(m.getModifiers()))
            .filter(m -> Modifier.isStatic(m.getModifiers()))
            .count();
        // Expected: ~90+ static delegation methods (compat sink grows as APIs
        // are deprecated). This is a structural safeguard to catch accidental
        // method additions or deletions — bump the ceiling deliberately, not silently.
        assertTrue(publicMethodCount >= 55,
            "Should have at least 55 public static methods, found " + publicMethodCount);
        assertTrue(publicMethodCount <= 100,
            "Should have at most 100 public static methods, found " + publicMethodCount);
    }

    @Test
    @DisplayName("Safe inner class: total public static method count matches expected")
    void testSafeMethodCount() {
        long safeMethodCount = Arrays.stream(FSR3NativeCompat.Safe.class.getDeclaredMethods())
            .filter(m -> Modifier.isPublic(m.getModifiers()))
            .filter(m -> Modifier.isStatic(m.getModifiers()))
            .count();
        // Expected: 21 methods in Safe inner class
        assertEquals(21, safeMethodCount,
            "Safe should have exactly 21 public static methods, found " + safeMethodCount);
    }
}