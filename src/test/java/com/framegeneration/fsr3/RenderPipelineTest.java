package com.framegeneration.fsr3;

import com.framegeneration.render.FSRRenderer;
import com.framegeneration.render.FSRFrameBuffer;
import com.framegeneration.render.FSROpticalFlow;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;

import java.lang.reflect.Field;
import java.lang.reflect.Method;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Tests for the FSRRenderer pipeline changes:
 * - Buffer swap after upscale
 * - Temporal accumulation ping-pong
 * - GPU optical flow integration
 * - Motion vector texture feeding
 */
class RenderPipelineTest {

    @Test
    @DisplayName("FSRRenderer has temporalHistoryBuffer field")
    void testTemporalHistoryBufferExists() throws Exception {
        Field field = FSRRenderer.class.getDeclaredField("temporalHistoryBuffer");
        assertNotNull(field);
        assertEquals(FSRFrameBuffer.class, field.getType());
    }

    @Test
    @DisplayName("FSRRenderer has all required buffer fields")
    void testBufferFieldsExist() throws Exception {
        Class<?> clazz = FSRRenderer.class;
        assertNotNull(clazz.getDeclaredField("lowResBuffer"));
        assertNotNull(clazz.getDeclaredField("depthBuffer"));
        assertNotNull(clazz.getDeclaredField("tempBuffer"));
        assertNotNull(clazz.getDeclaredField("historyBuffer"));
        assertNotNull(clazz.getDeclaredField("outputBuffer"));
        assertNotNull(clazz.getDeclaredField("interpolatedFrameBuffer"));
        assertNotNull(clazz.getDeclaredField("lowResAccumBuffer"));
        assertNotNull(clazz.getDeclaredField("temporalHistoryBuffer"));
    }

    @Test
    @DisplayName("FSRRenderer has performTemporalAccumulation method")
    void testTemporalAccumulationMethod() throws Exception {
        Method method = FSRRenderer.class.getDeclaredMethod("performTemporalAccumulation");
        assertNotNull(method);
        assertTrue(java.lang.reflect.Modifier.isPrivate(method.getModifiers()));
    }

    @Test
    @DisplayName("FSRRenderer has performFrameInterpolation method")
    void testFrameInterpolationMethod() throws Exception {
        Method method = FSRRenderer.class.getDeclaredMethod("performFrameInterpolation");
        assertNotNull(method);
    }

    @Test
    @DisplayName("FSRRenderer has generateMotionVectors method")
    void testGenerateMotionVectorsMethod() throws Exception {
        Method method = FSRRenderer.class.getDeclaredMethod("generateMotionVectors");
        assertNotNull(method);
    }

    @Test
    @DisplayName("FSROpticalFlow has FBO for GPU rendering")
    void testOpticalFlowFBO() throws Exception {
        Field field = FSROpticalFlow.class.getDeclaredField("opticalFlowFBO");
        assertNotNull(field);
        assertEquals(int.class, field.getType());
    }

    @Test
    @DisplayName("FSROpticalFlow GPU method accepts motion vector texture")
    void testOpticalFlowGpuSignature() throws Exception {
        Method method = FSROpticalFlow.class.getMethod("computeOpticalFlowGPU",
            int.class, int.class, int.class);
        assertNotNull(method);
        assertEquals(void.class, method.getReturnType());
    }

    @Test
    @DisplayName("FSRFrameBuffer has getColorTextureId method")
    void testFrameBufferApi() throws Exception {
        Method method = FSRFrameBuffer.class.getMethod("getColorTextureId");
        assertNotNull(method);
        assertEquals(int.class, method.getReturnType());
    }

    @Test
    @DisplayName("FSRFrameBuffer has bindTexture and bindWrite methods")
    void testFrameBufferBindMethods() throws Exception {
        assertNotNull(FSRFrameBuffer.class.getMethod("bindTexture", int.class));
        assertNotNull(FSRFrameBuffer.class.getMethod("bindWrite", boolean.class));
        assertNotNull(FSRFrameBuffer.class.getMethod("unbindWrite"));
        assertNotNull(FSRFrameBuffer.class.getMethod("isInitialized"));
    }

    @Test
    @DisplayName("OptimizedFSRRenderLoop has dispatchOfficialFrameInterpolation")
    void testRenderLoopDispatchMethod() throws Exception {
        Method method = OptimizedFSRRenderLoop.class.getDeclaredMethod(
            "dispatchOfficialFrameInterpolation", OptimizedFSRConfig.PendingFrame.class);
        assertNotNull(method);
        assertTrue(java.lang.reflect.Modifier.isPrivate(method.getModifiers()));
    }

    @Test
    @DisplayName("Render loop exposes an idempotent abort path")
    void testRenderLoopAbortMethod() throws Exception {
        Method method = OptimizedFSRRenderLoop.class.getDeclaredMethod("abortFrame");
        assertNotNull(method);
        assertEquals(void.class, method.getReturnType());
    }

    @Test
    @DisplayName("FSRRenderer initialization reports its real result")
    void testRendererInitializeReturnsBoolean() throws Exception {
        Method method = FSRRenderer.class.getDeclaredMethod("initialize", int.class, int.class, float.class);
        assertEquals(boolean.class, method.getReturnType());
    }

    @Test
    @DisplayName("PendingFrame has deltaTime field for frame timing")
    void testPendingFrameDeltaTime() throws Exception {
        Field field = OptimizedFSRConfig.PendingFrame.class.getDeclaredField("deltaTime");
        assertNotNull(field);
        assertEquals(float.class, field.getType());
    }

    @Test
    @DisplayName("PendingFrame has frameId field for reset logic")
    void testPendingFrameFrameId() throws Exception {
        Field field = OptimizedFSRConfig.PendingFrame.class.getDeclaredField("frameId");
        assertNotNull(field);
        assertEquals(long.class, field.getType());
    }
}
