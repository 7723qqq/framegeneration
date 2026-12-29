package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;

import com.framegeneration.fsr3.OptimizedFSRConfig.PendingFrame;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link OptimizedFSRFramePacing}.
 *
 * <p>Tests the frame pacing utility's state management, pending frame queue operations,
 * accessor methods, and frame timing logic. No native library required — tests verify
 * pure-Java state transitions and data structures.</p>
 */
public class OptimizedFSRFramePacingTest {

    private OptimizedFSRFramePacing pacing;

    @BeforeEach
    void setUp() {
        pacing = new OptimizedFSRFramePacing();
    }

    // ========================================================================
    // Constructor tests
    // ========================================================================

    @Test
    @DisplayName("Default constructor: creates instance with 60 fps target")
    void testDefaultConstructor() {
        assertNotNull(pacing, "Default constructor should create non-null instance");
        assertNotNull(pacing.getFramePacingController(),
            "Frame pacing controller should be initialized");
        assertNotNull(pacing.getSmartFallbackManager(),
            "Smart fallback manager should be initialized");
        assertNotNull(pacing.getPendingFrames(),
            "Pending frames queue should be initialized");
        assertNotNull(pacing.getLastCompletedFrame(),
            "Last completed frame reference should be initialized");
    }

    @Test
    @DisplayName("Parameterized constructor: accepts custom target FPS")
    void testParameterizedConstructor() {
        OptimizedFSRFramePacing customPacing = new OptimizedFSRFramePacing(144.0);
        assertNotNull(customPacing, "Parameterized constructor should create non-null instance");
        assertNotNull(customPacing.getFramePacingController(),
            "Frame pacing controller should be initialized with custom FPS");
    }

    @Test
    @DisplayName("Parameterized constructor: accepts 30 fps target")
    void testLowFpsTarget() {
        OptimizedFSRFramePacing customPacing = new OptimizedFSRFramePacing(30.0);
        assertNotNull(customPacing);
    }

    // ========================================================================
    // MAX_PENDING_FRAMES constant
    // ========================================================================

    @Test
    @DisplayName("MAX_PENDING_FRAMES: constant value is 3")
    void testMaxPendingFramesConstant() {
        assertEquals(3, OptimizedFSRFramePacing.MAX_PENDING_FRAMES,
            "MAX_PENDING_FRAMES should be 3");
        assertEquals(3, pacing.getMaxPendingFrames(),
            "getMaxPendingFrames should return MAX_PENDING_FRAMES value");
    }

    // ========================================================================
    // Frame timing state
    // ========================================================================

    @Test
    @DisplayName("Default state: lastFrameTime starts at 0")
    void testDefaultLastFrameTime() {
        assertEquals(0, pacing.getLastFrameTime(),
            "lastFrameTime should be 0 initially");
    }

    @Test
    @DisplayName("setLastFrameTime: stores value correctly")
    void testSetLastFrameTime() {
        pacing.setLastFrameTime(123456789L);
        assertEquals(123456789L, pacing.getLastFrameTime(),
            "lastFrameTime should be set correctly");
    }

    @Test
    @DisplayName("Default state: lastFrameStartTime starts at 0")
    void testDefaultLastFrameStartTime() {
        assertEquals(0, pacing.getLastFrameStartTime(),
            "lastFrameStartTime should be 0 initially");
    }

    @Test
    @DisplayName("setLastFrameStartTime: stores value correctly")
    void testSetLastFrameStartTime() {
        pacing.setLastFrameStartTime(987654321L);
        assertEquals(987654321L, pacing.getLastFrameStartTime(),
            "lastFrameStartTime should be set correctly");
    }

    @Test
    @DisplayName("Default state: avgFrameTime starts at 0")
    void testDefaultAvgFrameTime() {
        assertEquals(0.0f, pacing.getAvgFrameTime(),
            "avgFrameTime should be 0.0 initially");
    }

    @Test
    @DisplayName("setAvgFrameTime: stores float value correctly")
    void testSetAvgFrameTime() {
        pacing.setAvgFrameTime(16.67f);
        assertEquals(16.67f, pacing.getAvgFrameTime(), 0.001f,
            "avgFrameTime should be set correctly");
    }

    @Test
    @DisplayName("getAvgFrameTimeMs: returns avgFrameTime / 1_000_000")
    void testGetAvgFrameTimeMs() {
        pacing.setAvgFrameTime(16_670_000f);  // 16.67ms in nanos
        assertEquals(16.67f, pacing.getAvgFrameTimeMs(), 0.001f,
            "getAvgFrameTimeMs should convert nanos to millis");
    }

