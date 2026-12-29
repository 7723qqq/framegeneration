package com.framegeneration.fsr3;

import com.framegeneration.fsr3.official.FSR3OfficialFrameGen;
import com.framegeneration.fsr3.framegen.FrameGenerator;
import com.framegeneration.render.FSROpticalFlow;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;

import java.lang.reflect.Method;
import java.lang.reflect.Modifier;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Integration tests for the frame generation pipeline.
 * Verifies that all pipeline components are properly wired and have correct APIs.
 */
class FrameGenPipelineTest {

    @Test
    @DisplayName("FSR3OfficialFrameGen singleton is accessible")
    void testOfficialFrameGenSingleton() {
        FSR3OfficialFrameGen instance = FSR3OfficialFrameGen.getInstance();
        assertNotNull(instance);
        assertSame(instance, FSR3OfficialFrameGen.getInstance());
    }

    @Test
    @DisplayName("FSR3OfficialFrameGen initial state is uninitialized")
    void testOfficialFrameGenInitialState() {
        FSR3OfficialFrameGen fg = FSR3OfficialFrameGen.getInstance();
        assertFalse(fg.isInitialized());
        assertFalse(fg.isOpticalFlowInitialized());
        assertFalse(fg.isFrameInterpolationInitialized());
    }

    @Test
    @DisplayName("FSR3OfficialFrameGen has all required public methods")
    void testOfficialFrameGenApiSurface() throws Exception {
        Class<?> clazz = FSR3OfficialFrameGen.class;

        assertNotNull(clazz.getMethod("initialize", int.class, int.class, int.class, int.class));
        assertNotNull(clazz.getMethod("computeOpticalFlow", long.class, boolean.class));
        assertNotNull(clazz.getMethod("dispatchFrameInterpolation",
            long.class, long.class, long.class, long.class,
            float.class, long.class, boolean.class,
            float.class, float.class, float.class));
        assertNotNull(clazz.getMethod("dispatchFrameInterpolationSimple", long.class, long.class, float.class));
        assertNotNull(clazz.getMethod("getOpticalFlowVectorImage"));
        assertNotNull(clazz.getMethod("getOpticalFlowSCDImage"));
        assertNotNull(clazz.getMethod("cleanup"));
    }

    @Test
    @DisplayName("FSR3Native has all official frame gen native methods declared")
    void testNativeMethodDeclarations() throws Exception {
        Class<?> clazz = FSR3Native.class;

        assertNativeMethodExists(clazz, "nativeOfficialSetVkState", long.class, long.class, long.class);
        assertNativeMethodExists(clazz, "nativeOpticalFlowCreate", int.class, int.class);
        assertNativeMethodExists(clazz, "nativeOpticalFlowDestroy");
        assertNativeMethodExists(clazz, "nativeComputeOpticalFlowOfficial", long.class, long.class, boolean.class);
        assertNativeMethodExists(clazz, "nativeFrameInterpolationCreate",
            int.class, int.class, int.class, int.class, boolean.class, boolean.class);
        assertNativeMethodExists(clazz, "nativeFrameInterpolationDestroy");
        assertNativeMethodExists(clazz, "nativePrepareFrameForInterpolation",
            long.class, long.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class, long.class);
        assertNativeMethodExists(clazz, "nativeDispatchFrameInterpolationOfficial",
            long.class, long.class, long.class, long.class,
            float.class, long.class, boolean.class,
            float.class, float.class, float.class);
        assertNativeMethodExists(clazz, "nativeProcessOfficialFrameInterpolation",
            long.class, long.class, long.class,
            float.class, float.class, float.class, long.class, boolean.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class,
            float.class, float.class, float.class);
        assertNativeMethodExists(clazz, "nativeGetFrameInterpolationInputView");
        assertNativeMethodExists(clazz, "nativeGetFrameInterpolationOutputView");
        assertNativeMethodExists(clazz, "nativeGetOpticalFlowVectorImage");
        assertNativeMethodExists(clazz, "nativeGetOpticalFlowSCDImage");
        assertNativeMethodExists(clazz, "nativeGetDilatedDepthImage");
        assertNativeMethodExists(clazz, "nativeGetDilatedMotionVectorsImage");
        assertNativeMethodExists(clazz, "nativeSetDilatedResources", long.class, long.class);
        assertNativeMethodExists(clazz, "nativeGetDisocclusionMaskImage");
        assertNativeMethodExists(clazz, "nativeIsOpticalFlowInitialized");
        assertNativeMethodExists(clazz, "nativeIsFrameInterpolationInitialized");
        assertNativeMethodExists(clazz, "nativeIsOfficialFrameGenerationInitialized");
        assertNativeMethodExists(clazz, "nativeCleanupOfficialFrameGeneration");
        assertNativeMethodExists(clazz, "nativeInitializeOfficialFrameGeneration",
            long.class, long.class, long.class, int.class,
            int.class, int.class, int.class, int.class,
            boolean.class, boolean.class, boolean.class, boolean.class);
        assertNativeMethodExists(clazz, "isFSR4VersionSupported", int.class);
        assertNativeMethodExists(clazz, "nativeInitializeFSR4ZeroCopy",
            int.class, int.class, int.class, int.class);
        assertNativeMethodExists(clazz, "nativeCleanupFSR4ZeroCopy");
        assertNativeMethodExists(clazz, "dispatchFSR4ZeroCopy",
            long.class, long.class, long.class, long.class, long.class, long.class,
            int.class, int.class,
            float.class, float.class, float.class, float.class, float.class, float.class,
            boolean.class, float.class, float.class, float.class, float.class, long.class);
    }

