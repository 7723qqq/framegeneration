package com.framegeneration.fsr3;

import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.ArrayDeque;

/**
 * Unit tests for {@link AdaptiveFramePacingController}.
 * Tests PID-based frame pacing, latency tracking, dynamic FPS targeting,
 * inference prediction, safety margin calculation, and fallback detection.
 * No native/JNI/Vulkan/Minecraft runtime dependencies.
 */
@SuppressWarnings("unused")
public class AdaptiveFramePacingControllerTest {

    private static final double DELTA = 1e-6;

    private AdaptiveFramePacingController controller;

    @BeforeEach
    void setUp() {
        controller = new AdaptiveFramePacingController(60.0);
    }

    // ========================================================================
    // Constructor and target FPS
    // ========================================================================

    @Test
    @DisplayName("Default constructor: 60 FPS target")
    void testDefaultConstructor() {
        AdaptiveFramePacingController ctrl = new AdaptiveFramePacingController();
        assertEquals(60.0, 1000.0 / ctrl.getTargetFrameTimeMs(), 1.0,
                "Default target should be approximately 60 FPS");
        assertTrue(ctrl.getTargetFrameTimeMs() > 0, "Target frame time must be positive");
    }

    @Test
    @DisplayName("Constructor: custom FPS computes correct target frame time")
    void testConstructorWithCustomFPS() {
        AdaptiveFramePacingController ctrl30 = new AdaptiveFramePacingController(30.0);
        assertEquals(1000.0 / 30.0, ctrl30.getTargetFrameTimeMs(), DELTA,
                "30 FPS target should be 33.33ms");

        AdaptiveFramePacingController ctrl120 = new AdaptiveFramePacingController(120.0);
        assertEquals(1000.0 / 120.0, ctrl120.getTargetFrameTimeMs(), DELTA,
                "120 FPS target should be 8.33ms");

        AdaptiveFramePacingController ctrl1 = new AdaptiveFramePacingController(1.0);
        assertEquals(1000.0, ctrl1.getTargetFrameTimeMs(), DELTA,
                "1 FPS target should be 1000ms (clamped to 1.0 FPS minimum)");
    }

    @Test
    @DisplayName("setTargetFPS: updates target frame time correctly")
    void testSetTargetFPS() {
        controller.setTargetFPS(144.0);
        assertEquals(1000.0 / 144.0, controller.getTargetFrameTimeMs(), DELTA,
                "144 FPS target should be ~6.94ms");

        controller.setTargetFPS(30.0);
        assertEquals(1000.0 / 30.0, controller.getTargetFrameTimeMs(), DELTA,
                "After switching to 30 FPS, target should be ~33.33ms");
    }

    @Test
    @DisplayName("setTargetFPS: clamps to minimum 1 FPS to avoid division by zero")
    void testSetTargetFPSMinimumClamp() {
        controller.setTargetFPS(0.0);
        assertEquals(1000.0, controller.getTargetFrameTimeMs(), DELTA,
                "0 FPS should be clamped to 1 FPS, giving 1000ms target");

        controller.setTargetFPS(-5.0);
        assertEquals(1000.0, controller.getTargetFrameTimeMs(), DELTA,
                "Negative FPS should be clamped to 1 FPS");
    }

    // ========================================================================
    // calculateWaitTime — PID-based frame pacing
    // ========================================================================

    @Test
    @DisplayName("calculateWaitTime: exact match returns 0 wait")
    void testCalculateWaitTimeExactMatch() {
        double target = controller.getTargetFrameTimeMs();
        double waitTime = controller.calculateWaitTime(target);
        assertEquals(0.0, waitTime, DELTA,
                "When actual frame time matches target, wait should be 0");
    }