    @Test
    @DisplayName("recordFrameTime: updates lastFrameTime from nanoTime")
    void testRecordFrameTime() {
        pacing.recordFrameTime(555555555L);
        assertEquals(555555555L, pacing.getLastFrameTime(),
            "recordFrameTime should update lastFrameTime");
    }

    // ========================================================================
    // Frames processed counter
    // ========================================================================

    @Test
    @DisplayName("Default state: framesProcessed starts at 0")
    void testDefaultFramesProcessed() {
        assertEquals(0, pacing.getFramesProcessed(),
            "framesProcessed should be 0 initially");
    }

    @Test
    @DisplayName("setFramesProcessed: sets counter value")
    void testSetFramesProcessed() {
        pacing.setFramesProcessed(42);
        assertEquals(42, pacing.getFramesProcessed(),
            "setFramesProcessed should update the counter");
    }

    @Test
    @DisplayName("incrementFramesProcessed: increments by one each call")
    void testIncrementFramesProcessed() {
        assertEquals(0, pacing.getFramesProcessed());
        pacing.incrementFramesProcessed();
        assertEquals(1, pacing.getFramesProcessed(),
            "incrementFramesProcessed should increase by 1");
        pacing.incrementFramesProcessed();
        assertEquals(2, pacing.getFramesProcessed(),
            "incrementFramesProcessed should increase to 2");
        pacing.incrementFramesProcessed();
        assertEquals(3, pacing.getFramesProcessed(),
            "incrementFramesProcessed should increase to 3");
    }

    // ========================================================================
    // Pending frame queue
    // ========================================================================

    @Test
    @DisplayName("Failed output blit is dropped without completion accounting")
    void testFailedOutputBlitIsNotRecordedAsCompleted() {
        PendingFrame frame = new PendingFrame(1, 0f, 0f, 0f, 0.016f, 0L, 0L, 0, 0, 0L);
        frame.completed.set(true);
        pacing.offerPendingFrame(frame);

        int processed = pacing.processCompletedFrames(new OptimizedFSRConfig(), () -> false);

        assertEquals(1, processed, "The failed frame must be consumed rather than left stuck in the queue");
        assertFalse(frame.blitted.get(), "A failed output blit must not be marked as blitted");
        assertEquals(0, pacing.getFramesProcessed(), "A failed output blit must not increment success statistics");
        assertTrue(pacing.isPendingFramesEmpty(), "The failed frame must leave the pending queue");
    }

    @Test
    @DisplayName("Default state: pending frames queue is empty")
    void testDefaultPendingFramesEmpty() {
        assertTrue(pacing.isPendingFramesEmpty(),
            "Pending frames queue should be empty initially");
        assertFalse(pacing.hasPendingFrames(),
            "hasPendingFrames should return false initially");
        assertEquals(0, pacing.pendingFramesSize(),
            "pendingFramesSize should be 0 initially");
    }

    @Test
    @DisplayName("offerPendingFrame: adds frame to queue")
    void testOfferPendingFrame() {
        PendingFrame frame = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        pacing.offerPendingFrame(frame);

        assertFalse(pacing.isPendingFramesEmpty(),
            "Queue should not be empty after offering a frame");
        assertTrue(pacing.hasPendingFrames(),
            "hasPendingFrames should return true after offering");
        assertEquals(1, pacing.pendingFramesSize(),
            "Queue size should be 1 after offering one frame");
    }

    @Test
    @DisplayName("offerFrame: also adds frame to queue (alias)")
    void testOfferFrameAlias() {
        PendingFrame frame = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        pacing.offerFrame(frame);

        assertEquals(1, pacing.pendingFramesSize(),
            "offerFrame should also add to queue");
    }

    @Test
    @DisplayName("peekPendingFrame: returns head without removing")
    void testPeekPendingFrame() {
        PendingFrame frame = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        pacing.offerPendingFrame(frame);

        PendingFrame peeked = pacing.peekPendingFrame();
        assertSame(frame, peeked,
            "peekPendingFrame should return the offered frame");
        assertEquals(1, pacing.pendingFramesSize(),
            "Queue size should remain 1 after peek");
    }

