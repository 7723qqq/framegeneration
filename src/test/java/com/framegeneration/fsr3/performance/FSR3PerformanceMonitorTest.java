package com.framegeneration.fsr3.performance;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;

/**
 * Unit tests for {@link PerformanceMonitor}.
 * Tests only pure-logic behavior — no OpenGL/LWJGL dependencies.
 * Uses {@code enabled=false} to avoid GL calls and ReflectionHelper
 * to access private fields for state verification.
 */
public class FSR3PerformanceMonitorTest {

    private PerformanceMonitor monitor;

    @BeforeEach
    void setUp() {
        monitor = new PerformanceMonitor(false);
    }

    // ========================================================================
    // Constructor
    // ========================================================================

    @Test
    @DisplayName("Constructor: disabled monitor initializes with zero values")
    @SuppressWarnings("unused")
    void testConstructorDisabled() throws Exception {
        PerformanceMonitor m = new PerformanceMonitor(false);
        assertEquals(0.0f, m.getCurrentFPS(), 1e-6f);
        assertEquals(0.0, m.getAverageFrameTime(), 1e-6);
        assertEquals(0.0, m.getLastFSRTime(), 1e-6);
        assertEquals(0.0, m.getAverageFSRTime(), 1e-6);
        assertEquals(0.0, m.getLastBlitTime(), 1e-6);
        assertEquals(0.0, m.getAverageBlitTime(), 1e-6);
        assertEquals(0, m.getTotalFrameCount());
    }

    @Test
    @DisplayName("Constructor: enabled monitor degrades gracefully without GL context")
    @SuppressWarnings("unused")
    void testConstructorEnabledCatchesGLErrors() {
        // LWJGL is on the test classpath but no GL context exists in headless
        // unit tests. initializeGPUQueries detects the missing context via
        // GL.getCapabilities() and falls back to CPU timing, so construction
        // must succeed instead of throwing.
        assertDoesNotThrow(() -> {
            new PerformanceMonitor(true);
        }, "Enabled constructor should degrade gracefully without GL context");
    }

    // ========================================================================
    // beginFrame / endFrame
    // ========================================================================

    @Test
    @DisplayName("beginFrame/endFrame: disabled monitor returns 0.0 and does not increment frame count")
    void testBeginEndFrameDisabled() {
        monitor.beginFrame();
        double result = monitor.endFrame();
        assertEquals(0.0, result, 1e-6, "endFrame should return 0.0 when disabled");
        assertEquals(0, monitor.getTotalFrameCount(), "Frame count should remain 0 when disabled");
    }

    @Test
    @DisplayName("endFrame: increments totalFrameCount when active")
    void testEndFrameIncrementsCount() throws Exception {
        setField(monitor, "enabled", true);
        setField(monitor, "frameStartTime", System.nanoTime() - 16_670_000L); // ~16.67ms ago

        monitor.endFrame();

        assertEquals(1, monitor.getTotalFrameCount(), "Frame count should be 1");
    }

    @Test
    @DisplayName("endFrame: computes lastFrameTime correctly")
    void testEndFrameComputesLastFrameTime() throws Exception {
        setField(monitor, "enabled", true);
        setField(monitor, "frameStartTime", System.nanoTime() - 16_670_000L); // ~16.67ms

        double lastFrameTime = monitor.endFrame();

        assertTrue(lastFrameTime > 10.0, "Frame time should be approximately 16.67ms");
        assertTrue(lastFrameTime < 25.0, "Frame time should be approximately 16.67ms");
    }

    // ========================================================================
    // Average frame time tracking
    // ========================================================================

    @Test
    @DisplayName("Average frame time: tracks running average across multiple frames")
    void testAverageFrameTime() throws Exception {
        // First frame: 10ms
        simulateFrame(monitor, 10_000_000L);
        assertEquals(10.0, monitor.getAverageFrameTime(), 0.5, "Avg after 1 frame should be ~10ms");

        // Second frame: 20ms — average should be (10 + 20) / 2 = 15ms
        simulateFrame(monitor, 20_000_000L);
        assertEquals(15.0, monitor.getAverageFrameTime(), 0.5, "Avg after 2 frames should be ~15ms");

        // Third frame: 30ms — average should be (10+20+30)/3 = 20ms
        simulateFrame(monitor, 30_000_000L);
        assertEquals(20.0, monitor.getAverageFrameTime(), 0.5, "Avg after 3 frames should be ~20ms");
    }

    // ========================================================================
    // FPS calculation
    // ========================================================================

    @Test
    @DisplayName("FPS: initial value is 0.0f")
    void testFPSInitial() {
        assertEquals(0.0f, monitor.getCurrentFPS(), 1e-6f);
    }