    @Test
    @DisplayName("calculateWaitTime: frame faster than target returns positive wait")
    void testCalculateWaitTimeFrameTooFast() {
        double target = controller.getTargetFrameTimeMs();
        double fasterTime = target * 0.5; // 50% faster
        double waitTime = controller.calculateWaitTime(fasterTime);
        assertTrue(waitTime > 0, "Wait time should be positive when frame is faster than target");
    }

    @Test
    @DisplayName("calculateWaitTime: frame slower than target returns 0 (cannot wait negative)")
    void testCalculateWaitTimeFrameTooSlow() {
        double target = controller.getTargetFrameTimeMs();
        double slowerTime = target * 2.0; // 2x slower
        double waitTime = controller.calculateWaitTime(slowerTime);
        assertEquals(0.0, waitTime, DELTA,
                "Wait time should be 0 when frame is already slower than target");
    }

    @Test
    @DisplayName("calculateWaitTime: PID adjustment is clamped to [-5, 5]")
    void testCalculateWaitTimeAdjustmentClamped() throws Exception {
        // Drive a large error repeatedly to push the PID terms high
        for (int i = 0; i < 15; i++) {
            controller.calculateWaitTime(100.0); // far above target
        }

        double adjustment = controller.getCurrentAdjustment();
        assertTrue(adjustment >= -5.0 && adjustment <= 5.0,
                "PID adjustment must be clamped to [-5, 5]; got " + adjustment);
    }

    @Test
    @DisplayName("calculateWaitTime: multiple calls stabilize adjustment")
    void testCalculateWaitTimeStabilization() {
        double target = controller.getTargetFrameTimeMs();
        // Feed consistent frame times slightly below target
        for (int i = 0; i < 20; i++) {
            controller.calculateWaitTime(target - 1.0);
        }
        // After cycling, the adjustment should be within range
        double adj = controller.getCurrentAdjustment();
        assertTrue(adj >= -5.0 && adj <= 5.0,
                "Adjustment must remain in clamped range after multiple calls; got " + adj);
    }

    // ========================================================================
    // getCurrentAdjustment
    // ========================================================================

    @Test
    @DisplayName("getCurrentAdjustment: initial value is 0")
    void testCurrentAdjustmentInitial() {
        assertEquals(0.0, controller.getCurrentAdjustment(), DELTA,
                "Initial adjustment must be 0.0");
    }

    @Test
    @DisplayName("getCurrentAdjustment: updates after calculateWaitTime")
    void testCurrentAdjustmentAfterWaitCalculation() {
        controller.calculateWaitTime(5.0);
        // After a single call with a fast frame, P-term is non-zero
        assertNotEquals(0.0, controller.getCurrentAdjustment(),
                "Adjustment should be non-zero after a calculateWaitTime call");
    }

    // ========================================================================
    // recordInferenceTime and prediction
    // ========================================================================

    @Test
    @DisplayName("recordInferenceTime: updates predicted inference time")
    void testRecordInferenceTimeUpdatesPrediction() {
        assertEquals(4.0, controller.getPredictedInferenceMs(), DELTA,
                "Initial prediction should be 4.0ms");

        controller.recordInferenceTime(8.5);
        // P90 of a single value is that value itself
        assertEquals(8.5, controller.getPredictedInferenceMs(), DELTA,
                "Prediction should match the last recorded value");
    }

    @Test
    @DisplayName("recordInferenceTime: multiple records converge to P90")
    void testRecordInferenceTimeP90() {
        // Record 9 values of 3.0 and 1 value of 10.0 = 10 total
        // P90 index = (int)(10 * 0.9) = 9, sorted[9] = 10.0
        for (int i = 0; i < 9; i++) {
            controller.recordInferenceTime(3.0);
        }
        controller.recordInferenceTime(10.0);

        assertEquals(10.0, controller.getPredictedInferenceMs(), DELTA,
                "P90 prediction should be the 90th percentile value");
    }