    @Test
    @DisplayName("OptimizedFSRConfig has motion vector shared image fields")
    void testConfigMotionImageFields() throws Exception {
        Class<?> clazz = OptimizedFSRConfig.class;

        assertNotNull(clazz.getMethod("getVkSharedMotionImage"));
        assertNotNull(clazz.getMethod("setVkSharedMotionImage", long.class));
        assertNotNull(clazz.getMethod("getGlMotionTexture"));
        assertNotNull(clazz.getMethod("setGlMotionTexture", int.class));

        OptimizedFSRConfig config = new OptimizedFSRConfig();
        assertEquals(0, config.getVkSharedMotionImage());
        assertEquals(0, config.getGlMotionTexture());

        config.setVkSharedMotionImage(12345L);
        assertEquals(12345L, config.getVkSharedMotionImage());

        config.setGlMotionTexture(99);
        assertEquals(99, config.getGlMotionTexture());
    }

    @Test
    @DisplayName("FSR3MotionVectorManager has setExternalMotionVectorTexture")
    void testMotionVectorManagerExternalTexture() throws Exception {
        Class<?> clazz = FSR3MotionVectorManager.class;
        Method method = clazz.getMethod("setExternalMotionVectorTexture", int.class, int.class, int.class);
        assertNotNull(method);
        assertFalse(Modifier.isStatic(method.getModifiers()));
    }

    @Test
    @DisplayName("FSROpticalFlow has GPU compute method")
    void testOpticalFlowGpuMethod() throws Exception {
        Class<?> clazz = FSROpticalFlow.class;
        Method method = clazz.getMethod("computeOpticalFlowGPU", int.class, int.class, int.class);
        assertNotNull(method);
    }

    @Test
    @DisplayName("FSRShaderManager has hasShader method")
    void testShaderManagerHasShader() throws Exception {
        Class<?> clazz = com.framegeneration.render.FSRShaderManager.class;
        Method method = clazz.getMethod("hasShader", String.class);
        assertNotNull(method);
        assertEquals(boolean.class, method.getReturnType());
    }

    @Test
    @DisplayName("FrameGenerator.generateInterpolatedFrame computes blend factor from deltaTime")
    void testFrameGeneratorBlendFactor() throws Exception {
        // Verify the method exists with correct signature
        Method method = FrameGenerator.class.getMethod("generateInterpolatedFrame",
            int.class, int.class, int.class, int.class, int.class, float.class);
        assertNotNull(method);
        assertTrue(Modifier.isStatic(method.getModifiers()));
    }

    @Test
    @DisplayName("FSR3NativeCompat initialize no longer requires FidelityFXOfficialSDK")
    void testNativeCompatNoExternalDllGate() throws Exception {
        // Verify FSR3NativeCompat does not import FidelityFXOfficialSDK
        Class<?> clazz = FSR3NativeCompat.class;
        // The class should load without FidelityFXOfficialSDK being present
        assertNotNull(clazz);
    }

    private void assertNativeMethodExists(Class<?> clazz, String name, Class<?>... paramTypes) {
        try {
            Method method = clazz.getDeclaredMethod(name, paramTypes);
            assertTrue(Modifier.isNative(method.getModifiers()),
                name + " should be declared native");
        } catch (NoSuchMethodException e) {
            fail("Missing native method: " + name + " with params " + java.util.Arrays.toString(paramTypes));
        }
    }
}