    @Test
    @DisplayName("FPS: updates after sufficient time and frames")
    void testFPSUpdate() throws Exception {
        setField(monitor, "enabled", true);
        // Simulate 60 frames over 1000ms = 60 FPS
        setField(monitor, "framesSinceLastFPSUpdate", 60);
        setField(monitor, "lastFPSUpdateTime", System.currentTimeMillis() - 1000);

        // Trigger FPS update by calling endFrame
        setField(monitor, "frameStartTime", System.nanoTime() - 16_670_000L);
        monitor.endFrame();

        float fps = monitor.getCurrentFPS();
        assertEquals(60.0f, fps, 1.0f, "FPS should be approximately 60");
    }

    @Test
    @DisplayName("FPS: does not update before interval elapses")
    void testFPSNoUpdateBeforeInterval() throws Exception {
        setField(monitor, "enabled", true);
        setField(monitor, "framesSinceLastFPSUpdate", 60);
        setField(monitor, "lastFPSUpdateTime", System.currentTimeMillis()); // same time = no update

        setField(monitor, "frameStartTime", System.nanoTime() - 16_670_000L);
        monitor.endFrame();

        // FPS should still be 0.0 since the update interval hasn't elapsed
        assertEquals(0.0f, monitor.getCurrentFPS(), 1e-6f);
    }

    // ========================================================================
    // FSR timing (beginFSRTiming / endFSRTiming)
    // ========================================================================

    @Test
    @DisplayName("FSR timing: disabled monitor returns 0.0 and does not increment count")
    void testFSRTimingDisabled() {
        monitor.beginFSRTiming();
        monitor.endFSRTiming();

        assertEquals(0.0, monitor.getLastFSRTime(), 1e-6);
        assertEquals(0.0, monitor.getAverageFSRTime(), 1e-6);
    }

    @Test
    @DisplayName("FSR timing: tracks average FSR time across multiple calls")
    void testAverageFSRTime() throws Exception {
        setField(monitor, "enabled", true);
        simulateFSRFrame(monitor, 2_000_000L); // 2ms
        assertEquals(2.0, monitor.getAverageFSRTime(), 0.5, "Avg FSR time after 1 call should be ~2ms");

        simulateFSRFrame(monitor, 4_000_000L); // 4ms — avg = (2+4)/2 = 3ms
        assertEquals(3.0, monitor.getAverageFSRTime(), 0.5, "Avg FSR time after 2 calls should be ~3ms");
    }

    // ========================================================================
    // Blit timing (beginBlitTiming / endBlitTiming)
    // ========================================================================

    @Test
    @DisplayName("Blit timing: disabled monitor returns 0.0 and does not increment count")
    void testBlitTimingDisabled() {
        monitor.beginBlitTiming();
        monitor.endBlitTiming();

        assertEquals(0.0, monitor.getLastBlitTime(), 1e-6);
        assertEquals(0.0, monitor.getAverageBlitTime(), 1e-6);
    }

    // ========================================================================
    // isSlowFrame
    // ========================================================================

    @Test
    @DisplayName("isSlowFrame: identifies slow frames correctly")
    void testIsSlowFrame() {
        assertFalse(monitor.isSlowFrame(16.67), "16.67ms should not be slow");
        assertFalse(monitor.isSlowFrame(19.99), "19.99ms should not be slow");
        assertTrue(monitor.isSlowFrame(20.01), "20.01ms should be slow");
        assertTrue(monitor.isSlowFrame(50.0), "50ms should be slow");
        assertTrue(monitor.isSlowFrame(100.0), "100ms should be slow");
    }

    @Test
    @DisplayName("isSlowFrame: boundary at 20.0ms threshold")
    void testIsSlowFrameBoundary() {
        // The threshold is SLOW_FRAME_THRESHOLD_MS = 20.0, strictly greater than
        assertFalse(monitor.isSlowFrame(20.0), "Exactly 20.0ms should not be slow (not > threshold)");
        assertTrue(monitor.isSlowFrame(20.0 + 1e-9), "Just above 20.0 should be slow");
    }

    // ========================================================================
    // reset
    // ========================================================================

    @Test
    @DisplayName("reset: clears all frame timing data")
    void testReset() throws Exception {
        // Populate some data
        setField(monitor, "enabled", true);
        simulateFrame(monitor, 10_000_000L);
        simulateFrame(monitor, 20_000_000L);
        assertTrue(monitor.getTotalFrameCount() > 0);
        assertTrue(monitor.getAverageFrameTime() > 0);

        // Reset via reflection (reset() calls System.currentTimeMillis() internally)
        // We test reset() directly by calling it
        monitor.reset();

        assertEquals(0, monitor.getTotalFrameCount(), "Frame count should be 0 after reset");
        assertEquals(0.0, monitor.getAverageFrameTime(), 0.001, "Avg frame time should be 0 after reset");
        assertEquals(0.0f, monitor.getCurrentFPS(), 1e-6f, "FPS should be 0 after reset");
        assertEquals(0.0, monitor.getLastFSRTime(), 1e-6, "Last FSR time should be 0 after reset");
        assertEquals(0.0, monitor.getAverageFSRTime(), 1e-6, "Avg FSR time should be 0 after reset");
        assertEquals(0.0, monitor.getLastBlitTime(), 1e-6, "Last blit time should be 0 after reset");
        assertEquals(0.0, monitor.getAverageBlitTime(), 1e-6, "Avg blit time should be 0 after reset");
    }