    @Test
    @DisplayName("recordInferenceTime: history is capped at 30 entries")
    void testRecordInferenceTimeHistoryCapped() throws Exception {
        // Record 35 entries — last 30 should be kept
        for (int i = 0; i < 35; i++) {
            controller.recordInferenceTime(5.0 + (i % 5));
        }

        Field historyField = AdaptiveFramePacingController.class.getDeclaredField("inferenceHistory");
        historyField.setAccessible(true);
        @SuppressWarnings("unchecked")
        ArrayDeque<Double> history = (ArrayDeque<Double>) historyField.get(controller);
        assertEquals(30, history.size(), "Inference history should be capped at 30 entries");
    }

    // ========================================================================
    // isInferenceStable
    // ========================================================================

    @Test
    @DisplayName("isInferenceStable: returns true when history has fewer than 10 entries")
    void testInferenceStableFewEntries() {
        for (int i = 0; i < 5; i++) {
            controller.recordInferenceTime(4.0);
        }
        assertTrue(controller.isInferenceStable(),
                "Stability should return true when history has fewer than 10 entries");
    }

    @Test
    @DisplayName("isInferenceStable: returns true when variance is low")
    void testInferenceStableLowVariance() {
        for (int i = 0; i < 15; i++) {
            controller.recordInferenceTime(4.0 + (i % 3) * 0.5); // 4.0, 4.5, 5.0
        }
        // Max range = 1.0, which is < 2.0
        assertTrue(controller.isInferenceStable(),
                "Stability should be true when max-min < 2.0ms");
    }

    @Test
    @DisplayName("isInferenceStable: returns false when variance is high")
    void testInferenceStableHighVariance() {
        for (int i = 0; i < 15; i++) {
            controller.recordInferenceTime(4.0 + (i % 2) * 5.0); // 4.0, 9.0
        }
        // Max range = 5.0, which is > 2.0
        assertFalse(controller.isInferenceStable(),
                "Stability should be false when max-min >= 2.0ms");
    }

    // ========================================================================
    // calculateSafetyMargin
    // ========================================================================

    @Test
    @DisplayName("calculateSafetyMargin: returns positive margin")
    void testCalculateSafetyMarginPositive() {
        double margin = controller.calculateSafetyMargin();
        assertTrue(margin > 0, "Safety margin must be positive");
        // Base margin = 0.5, inference margin = 4.0 * 0.2 = 0.8, jitter (no frames) = 0
        // Total = 0.5 + 0.8 + 0.0 = 1.3
        assertEquals(1.3, margin, 0.1, "Safety margin should be approximately 1.3ms with defaults");
    }

    @Test
    @DisplayName("calculateSafetyMargin: increases with higher inference time")
    void testCalculateSafetyMarginWithInference() {
        controller.recordInferenceTime(20.0);
        double margin = controller.calculateSafetyMargin();
        // Base = 0.5, inference margin = 20.0 * 0.2 = 4.0, jitter = 0
        // Total = 0.5 + 4.0 + 0.0 = 4.5
        assertTrue(margin > 3.0, "Safety margin should grow with higher inference time");
    }

    // ========================================================================
    // getAnalyzer
    // ========================================================================

    @Test
    @DisplayName("getAnalyzer: returns non-null analyzer")
    void testGetAnalyzerNonNull() {
        assertNotNull(controller.getAnalyzer(), "Analyzer must not be null");
    }

    @Test
    @DisplayName("getAnalyzer: returns the same instance across calls")
    void testGetAnalyzerSameInstance() {
        FramePacingAnalyzer analyzer1 = controller.getAnalyzer();
        FramePacingAnalyzer analyzer2 = controller.getAnalyzer();
        assertSame(analyzer1, analyzer2, "Analyzer should be the same instance");
    }

    // ========================================================================
    // reset
    // ========================================================================

