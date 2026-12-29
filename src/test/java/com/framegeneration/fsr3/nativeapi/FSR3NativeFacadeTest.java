package com.framegeneration.fsr3.nativeapi;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;

import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.Set;
import java.util.HashSet;
import java.util.Arrays;
import java.util.stream.Collectors;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Structure tests for the 12 native API facade classes in the
 * {@code com.framegeneration.fsr3.nativeapi} package.
 *
 * <p>These facades were extracted from the inner classes of {@link com.framegeneration.fsr3.FSR3Native}
 * (BackendFacade, ContextFacade, etc.). Each facade delegates to a real backend manager
 * and contains NO native method declarations. This test validates the structural contract
 * of every facade: existence, finality, method signatures, and consistency across the set.</p>
 *
 * <p>No native library loading required — all tests are pure reflection-based introspection.</p>
 */
public class FSR3NativeFacadeTest {

    private static final Set<String> ALL_FACADE_NAMES = Set.of(
        "NativeBackend", "NativeContext", "NativeDebug", "NativeDepth",
        "NativeFrameGen", "NativeFSR4", "NativeGL", "NativeMatrix",
        "NativeResource", "NativeSync", "NativeUI", "NativeUpscale"
    );

    // ========================================================================
    // Case 1: All 12 facades exist and are loadable
    // ========================================================================

    @Test
    @DisplayName("All 12 Native* facade classes exist in the nativeapi package")
    void testAllFacadesExist() {
        String pkg = "com.framegeneration.fsr3.nativeapi";
        for (String className : ALL_FACADE_NAMES) {
            String fqcn = pkg + "." + className;
            try {
                Class<?> clazz = Class.forName(fqcn);
                assertNotNull(clazz, className + " should be loadable");
            } catch (ClassNotFoundException e) {
                fail("Facade class not found: " + fqcn);
            }
        }
    }

    // ========================================================================
    // Case 2: Every facade is declared final
    // ========================================================================

    @Test
    @DisplayName("Every Native* facade is a final class")
    void testAllFacadesAreFinal() throws ClassNotFoundException {
        String pkg = "com.framegeneration.fsr3.nativeapi";
        for (String className : ALL_FACADE_NAMES) {
            Class<?> clazz = Class.forName(pkg + "." + className);
            assertTrue(Modifier.isFinal(clazz.getModifiers()),
                className + " should be final");
        }
    }

    // ========================================================================
    // Case 3: No facade declares native methods (pure delegation)
    // ========================================================================

    @Test
    @DisplayName("No Native* facade declares native methods — they are pure Java delegation")
    void testNoFacadeHasNativeMethods() throws ClassNotFoundException {
        String pkg = "com.framegeneration.fsr3.nativeapi";
        for (String className : ALL_FACADE_NAMES) {
            Class<?> clazz = Class.forName(pkg + "." + className);
            for (Method m : clazz.getDeclaredMethods()) {
                assertFalse(Modifier.isNative(m.getModifiers()),
                    className + "." + m.getName() + " should not be native");
            }
        }
    }

    // ========================================================================
    // Case 4: NativeBackend — key methods present
    // ========================================================================

    @Test
    @DisplayName("NativeBackend: core lifecycle and device methods")
    void testNativeBackendMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeBackend");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("initialize"), "should have initialize()");
        assertTrue(methodNames.contains("shutdown"), "should have shutdown()");
        assertTrue(methodNames.contains("isInitialized"), "should have isInitialized()");
        assertTrue(methodNames.contains("getDevice"), "should have getDevice()");
        assertTrue(methodNames.contains("getPhysicalDevice"), "should have getPhysicalDevice()");
        assertTrue(methodNames.contains("getBackendName"), "should have getBackendName()");
        assertTrue(methodNames.contains("isGLSharingSupported"), "should have isGLSharingSupported()");
        assertTrue(methodNames.contains("checkExtensionSupport"), "should have checkExtensionSupport()");
        assertTrue(methodNames.contains("isFeatureSupported"), "should have isFeatureSupported()");
        assertTrue(methodNames.contains("waitForGPUIdle"), "should have waitForGPUIdle()");
        assertTrue(methodNames.contains("getCurrentCommandBuffer"), "should have getCurrentCommandBuffer()");
        assertTrue(methodNames.contains("createShaderModule"), "should have createShaderModule()");
        assertTrue(methodNames.contains("destroyShaderModule"), "should have destroyShaderModule()");
        assertTrue(methodNames.contains("compileGlslToSpirv"), "should have compileGlslToSpirv()");
        assertTrue(methodNames.contains("getBuildInfo"), "should have getBuildInfo()");
        assertTrue(methodNames.contains("getLastError"), "should have getLastError()");
        assertTrue(methodNames.contains("cleanup"), "should have cleanup(long device)");

