package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FSR3CameraJitter}.
 * Tests the static Halton sequence and jitter calculation methods.
 */
public class FSR3CameraJitterTest {

    // ========================================================================
    // Halton sequence
    // ========================================================================

    @Test
    @DisplayName("halton: base-2 sequence matches known values")
    void testHaltonBase2() {
        assertEquals(0.0f, FSR3CameraJitter.halton(0, 2), 1e-6f);
        assertEquals(0.5f, FSR3CameraJitter.halton(1, 2), 1e-6f);
        assertEquals(0.25f, FSR3CameraJitter.halton(2, 2), 1e-6f);
        assertEquals(0.75f, FSR3CameraJitter.halton(3, 2), 1e-6f);
        assertEquals(0.125f, FSR3CameraJitter.halton(4, 2), 1e-6f);
    }

    @Test
    @DisplayName("halton: base-3 sequence matches known values")
    void testHaltonBase3() {
        assertEquals(0.0f, FSR3CameraJitter.halton(0, 3), 1e-6f);
        assertEquals(1.0f / 3.0f, FSR3CameraJitter.halton(1, 3), 1e-6f);
        assertEquals(2.0f / 3.0f, FSR3CameraJitter.halton(2, 3), 1e-6f);
        assertEquals(1.0f / 9.0f, FSR3CameraJitter.halton(3, 3), 1e-6f);
    }

    // ========================================================================
    // Jitter calculation
    // ========================================================================

    @Test
    @DisplayName("calculateJitterX: halton(index, 2) - 0.5")
    void testCalculateJitterX() {
        // halton(1, 2) = 0.5 -> jitter = 0.0
        assertEquals(0.0f, FSR3CameraJitter.calculateJitterX(1), 1e-6f);
        // halton(2, 2) = 0.25 -> jitter = -0.25
        assertEquals(-0.25f, FSR3CameraJitter.calculateJitterX(2), 1e-6f);
        // halton(3, 2) = 0.75 -> jitter = 0.25
        assertEquals(0.25f, FSR3CameraJitter.calculateJitterX(3), 1e-6f);
    }

    @Test
    @DisplayName("calculateJitterY: halton(index, 3) - 0.5")
    void testCalculateJitterY() {
        // halton(1, 3) = 1/3 -> jitter = 1/3 - 0.5
        assertEquals(1.0f / 3.0f - 0.5f, FSR3CameraJitter.calculateJitterY(1), 1e-6f);
        // halton(2, 3) = 2/3 -> jitter = 2/3 - 0.5
        assertEquals(2.0f / 3.0f - 0.5f, FSR3CameraJitter.calculateJitterY(2), 1e-6f);
    }

    @Test
    @DisplayName("Jitter values are in range [-0.5, 0.5)")
    void testJitterRange() {
        for (int i = 1; i <= 100; i++) {
            float jx = FSR3CameraJitter.calculateJitterX(i);
            float jy = FSR3CameraJitter.calculateJitterY(i);
            assertTrue(jx >= -0.5f && jx < 0.5f, "JitterX out of range at frame " + i);
            assertTrue(jy >= -0.5f && jy < 0.5f, "JitterY out of range at frame " + i);
        }
    }

    @Test
    @DisplayName("getJitterX/Y(frameId): delegates to calculateJitterX/Y")
    void testGetJitterByFrameId() {
        for (int i = 0; i <= 50; i++) {
            assertEquals(FSR3CameraJitter.calculateJitterX(i),
                         FSR3CameraJitter.getJitterX(i), 1e-6f,
                         "getJitterX should match calculateJitterX at frame " + i);
            assertEquals(FSR3CameraJitter.calculateJitterY(i),
                         FSR3CameraJitter.getJitterY(i), 1e-6f,
                         "getJitterY should match calculateJitterY at frame " + i);
        }
    }

    // ========================================================================
    // Initialize / Shutdown lifecycle
    // ========================================================================

    @Test
    @DisplayName("initialize/shutdown: lifecycle management")
    void testLifecycle() {
        FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();
        jitter.initialize(1920, 1080);
        assertTrue(jitter.isInitialized());
        assertEquals(1920, jitter.getRenderWidth());
        assertEquals(1080, jitter.getRenderHeight());

        jitter.shutdown();
        assertFalse(jitter.isInitialized());
    }

    @Test
    @DisplayName("updateJitter: updates current jitter values")
    void testUpdateJitter() {
        FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();
        jitter.initialize(1920, 1080);

        FSR3CameraJitter.updateJitter(5);
        float jx = FSR3CameraJitter.getJitterX();
        float jy = FSR3CameraJitter.getJitterY();
        assertEquals(FSR3CameraJitter.calculateJitterX(5), jx, 1e-6f);
        assertEquals(FSR3CameraJitter.calculateJitterY(5), jy, 1e-6f);

        jitter.shutdown();
    }