    @Test
    @DisplayName("reset: clears state but preserves target FPS")
    void testReset() {
        controller.setTargetFPS(144.0);
        controller.calculateWaitTime(5.0);
        controller.recordInferenceTime(12.0);

        // Verify state was modified
        double targetBeforeReset = controller.getTargetFrameTimeMs();
        assertNotEquals(1000.0 / 60.0, targetBeforeReset, "Target should be changed");
        assertNotEquals(0.0, controller.getCurrentAdjustment(), "Adjustment should be non-zero");

        controller.reset();

        // reset() preserves target FPS, but clears adjustment and prediction
        assertEquals(targetBeforeReset, controller.getTargetFrameTimeMs(), DELTA,
                "Target FPS should be preserved after reset");
        assertEquals(0.0, controller.getCurrentAdjustment(), DELTA,
                "Adjustment should reset to 0");
        assertEquals(4.0, controller.getPredictedInferenceMs(), DELTA,
                "Predicted inference should reset to 4.0ms");
    }

    @Test
    @DisplayName("reset: clears error and inference history")
    void testResetClearsHistory() throws Exception {
        // Populate history
        for (int i = 0; i < 10; i++) {
            controller.calculateWaitTime(16.0);
            controller.recordInferenceTime(5.0);
        }

        controller.reset();

        // Access private errorHistory to verify it's empty
        Field errorHistoryField = AdaptiveFramePacingController.class.getDeclaredField("errorHistory");
        errorHistoryField.setAccessible(true);
        @SuppressWarnings("unchecked")
        ArrayDeque<Double> errorHistory = (ArrayDeque<Double>) errorHistoryField.get(controller);
        assertTrue(errorHistory.isEmpty(), "Error history should be empty after reset");

        Field inferenceHistoryField = AdaptiveFramePacingController.class.getDeclaredField("inferenceHistory");
        inferenceHistoryField.setAccessible(true);
        @SuppressWarnings("unchecked")
        ArrayDeque<Double> inferenceHistory = (ArrayDeque<Double>) inferenceHistoryField.get(controller);
        assertTrue(inferenceHistory.isEmpty(), "Inference history should be empty after reset");
    }

    // ========================================================================
    // calculateOptimalPresentTime
    // ========================================================================

    @Test
    @DisplayName("calculateOptimalPresentTime: returns positive wait time when work is fast")
    void testCalculateOptimalPresentTimeFast() {
        double waitTime = controller.calculateOptimalPresentTime(0L, 5_000_000L, 2_000_000L);
        // Total work = 7ms, safety margin ~1.3ms, target = 16.67ms
        // wait = 16.67 - 1.3 - 7.0 = ~8.37ms
        assertTrue(waitTime > 5.0, "Wait time should be positive when total work is under target");
    }

    @Test
    @DisplayName("calculateOptimalPresentTime: returns 0 when work exceeds target")
    void testCalculateOptimalPresentTimeSlow() {
        double waitTime = controller.calculateOptimalPresentTime(0L, 50_000_000L, 20_000_000L);
        // Total work = 70ms, safety margin ~1.3ms, target = 16.67ms
        // wait = 16.67 - 1.3 - 70.0 = negative, clamped to 0
        assertEquals(0.0, waitTime, DELTA,
                "Wait time should be 0 when total work exceeds target frame time");
    }

    // ========================================================================
    // shouldTriggerFallback
    // ========================================================================

    @Test
    @DisplayName("shouldTriggerFallback: returns false when performance is good")
    void testShouldTriggerFallbackFalse() {
        // Record some good frame times
        FramePacingAnalyzer analyzer = controller.getAnalyzer();
        for (int i = 0; i < 10; i++) {
            FramePacingAnalyzer.FrameRecord record = new FramePacingAnalyzer.FrameRecord();
            record.startTimeNs = i * 16_670_000L;
            record.renderTimeNs = 5_000_000L;
            record.fsrInferenceNs = 3_000_000L;
            record.totalFrameTimeNs = 15_000_000L;
            analyzer.recordFrame(record);
        }
        assertFalse(controller.shouldTriggerFallback(),
                "Fallback should not trigger when performance is good");
    }