        assertEquals(17, methodNames.size(), "NativeBackend should have 17 public methods");
    }

    // ========================================================================
    // Case 5: NativeContext — key lifecycle and state methods
    // ========================================================================

    @Test
    @DisplayName("NativeContext: context lifecycle, resolution, and stats")
    void testNativeContextMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeContext");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("createContext"), "should have createContext()");
        assertTrue(methodNames.contains("destroyContext"), "should have destroyContext()");
        assertTrue(methodNames.contains("getCurrentContext"), "should have getCurrentContext()");
        assertTrue(methodNames.contains("isContextInitialized"), "should have isContextInitialized()");
        assertTrue(methodNames.contains("updateContext"), "should have updateContext()");
        assertTrue(methodNames.contains("getJitterOffset"), "should have getJitterOffset()");
        assertTrue(methodNames.contains("updateResolution"), "should have updateResolution()");
        assertTrue(methodNames.contains("setSharpness"), "should have setSharpness()");
        assertTrue(methodNames.contains("getSharpness"), "should have getSharpness()");
        assertTrue(methodNames.contains("resetHistory"), "should have resetHistory()");
        assertTrue(methodNames.contains("shutdown"), "should have shutdown()");
        assertTrue(methodNames.contains("getVersion"), "should have getVersion()");
        assertTrue(methodNames.contains("getStats"), "should have getStats()");

        // getStats is overloaded — 2 variants
        long statsCount = Arrays.stream(clazz.getDeclaredMethods())
            .filter(m -> m.getName().equals("getStats"))
            .count();
        assertTrue(statsCount >= 1, "should have at least one getStats variant");

        // destroyContext is overloaded — 2 variants
        long destroyCount = Arrays.stream(clazz.getDeclaredMethods())
            .filter(m -> m.getName().equals("destroyContext"))
            .count();
        assertEquals(2, destroyCount, "destroyContext should have 2 overloads");
    }

    // ========================================================================
    // Case 6: NativeDebug — visualization toggle methods
    // ========================================================================

    @Test
    @DisplayName("NativeDebug: visualization toggles and stats")
    void testNativeDebugMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeDebug");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("initialize"), "should have initialize()");
        assertTrue(methodNames.contains("cleanup"), "should have cleanup()");
        assertTrue(methodNames.contains("setMotionVectorVisualization"));
        assertTrue(methodNames.contains("setDepthVisualization"));
        assertTrue(methodNames.contains("setReactiveMaskVisualization"));
        assertTrue(methodNames.contains("setPerformanceOverlay"));
        assertTrue(methodNames.contains("setDebugMode"));
        assertTrue(methodNames.contains("setFSR3Debug"));
        assertTrue(methodNames.contains("getPerformanceStats"));

        assertEquals(9, methodNames.size(), "NativeDebug should have 9 public methods");
    }

    // ========================================================================
    // Case 7: NativeDepth — state fields and configuration
    // ========================================================================

    @Test
    @DisplayName("NativeDepth: depth buffer configuration and state queries")
    void testNativeDepthMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeDepth");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("initialize"), "should have initialize()");
        assertTrue(methodNames.contains("cleanup"), "should have cleanup()");
        assertTrue(methodNames.contains("setDepthPlanes"), "should have setDepthPlanes()");
        assertTrue(methodNames.contains("setDepthConfiguration"), "should have setDepthConfiguration()");
        assertTrue(methodNames.contains("setDepthVisualization"), "should have setDepthVisualization()");
        assertTrue(methodNames.contains("storeFrameToHistory"), "should have storeFrameToHistory()");
        assertTrue(methodNames.contains("isInitialized"), "should have isInitialized()");
        assertTrue(methodNames.contains("isDepthInverted"), "should have isDepthInverted()");
        assertTrue(methodNames.contains("isDepthInfinite"), "should have isDepthInfinite()");
        assertTrue(methodNames.contains("getNearPlane"), "should have getNearPlane()");
        assertTrue(methodNames.contains("getFarPlane"), "should have getFarPlane()");

        assertEquals(11, methodNames.size(), "NativeDepth should have 11 public methods");
    }

    // ========================================================================
    // Case 8: NativeFrameGen — frame generation lifecycle
    // ========================================================================

    @Test
    @DisplayName("NativeFrameGen: lifecycle, enabled state, interpolation, stats")
    void testNativeFrameGenMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeFrameGen");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("initialize"), "should have initialize()");
        assertTrue(methodNames.contains("initializeSimple"), "should have initializeSimple()");
        assertTrue(methodNames.contains("cleanup"), "should have cleanup()");
        assertTrue(methodNames.contains("setEnabled"), "should have setEnabled()");
        assertTrue(methodNames.contains("isEnabled"), "should have isEnabled()");
        assertTrue(methodNames.contains("setInterpolationRatio"), "should have setInterpolationRatio()");
        assertTrue(methodNames.contains("getInterpolationRatio"), "should have getInterpolationRatio()");
        assertTrue(methodNames.contains("isSupported"), "should have isSupported()");
        assertTrue(methodNames.contains("isFallbackActive"), "should have isFallbackActive()");
        assertTrue(methodNames.contains("getFallbackReason"), "should have getFallbackReason()");
        assertTrue(methodNames.contains("generateFrame"), "should have generateFrame()");
        assertTrue(methodNames.contains("beginTiming"), "should have beginTiming()");
        assertTrue(methodNames.contains("endTiming"), "should have endTiming()");
        assertTrue(methodNames.contains("getStats"), "should have getStats()");

        assertEquals(14, methodNames.size(), "NativeFrameGen should have 14 public methods");
    }

    // ========================================================================
    // Case 9: NativeFSR4 — FSR4 AI pipeline methods
    // ========================================================================

    @Test
    @DisplayName("NativeFSR4: system lifecycle, AI upscale, lightweight NN pipeline")
    void testNativeFSR4Methods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeFSR4");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("initializeSystem"), "should have initializeSystem()");
        assertTrue(methodNames.contains("cleanupSystem"), "should have cleanupSystem()");
        assertTrue(methodNames.contains("isSupported"), "should have isSupported()");
        assertTrue(methodNames.contains("isAvailable"), "should have isAvailable()");
        assertTrue(methodNames.contains("initialize"), "should have initialize()");
        assertTrue(methodNames.contains("cleanup"), "should have cleanup()");
        assertTrue(methodNames.contains("executeAIUpscale"), "should have executeAIUpscale()");
        assertTrue(methodNames.contains("dispatchPipeline"), "should have dispatchPipeline()");
        assertTrue(methodNames.contains("createLightweightNNPipeline"));
        assertTrue(methodNames.contains("dispatchLightweightNN"));
        assertTrue(methodNames.contains("destroyLightweightNNPipeline"));
        assertTrue(methodNames.contains("blendOutputs"), "should have blendOutputs()");
        assertTrue(methodNames.contains("initializeZeroCopy"), "should have initializeZeroCopy()");
        assertTrue(methodNames.contains("cleanupZeroCopy"), "should have cleanupZeroCopy()");
        assertTrue(methodNames.contains("dispatchZeroCopy"), "should have dispatchZeroCopy()");

        long aiUpscaleOverloads = Arrays.stream(clazz.getDeclaredMethods())
            .filter(m -> m.getName().equals("executeAIUpscale"))
            .count();
        assertEquals(2, aiUpscaleOverloads, "NativeFSR4 should expose basic and complete AI dispatch");
        assertEquals(15, methodNames.size(), "NativeFSR4 should have 15 public methods");
    }

    // ========================================================================
    // Case 10: NativeGL — GL-Vulkan interop methods
    // ========================================================================

    @Test
    @DisplayName("NativeGL: texture import/release, semaphore, fence, sharing")
    void testNativeGLMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeGL");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("importTexture"), "should have importTexture() — 2 overloads");
        assertTrue(methodNames.contains("releaseTexture"), "should have releaseTexture()");
        assertTrue(methodNames.contains("presentToScreen"), "should have presentToScreen()");
        assertTrue(methodNames.contains("presentToScreenWithResult"));
        assertTrue(methodNames.contains("registerMemoryObject"));
        assertTrue(methodNames.contains("registerSemaphore"));
        assertTrue(methodNames.contains("importSemaphore"));
        assertTrue(methodNames.contains("createGLFence"));
        assertTrue(methodNames.contains("destroyGLFence"));
        assertTrue(methodNames.contains("waitForFence"));
        assertTrue(methodNames.contains("isSharingSupported"));

        // importTexture has 2 overloads
        long importCount = Arrays.stream(clazz.getDeclaredMethods())
            .filter(m -> m.getName().equals("importTexture"))
            .count();
        assertEquals(2, importCount, "importTexture should have 2 overloads");

        // presentToScreen has 2 overloads
        long presentCount = Arrays.stream(clazz.getDeclaredMethods())
            .filter(m -> m.getName().equals("presentToScreen") || m.getName().equals("presentToScreenWithResult"))
            .count();
        assertEquals(2, presentCount, "presentToScreen + presentToScreenWithResult = 2");
    }

    // ========================================================================
    // Case 11: NativeMatrix — view/projection matrix accessors
    // ========================================================================

    @Test
    @DisplayName("NativeMatrix: getter/setter symmetry for view and projection matrices")
    void testNativeMatrixMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeMatrix");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("setCurrentViewMatrix"));
        assertTrue(methodNames.contains("setCurrentProjectionMatrix"));
        assertTrue(methodNames.contains("setPreviousViewMatrix"));
        assertTrue(methodNames.contains("setPreviousProjectionMatrix"));
        assertTrue(methodNames.contains("getCurrentViewMatrix"));
        assertTrue(methodNames.contains("getCurrentProjectionMatrix"));
        assertTrue(methodNames.contains("getPreviousViewMatrix"));
        assertTrue(methodNames.contains("getPreviousProjectionMatrix"));

        assertEquals(8, methodNames.size(), "NativeMatrix should have 8 methods (4 setters + 4 getters)");

        // Verify symmetry: every setter has a corresponding getter
        Set<String> setters = methodNames.stream()
            .filter(m -> m.startsWith("set"))
            .collect(Collectors.toSet());
        Set<String> expectedGetters = setters.stream()
            .map(s -> "get" + s.substring(3))
            .collect(Collectors.toSet());
        for (String expectedGetter : expectedGetters) {
            assertTrue(methodNames.contains(expectedGetter),
                "should have getter " + expectedGetter + " for setter");
        }
    }

    // ========================================================================
    // Case 12: NativeResource — shared image/semaphore and shader helpers
    // ========================================================================

    @Test
    @DisplayName("NativeResource: shared images, semaphores, and shader module methods")
    void testNativeResourceMethods() throws ReflectiveOperationException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeResource");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("createSharedImage"));
        assertTrue(methodNames.contains("destroySharedImage"));
        assertTrue(methodNames.contains("getSharedImageHandle"));
        assertTrue(methodNames.contains("getSharedImageSize"));
        assertEquals(long.class, clazz.getMethod("getSharedImageSize", long.class).getReturnType(),
            "Shared image size must be the native allocation size in bytes");
        assertTrue(methodNames.contains("getVulkanImageHandle"));
        assertTrue(methodNames.contains("createSharedSemaphore"));
        assertTrue(methodNames.contains("destroySharedSemaphore"));
        assertTrue(methodNames.contains("getSharedSemaphoreHandle"));
        assertTrue(methodNames.contains("createShaderModule"));
        assertTrue(methodNames.contains("destroyShaderModule"));
        assertTrue(methodNames.contains("compileGlslToSpirv"));
        assertTrue(methodNames.contains("registerGLMemoryObject"));
        assertTrue(methodNames.contains("registerGLSemaphore"));
        assertTrue(methodNames.contains("importSemaphoreWin32Handle"));

        assertEquals(14, methodNames.size(), "NativeResource should have 14 public methods");
    }

    // ========================================================================
    // Case 13: NativeSync — swapchain, semaphore, synchronization
    // ========================================================================

    @Test
    @DisplayName("NativeSync: swapchain lifecycle, semaphore ops, present mode")
    void testNativeSyncMethods() throws ReflectiveOperationException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeSync");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("initializeSwapChain"));
        assertTrue(methodNames.contains("recreateSwapChain"));
        assertTrue(methodNames.contains("recreateSwapChainWithResult"));
        assertTrue(methodNames.contains("destroySwapChain"));
        assertTrue(methodNames.contains("setPresentMode"));
        assertTrue(methodNames.contains("isVSyncEnabled"));
        assertTrue(methodNames.contains("getWindowHandle"));
        assertTrue(methodNames.contains("createSharedSemaphore"));
        assertTrue(methodNames.contains("destroySharedSemaphore"));
        assertTrue(methodNames.contains("getSharedSemaphoreHandle"));
        assertTrue(methodNames.contains("signalSemaphore"));
        assertTrue(methodNames.contains("waitSemaphore"));
        assertTrue(methodNames.contains("getGLTimelineSemaphore"));
        assertTrue(methodNames.contains("getVkTimelineSemaphoreHandle"));
        assertTrue(methodNames.contains("beginFrameTiming"));
        assertTrue(methodNames.contains("endFrameTiming"));
        assertTrue(methodNames.contains("dispatchWithSync"));
        assertTrue(methodNames.contains("waitDeviceIdle"));

        assertEquals(boolean.class, clazz.getMethod("signalSemaphore", long.class, long.class).getReturnType(),
            "Signal failures must reach the caller");
        assertEquals(boolean.class, clazz.getMethod("waitSemaphore", long.class, long.class, long.class).getReturnType(),
            "Wait timeout and Vulkan failures must reach the caller");

        Class<?> nativeClass = Class.forName("com.framegeneration.fsr3.FSR3Native");
        assertEquals(boolean.class,
            nativeClass.getMethod("nativeSignalVulkanTimelineSemaphore", long.class, long.class).getReturnType());
        assertEquals(boolean.class,
            nativeClass.getMethod("nativeWaitVulkanTimelineSemaphore", long.class, long.class, long.class).getReturnType());

        Class<?> syncFacade = Class.forName("com.framegeneration.fsr3.FSR3Native$SyncFacade");
        assertEquals(boolean.class, syncFacade.getMethod("signalSemaphore", long.class, long.class).getReturnType());
        assertEquals(boolean.class,
            syncFacade.getMethod("waitSemaphore", long.class, long.class, long.class).getReturnType());

        assertEquals(18, methodNames.size(), "NativeSync should have 18 public methods");
    }

    // ========================================================================
    // Case 14: NativeUI — compositing, opacity, alpha blend
    // ========================================================================

    @Test
    @DisplayName("NativeUI: compositing, opacity, alpha blend, timing")
    void testNativeUIMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeUI");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("initialize"));
        assertTrue(methodNames.contains("cleanup"));
        assertTrue(methodNames.contains("composite"));
        assertTrue(methodNames.contains("setOpacity"));
        assertTrue(methodNames.contains("getOpacity"));
        assertTrue(methodNames.contains("setUseAlphaBlend"));
        assertTrue(methodNames.contains("isUsingAlphaBlend"));
        assertTrue(methodNames.contains("clearBuffer"));
        assertTrue(methodNames.contains("beginTiming"));
        assertTrue(methodNames.contains("endTiming"));

        assertEquals(10, methodNames.size(), "NativeUI should have 10 public methods");
    }

    // ========================================================================
    // Case 15: NativeUpscale — upscaling dispatch, reactive mask, sharpness
    // ========================================================================

    @Test
    @DisplayName("NativeUpscale: dispatch variants, reactive mask, sharpness, cleanup")
    void testNativeUpscaleMethods() throws ClassNotFoundException {
        Class<?> clazz = Class.forName("com.framegeneration.fsr3.nativeapi.NativeUpscale");
        Set<String> methodNames = getPublicMethodNames(clazz);

        assertTrue(methodNames.contains("upscale"));
        assertTrue(methodNames.contains("dispatch"));
        assertTrue(methodNames.contains("dispatchWithReactive"));
        assertTrue(methodNames.contains("initializeReactiveMaskSystem"));
        assertTrue(methodNames.contains("setReactiveMaskThresholds"));
        assertTrue(methodNames.contains("clearReactiveMask"));
        assertTrue(methodNames.contains("setSharpnessZeroCopy"));
        assertTrue(methodNames.contains("getSharpness"));
        assertTrue(methodNames.contains("isSupported"));
        assertTrue(methodNames.contains("cleanupHistorySystem"));
        assertTrue(methodNames.contains("cleanupReactiveMask"));
        assertTrue(methodNames.contains("initializeReactiveMask"));

        assertEquals(12, methodNames.size(), "NativeUpscale should have 12 public methods");
    }

    // ========================================================================
    // Helpers
    // ========================================================================

    private static Set<String> getPublicMethodNames(Class<?> clazz) {
        return Arrays.stream(clazz.getDeclaredMethods())
            .filter(m -> Modifier.isPublic(m.getModifiers()))
            .map(Method::getName)
            .collect(Collectors.toSet());
    }
}