    // ========================================================================
    // cleanup
    // ========================================================================

    @Test
    @DisplayName("cleanup: resets all state without throwing")
    void testCleanup() throws Exception {
        // Populate some data
        setField(monitor, "enabled", true);
        simulateFrame(monitor, 16_670_000L);

        // cleanup should not throw (GL deletion calls are no-ops when queries aren't initialized)
        assertDoesNotThrow(() -> monitor.cleanup());

        // After cleanup, all stats should be reset
        assertEquals(0, monitor.getTotalFrameCount());
        assertEquals(0.0, monitor.getAverageFrameTime(), 1e-6);
    }

    // ========================================================================
    // Getters
    // ========================================================================

    @Test
    @DisplayName("getLastFSRTime: returns last FSR timing value")
    void testGetLastFSRTime() throws Exception {
        setField(monitor, "lastFSRTime", 3.5);
        assertEquals(3.5, monitor.getLastFSRTime(), 1e-6);
    }

    @Test
    @DisplayName("getLastBlitTime: returns last blit timing value")
    void testGetLastBlitTime() throws Exception {
        setField(monitor, "lastBlitTime", 1.25);
        assertEquals(1.25, monitor.getLastBlitTime(), 1e-6);
    }

    @Test
    @DisplayName("getAverageBlitTime: returns running average blit time")
    void testGetAverageBlitTime() throws Exception {
        setField(monitor, "averageBlitTime", 0.75);
        assertEquals(0.75, monitor.getAverageBlitTime(), 1e-6);
    }

    @Test
    @DisplayName("getTotalFrameCount: returns frame count")
    void testGetTotalFrameCount() throws Exception {
        setField(monitor, "totalFrameCount", 42);
        assertEquals(42, monitor.getTotalFrameCount());
    }

    // ========================================================================
    // Multiple frame simulation (integration-style)
    // ========================================================================

    @Test
    @DisplayName("Multiple frames: FPS stabilizes at correct rate")
    @SuppressWarnings("unused")
    void testMultipleFramesFPS() throws Exception {
        setField(monitor, "enabled", true);

        // Simulate 60 frames at 16.67ms each
        for (int i = 0; i < 60; i++) {
            setField(monitor, "frameStartTime", System.nanoTime() - 16_670_000L);
            setField(monitor, "framesSinceLastFPSUpdate", i + 1);
            setField(monitor, "lastFPSUpdateTime", System.currentTimeMillis() - 1000);
            monitor.endFrame();
        }

        // After 60 frames in ~1000ms, FPS should be ~60
        float fps = monitor.getCurrentFPS();
        assertEquals(60.0f, fps, 5.0f, "FPS should be approximately 60 after 60 frames in 1 second");
    }

    // ========================================================================
    // Helpers
    // ========================================================================

    /**
     * Set a private field on the target object via reflection.
     */
    private static void setField(Object target, String fieldName, Object value) throws Exception {
        Field field = target.getClass().getDeclaredField(fieldName);
        field.setAccessible(true);
        // Handle primitive type boxing
        if (value instanceof Long) {
            field.setLong(target, (Long) value);
        } else if (value instanceof Integer) {
            field.setInt(target, (Integer) value);
        } else if (value instanceof Float) {
            field.setFloat(target, (Float) value);
        } else if (value instanceof Double) {
            field.setDouble(target, (Double) value);
        } else if (value instanceof Boolean) {
            field.setBoolean(target, (Boolean) value);
        } else {
            field.set(target, value);
        }
    }

    /**
     * Simulate a single frame with the given duration in nanoseconds.
     * Enables the monitor, sets the start time, and calls endFrame.
     */
    private static void simulateFrame(PerformanceMonitor m, long frameDurationNs) throws Exception {
        setField(m, "enabled", true);
        // Set frameStartTime to frameDurationNs ago
        setField(m, "frameStartTime", System.nanoTime() - frameDurationNs);
        // Also set lastFPSUpdateTime far enough back so FPS updates
        setField(m, "lastFPSUpdateTime", System.currentTimeMillis() - 600);
        m.endFrame();
    }

    /**
     * Simulate a single FSR timing call with the given duration in nanoseconds.
     */
    private static void simulateFSRFrame(PerformanceMonitor m, long fsrDurationNs) throws Exception {
        setField(m, "enabled", true);
        setField(m, "fsrStartTime", System.nanoTime() - fsrDurationNs);
        // endFSRTiming reads fsrEndTime when GPU queries are not initialized
        setField(m, "fsrEndTime", System.nanoTime());
        m.endFSRTiming();
    }
}