    @Test
    @DisplayName("shouldTriggerFallback: returns true when average inference time exceeds 8ms")
    void testShouldTriggerFallbackHighInference() {
        FramePacingAnalyzer analyzer = controller.getAnalyzer();
        for (int i = 0; i < 10; i++) {
            FramePacingAnalyzer.FrameRecord record = new FramePacingAnalyzer.FrameRecord();
            record.startTimeNs = i * 16_670_000L;
            record.renderTimeNs = 5_000_000L;
            record.fsrInferenceNs = 10_000_000L; // 10ms > 8ms threshold
            record.totalFrameTimeNs = 18_000_000L;
            analyzer.recordFrame(record);
        }
        assertTrue(controller.shouldTriggerFallback(),
                "Fallback should trigger when average inference time exceeds 8ms");
    }

    @Test
    @DisplayName("shouldTriggerFallback: returns true when P95 frame time exceeds 2x target")
    void testShouldTriggerFallbackHighP95() {
        FramePacingAnalyzer analyzer = controller.getAnalyzer();
        // 10 frames: 9 normal, 1 very slow
        for (int i = 0; i < 9; i++) {
            FramePacingAnalyzer.FrameRecord record = new FramePacingAnalyzer.FrameRecord();
            record.startTimeNs = i * 16_670_000L;
            record.renderTimeNs = 5_000_000L;
            record.fsrInferenceNs = 3_000_000L;
            record.totalFrameTimeNs = 15_000_000L;
            analyzer.recordFrame(record);
        }
        // 1 very slow frame — P95 = 40ms > 2 * 16.67ms = 33.33ms
        FramePacingAnalyzer.FrameRecord slowRecord = new FramePacingAnalyzer.FrameRecord();
        slowRecord.startTimeNs = 9 * 16_670_000L;
        slowRecord.renderTimeNs = 5_000_000L;
        slowRecord.fsrInferenceNs = 3_000_000L;
        slowRecord.totalFrameTimeNs = 40_000_000L;
        analyzer.recordFrame(slowRecord);

        // With 10 frames, P95 index = 9 (0-indexed), the 10th frame = 40ms
        assertTrue(controller.shouldTriggerFallback(),
                "Fallback should trigger when P95 frame time exceeds 2x target");
    }

    @Test
    @DisplayName("shouldTriggerFallback: returns true when jitter exceeds 50% of target")
    void testShouldTriggerFallbackHighJitter() {
        FramePacingAnalyzer analyzer = controller.getAnalyzer();
        // Record frames with wildly varying intervals to create jitter
        for (int i = 0; i < 10; i++) {
            FramePacingAnalyzer.FrameRecord record = new FramePacingAnalyzer.FrameRecord();
            record.startTimeNs = (i % 2 == 0) ? i * 16_670_000L : i * 50_000_000L;
            record.renderTimeNs = 5_000_000L;
            record.fsrInferenceNs = 3_000_000L;
            record.totalFrameTimeNs = 15_000_000L;
            analyzer.recordFrame(record);
        }
        assertTrue(controller.shouldTriggerFallback(),
                "Fallback should trigger when jitter exceeds 50% of target frame time");
    }

    // ========================================================================
    // readPIDProperty — via reflection
    // ========================================================================

    @Test
    @DisplayName("readPIDProperty: uses system property when set")
    void testReadPIDPropertyFromSystem() throws Exception {
        String key = "fsr3.test.pid.kp";
        System.setProperty(key, "0.5");
        try {
            Method readMethod = AdaptiveFramePacingController.class.getDeclaredMethod(
                    "readPIDProperty", String.class, double.class);
            readMethod.setAccessible(true);
            double result = (double) readMethod.invoke(null, key, 0.3);
            assertEquals(0.5, result, DELTA,
                    "Should read the system property value");
        } finally {
            System.clearProperty(key);
        }
    }