    @Test
    @DisplayName("pollPendingFrame: removes and returns head")
    void testPollPendingFrame() {
        PendingFrame frame = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        pacing.offerPendingFrame(frame);

        PendingFrame polled = pacing.pollPendingFrame();
        assertSame(frame, polled,
            "pollPendingFrame should return the offered frame");
        assertEquals(0, pacing.pendingFramesSize(),
            "Queue size should be 0 after polling last frame");
    }

    @Test
    @DisplayName("pendingFrameCount: alias for pendingFramesSize")
    void testPendingFrameCount() {
        assertEquals(pacing.pendingFrameCount(), pacing.pendingFramesSize(),
            "pendingFrameCount should be alias for pendingFramesSize");

        PendingFrame frame = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        pacing.offerPendingFrame(frame);

        assertEquals(1, pacing.pendingFrameCount(),
            "pendingFrameCount should match pendingFramesSize");
    }

    @Test
    @DisplayName("clearPendingFrames: empties queue and resets lastCompletedFrame")
    void testClearPendingFrames() {
        PendingFrame frame1 = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        PendingFrame frame2 = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        pacing.offerPendingFrame(frame1);
        pacing.offerPendingFrame(frame2);
        pacing.setLastCompletedFrame(frame1);

        pacing.clearPendingFrames();

        assertTrue(pacing.isPendingFramesEmpty(),
            "Queue should be empty after clear");
        assertNull(pacing.getLastCompletedFrame().get(),
            "lastCompletedFrame should be null after clear");
    }

    // ========================================================================
    // Last completed frame
    // ========================================================================

    @Test
    @DisplayName("setLastCompletedFrame: stores frame reference")
    void testSetLastCompletedFrame() {
        PendingFrame frame = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        pacing.setLastCompletedFrame(frame);
        assertSame(frame, pacing.getLastCompletedFrame().get(),
            "setLastCompletedFrame should store the frame");
    }

    @Test
    @DisplayName("setLastCompletedFrameNull: clears frame reference")
    void testSetLastCompletedFrameNull() {
        PendingFrame frame = new PendingFrame(0, 0f, 0f, 0f, 0f, 0L, 0L, 0, 0, 0L);
        pacing.setLastCompletedFrame(frame);
        pacing.setLastCompletedFrameNull();
        assertNull(pacing.getLastCompletedFrame().get(),
            "setLastCompletedFrameNull should clear the reference");
    }

    // ========================================================================
    // Guard clauses (protecting against early native failures)
    // ========================================================================

    @Test
    @DisplayName("updateSmartFallbackPerformance: does not throw on NaN input")
    void testUpdateSmartFallbackPerformanceNoThrow() {
        assertDoesNotThrow(() -> pacing.updateSmartFallbackPerformance(Double.NaN),
            "Should handle NaN gracefully");
        assertDoesNotThrow(() -> pacing.updateSmartFallbackPerformance(Double.POSITIVE_INFINITY),
            "Should handle infinity gracefully");
    }

    @Test
    @DisplayName("applyFramePacingWait: does not throw when lastFrameStartTime is 0")
    void testApplyFramePacingWaitWithZeroStartTime() {
        // lastFrameStartTime defaults to 0, which makes actualFrameTimeMs very large
        // The method should not throw regardless
        assertDoesNotThrow(() -> pacing.applyFramePacingWait(),
            "applyFramePacingWait should not throw with zero start time");
    }

    @Test
    @DisplayName("frame delta measures adjacent render HEAD timestamps")
    void testAdjacentHeadFrameInterval() {
        pacing.recordFrameHead(1_000_000_000L);
        assertEquals(0L, pacing.getLastFrameTime());
        pacing.recordFrameHead(1_016_000_000L);
        assertEquals(16_000_000L, pacing.getLastFrameTime());
        assertEquals(16.0f, pacing.getLastFrameDeltaMs(), 1e-6f);
    }

    @Test
    @DisplayName("CPU dispatch work and intentional pacing wait remain separate")
    void testWorkAndWaitAccounting() {
        pacing.recordFrameHead(1_000_000_000L);
        pacing.recordDispatchWork(3_000_000L);
        pacing.recordWorkCompleted(1_010_000_000L);
        pacing.recordPacingWait(2_000_000L);

        assertEquals(10_000_000L, pacing.getLastWorkTimeNs());
        assertEquals(3_000_000L, pacing.getLastDispatchWorkTimeNs());
        assertEquals(2_000_000L, pacing.getLastWaitTimeNs());
        assertEquals(7_000_000L, pacing.getLastOtherWorkTimeNs());
    }
}