    @Test
    @DisplayName("updateJitter: same frame id is no-op")
    void testUpdateJitterSameFrame() {
        FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();
        jitter.initialize(1920, 1080);

        FSR3CameraJitter.updateJitter(10);
        float jx1 = FSR3CameraJitter.getJitterX();
        // Same frame id should not change jitter
        FSR3CameraJitter.updateJitter(10);
        float jx2 = FSR3CameraJitter.getJitterX();
        assertEquals(jx1, jx2, 1e-6f, "Same frame id should not change jitter");

        jitter.shutdown();
    }

    // ========================================================================
    // applyJitterToProjection
    // ========================================================================

    @Test
    @DisplayName("applyJitterToProjection: null matrix returns zero array")
    void testApplyJitterNullMatrix() {
        float[] result = FSR3CameraJitter.applyJitterToProjection((float[]) null, 1920, 1080);
        assertNotNull(result);
        assertEquals(16, result.length);
        for (float v : result) {
            assertEquals(0.0f, v, 1e-6f);
        }
    }

    @Test
    @DisplayName("applyJitterToProjection: short array returns zero array")
    void testApplyJitterShortMatrix() {
        float[] result = FSR3CameraJitter.applyJitterToProjection(new float[4], 1920, 1080);
        assertNotNull(result);
        assertEquals(16, result.length);
    }

    @Test
    @DisplayName("applyJitterToProjection: identity matrix gets jitter applied")
    void testApplyJitterIdentityMatrix() {
        float[] identity = new float[16];
        identity[0] = 1.0f;  identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();
        jitter.initialize(1920, 1080);
        // Use frame 2: calculateJitterX(2) = halton(2,2)-0.5 = 0.25-0.5 = -0.25 (non-zero)
        FSR3CameraJitter.updateJitter(2);

        float[] result = FSR3CameraJitter.applyJitterToProjection(identity, 1920, 1080);
        assertNotNull(result);
        assertEquals(16, result.length);
        // The projection matrix should be modified (jitter added to elements [8] and [9])
        // jitterX = -0.25, jitterY = 2/3-0.5 = 0.1667 -> both non-zero
        assertNotEquals(identity[8], result[8], "Element [8] should be modified by jitter");
        assertNotEquals(identity[9], result[9], "Element [9] should be modified by jitter");

        jitter.shutdown();
    }

    @Test
    @DisplayName("applyJitterToProjection: zero dimensions does not crash")
    void testApplyJitterZeroDimensions() {
        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        float[] result = FSR3CameraJitter.applyJitterToProjection(identity, 0, 0);
        assertNotNull(result);
        assertEquals(16, result.length);
    }

    @Test
    @DisplayName("scaled frame jitter is the only projection and dispatch offset source")
    void testScaledJitterAndCanonicalProjectionOffset() {
        FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();
        jitter.initialize(1920, 1080);
        FSR3CameraJitter.updateJitter(2, 2.0f);

        float expectedX = FSR3CameraJitter.calculateJitterX(2) * 4.0f;
        float expectedY = FSR3CameraJitter.calculateJitterY(2) * 4.0f;
        assertEquals(expectedX, FSR3CameraJitter.getJitterX(), 1e-6f);
        assertEquals(expectedY, FSR3CameraJitter.getJitterY(), 1e-6f);

        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;
        float[] result = FSR3CameraJitter.applyJitterToProjection(identity, 1920, 1080);
        assertEquals(2.0f * expectedX / 1920.0f, result[8], 1e-6f);
        assertEquals(-2.0f * expectedY / 1080.0f, result[9], 1e-6f);
        jitter.shutdown();
    }

    @Test
    @DisplayName("camera parameters derive near/far and vertical radians from the current projection")
    void testCameraParametersFromProjection() {
        float near = 0.05f;
        float far = 256.0f;
        float[] projection = new float[16];
        projection[0] = 1.0f;
        projection[5] = 1.0f / (float) Math.tan(Math.toRadians(35.0));
        projection[10] = -(far + near) / (far - near);
        projection[11] = -1.0f;
        projection[14] = -2.0f * far * near / (far - near);

        FSR3CameraJitter.CameraParameters parameters =
            FSR3CameraJitter.deriveCameraParameters(projection);
        assertTrue(parameters.valid());
        assertEquals(near, parameters.nearPlane(), 1e-5f);
        assertEquals(far, parameters.farPlane(), 0.05f);
        assertEquals((float) Math.toRadians(70.0), parameters.verticalFovRadians(), 1e-5f);
    }

    @Test
    @DisplayName("invalid projection does not acquire synthetic camera defaults")
    void testCameraParametersRejectInvalidProjection() {
        FSR3CameraJitter.CameraParameters parameters =
            FSR3CameraJitter.deriveCameraParameters(new float[16]);
        assertFalse(parameters.valid());
    }

    @Test
    @DisplayName("mip bias follows render-to-display resolution ratio")
    void testMipBias() {
        assertEquals(-1.0f, FSR3CameraJitter.computeMipBias(960, 1920), 1e-6f);
        assertEquals(0.0f, FSR3CameraJitter.computeMipBias(1920, 1920), 1e-6f);
    }
}