    @Test
    @DisplayName("readPIDProperty: clamps to [0.0, 5.0] range")
    void testReadPIDPropertyClamping() throws Exception {
        String key = "fsr3.test.pid.clamp";
        Method readMethod = AdaptiveFramePacingController.class.getDeclaredMethod(
                "readPIDProperty", String.class, double.class);
        readMethod.setAccessible(true);

        // Test high clamp
        System.setProperty(key, "10.0");
        try {
            double result = (double) readMethod.invoke(null, key, 0.3);
            assertEquals(5.0, result, DELTA,
                    "Should clamp to 5.0 maximum");
        } finally {
            System.clearProperty(key);
        }

        // Test low clamp
        System.setProperty(key, "-3.0");
        try {
            double result = (double) readMethod.invoke(null, key, 0.3);
            assertEquals(0.0, result, DELTA,
                    "Should clamp to 0.0 minimum");
        } finally {
            System.clearProperty(key);
        }
    }

    @Test
    @DisplayName("readPIDProperty: falls back to default when property is missing")
    void testReadPIDPropertyMissing() throws Exception {
        Method readMethod = AdaptiveFramePacingController.class.getDeclaredMethod(
                "readPIDProperty", String.class, double.class);
        readMethod.setAccessible(true);

        // Using a key that doesn't exist
        double result = (double) readMethod.invoke(null, "fsr3.nonexistent.key", 0.42);
        assertEquals(0.42, result, DELTA,
                "Should return default when property is missing");
    }

    @Test
    @DisplayName("readPIDProperty: falls back to default when property is malformed")
    void testReadPIDPropertyMalformed() throws Exception {
        String key = "fsr3.test.pid.malformed";
        System.setProperty(key, "not-a-number");
        try {
            Method readMethod = AdaptiveFramePacingController.class.getDeclaredMethod(
                    "readPIDProperty", String.class, double.class);
            readMethod.setAccessible(true);
            double result = (double) readMethod.invoke(null, key, 0.77);
            assertEquals(0.77, result, DELTA,
                    "Should return default when property is malformed");
        } finally {
            System.clearProperty(key);
        }
    }

    @Test
    @DisplayName("readPIDProperty: falls back to default when property is empty")
    void testReadPIDPropertyEmpty() throws Exception {
        String key = "fsr3.test.pid.empty";
        System.setProperty(key, "");
        try {
            Method readMethod = AdaptiveFramePacingController.class.getDeclaredMethod(
                    "readPIDProperty", String.class, double.class);
            readMethod.setAccessible(true);
            double result = (double) readMethod.invoke(null, key, 0.99);
            assertEquals(0.99, result, DELTA,
                    "Should return default when property is empty");
        } finally {
            System.clearProperty(key);
        }
    }

    // ========================================================================
    // PID gains from constructor (via System properties)
    // ========================================================================

    @Test
    @DisplayName("Constructor: reads PID gains from system properties")
    void testConstructorReadsPIDProperties() {
        System.setProperty("fsr3.pid.kp", "0.5");
        System.setProperty("fsr3.pid.ki", "0.2");
        System.setProperty("fsr3.pid.kd", "0.1");
        try {
            AdaptiveFramePacingController customCtrl = new AdaptiveFramePacingController(60.0);
            // Verify the controller works with custom PID gains by checking behavior
            double target = customCtrl.getTargetFrameTimeMs();
            customCtrl.calculateWaitTime(target - 5.0);
            double adj = customCtrl.getCurrentAdjustment();
            // With higher KP, the P-term should be larger for the same error
            assertTrue(adj != 0.0, "Adjustment should be non-zero with custom PID gains");
        } finally {
            System.clearProperty("fsr3.pid.kp");
            System.clearProperty("fsr3.pid.ki");
            System.clearProperty("fsr3.pid.kd");
        }
    }
}