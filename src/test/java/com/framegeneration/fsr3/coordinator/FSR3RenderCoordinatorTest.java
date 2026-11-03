package com.framegeneration.fsr3.coordinator;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.lang.reflect.Method;

/**
 * Unit tests for {@link FSR3RenderCoordinator}.
 *
 * <p>Covers the inner enums ({@link FSR3RenderCoordinator.InitStage},
 * {@link FSR3RenderCoordinator.DegradationLevel},
 * {@link FSR3RenderCoordinator.ErrorType}), the {@link DiagnosticInfo} data class,
 * singleton identity, and the degradation/error-recovery logic.
 * Native/Vulkan/GPU paths are <b>not</b> exercised here — those require a
 * Minecraft 1.20.1 + GPU driver environment.</p>
 */
public class FSR3RenderCoordinatorTest {

    @BeforeEach
    void resetSingletonState() {
        // NOTE: FSR3RenderCoordinator is a singleton shared across tests.
        // reset() only clears plain fields (test-safe) so each test starts
        // from NOT_STARTED/NONE regardless of execution order.
        FSR3RenderCoordinator.getInstance().reset();
    }

    // ========================================================================
    // InitStage enum
    // ========================================================================

    @Test
    @DisplayName("InitStage: eight ordered stages from NOT_STARTED to FAILED")
    void testInitStageValues() {
        FSR3RenderCoordinator.InitStage[] stages = FSR3RenderCoordinator.InitStage.values();
        assertEquals(8, stages.length, "InitStage should have 8 entries");

        // Verify distinct values
        assertEquals(FSR3RenderCoordinator.InitStage.NOT_STARTED, stages[0]);
        assertEquals(FSR3RenderCoordinator.InitStage.NATIVE_CHECKED, stages[1]);
        assertEquals(FSR3RenderCoordinator.InitStage.GPU_INIT, stages[2]);
        assertEquals(FSR3RenderCoordinator.InitStage.WINDOW_INIT, stages[3]);
        assertEquals(FSR3RenderCoordinator.InitStage.PIPELINE_INIT, stages[4]);
        assertEquals(FSR3RenderCoordinator.InitStage.RENDERER_INIT, stages[5]);
        assertEquals(FSR3RenderCoordinator.InitStage.READY, stages[6]);
        assertEquals(FSR3RenderCoordinator.InitStage.FAILED, stages[7]);
    }

    @Test
    @DisplayName("InitStage: ordinal order matches expected lifecycle")
    void testInitStageOrdinals() {
        assertTrue(FSR3RenderCoordinator.InitStage.NOT_STARTED.ordinal() <
                   FSR3RenderCoordinator.InitStage.NATIVE_CHECKED.ordinal());
        assertTrue(FSR3RenderCoordinator.InitStage.NATIVE_CHECKED.ordinal() <
                   FSR3RenderCoordinator.InitStage.GPU_INIT.ordinal());
        assertTrue(FSR3RenderCoordinator.InitStage.GPU_INIT.ordinal() <
                   FSR3RenderCoordinator.InitStage.WINDOW_INIT.ordinal());
        assertTrue(FSR3RenderCoordinator.InitStage.WINDOW_INIT.ordinal() <
                   FSR3RenderCoordinator.InitStage.PIPELINE_INIT.ordinal());
        assertTrue(FSR3RenderCoordinator.InitStage.PIPELINE_INIT.ordinal() <
                   FSR3RenderCoordinator.InitStage.RENDERER_INIT.ordinal());
        assertTrue(FSR3RenderCoordinator.InitStage.RENDERER_INIT.ordinal() <
                   FSR3RenderCoordinator.InitStage.READY.ordinal());
        assertTrue(FSR3RenderCoordinator.InitStage.READY.ordinal() <
                   FSR3RenderCoordinator.InitStage.FAILED.ordinal());
    }

    // ========================================================================
    // DegradationLevel enum
    // ========================================================================

    @Test
    @DisplayName("DegradationLevel: five levels with correct severity integers")
    void testDegradationLevelValues() {
        FSR3RenderCoordinator.DegradationLevel[] levels =
            FSR3RenderCoordinator.DegradationLevel.values();
        assertEquals(5, levels.length, "DegradationLevel should have 5 entries");

        assertEquals(0, FSR3RenderCoordinator.DegradationLevel.NONE.getLevel());
        assertEquals(1, FSR3RenderCoordinator.DegradationLevel.GRACEful.getLevel());
        assertEquals(2, FSR3RenderCoordinator.DegradationLevel.MINIMAL.getLevel());
        assertEquals(3, FSR3RenderCoordinator.DegradationLevel.FALLBACK.getLevel());
        assertEquals(4, FSR3RenderCoordinator.DegradationLevel.DISABLED.getLevel());
    }

    @Test
    @DisplayName("DegradationLevel.isWorseThan: comparison logic")
    void testDegradationLevelIsWorseThan() {
        FSR3RenderCoordinator.DegradationLevel none =
            FSR3RenderCoordinator.DegradationLevel.NONE;
        FSR3RenderCoordinator.DegradationLevel graceful =
            FSR3RenderCoordinator.DegradationLevel.GRACEful;
        FSR3RenderCoordinator.DegradationLevel minimal =
            FSR3RenderCoordinator.DegradationLevel.MINIMAL;
        FSR3RenderCoordinator.DegradationLevel fallback =
            FSR3RenderCoordinator.DegradationLevel.FALLBACK;
        FSR3RenderCoordinator.DegradationLevel disabled =
            FSR3RenderCoordinator.DegradationLevel.DISABLED;

        // Higher level is worse than lower level
        assertTrue(graceful.isWorseThan(none));
        assertTrue(minimal.isWorseThan(graceful));
        assertTrue(fallback.isWorseThan(minimal));
        assertTrue(disabled.isWorseThan(fallback));

        // Equal level is not worse
        assertFalse(none.isWorseThan(none));
        assertFalse(graceful.isWorseThan(graceful));

        // Lower level is not worse than higher level
        assertFalse(none.isWorseThan(graceful));
        assertFalse(minimal.isWorseThan(fallback));
    }

    // ========================================================================
    // ErrorType enum
    // ========================================================================

    @Test
    @DisplayName("ErrorType: ten known error types with non-null descriptions")
    void testErrorTypeValues() {
        FSR3RenderCoordinator.ErrorType[] types =
            FSR3RenderCoordinator.ErrorType.values();
        assertEquals(10, types.length, "ErrorType should have 10 entries");

        for (FSR3RenderCoordinator.ErrorType type : types) {
            assertNotNull(type.getDescription(), "Description must not be null");
            assertFalse(type.getDescription().isEmpty(), "Description must not be empty");
        }
    }

    @Test
    @DisplayName("ErrorType.getDescription: returns correct error messages")
    void testErrorTypeDescriptions() {
        assertEquals("Native library failed to load",
            FSR3RenderCoordinator.ErrorType.NATIVE_LOAD_FAILURE.getDescription());
        assertEquals("GPU initialization failed",
            FSR3RenderCoordinator.ErrorType.GPU_INIT_FAILURE.getDescription());
        assertEquals("Window initialization failed",
            FSR3RenderCoordinator.ErrorType.WINDOW_INIT_FAILURE.getDescription());
        assertEquals("Render pipeline initialization failed",
            FSR3RenderCoordinator.ErrorType.PIPELINE_INIT_FAILURE.getDescription());
        assertEquals("Renderer initialization failed",
            FSR3RenderCoordinator.ErrorType.RENDERER_INIT_FAILURE.getDescription());
        assertEquals("Resolution change handling failed",
            FSR3RenderCoordinator.ErrorType.RESOLUTION_FAILURE.getDescription());
        assertEquals("Frame processing failed",
            FSR3RenderCoordinator.ErrorType.FRAME_FAILURE.getDescription());
        assertEquals("Memory allocation failed",
            FSR3RenderCoordinator.ErrorType.MEMORY_FAILURE.getDescription());
        assertEquals("Vulkan device lost",
            FSR3RenderCoordinator.ErrorType.DEVICE_LOST.getDescription());
        assertEquals("Unknown error",
            FSR3RenderCoordinator.ErrorType.UNKNOWN.getDescription());
    }

    @Test
    @DisplayName("ErrorType.name: enum names are unique and descriptive")
    void testErrorTypeNames() {
        FSR3RenderCoordinator.ErrorType[] types =
            FSR3RenderCoordinator.ErrorType.values();
        for (int i = 0; i < types.length; i++) {
            for (int j = i + 1; j < types.length; j++) {
                assertNotEquals(types[i].name(), types[j].name(),
                    "ErrorType names must be unique");
            }
        }
    }

    // ========================================================================
    // Singleton
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns identical singleton across calls")
    void testSingletonIdentity() {
        FSR3RenderCoordinator a = FSR3RenderCoordinator.getInstance();
        FSR3RenderCoordinator b = FSR3RenderCoordinator.getInstance();
        assertSame(a, b, "Multiple getInstance() calls must return the same object");
        assertNotNull(a, "Singleton must not be null");
    }

    // ========================================================================
    // Initial state
    // ========================================================================

    @Test
    @DisplayName("Initial state: NOT_STARTED, NONE degradation, no errors")
    void testInitialState() {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        assertEquals(FSR3RenderCoordinator.InitStage.NOT_STARTED,
            coordinator.getCurrentStage(), "Should start at NOT_STARTED");
        assertEquals(FSR3RenderCoordinator.DegradationLevel.NONE,
            coordinator.getDegradationLevel(), "Should start with NONE degradation");
        assertNull(coordinator.getLastErrorType(), "Should have no error initially");
        assertNull(coordinator.getLastErrorMessage(), "Should have no error message initially");
        assertFalse(coordinator.isReady(), "Should not be ready initially");
        assertTrue(coordinator.isHealthy(), "NONE degradation should be healthy");
    }

    @Test
    @DisplayName("isHealthy: GRACEful is still healthy, MINIMAL+ is not")
    void testIsHealthyBoundaries() {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        // Default state: NONE -> healthy
        assertTrue(coordinator.isHealthy());

        // Test via reflection: set degradation level and check isHealthy
        setDegradationLevel(coordinator, FSR3RenderCoordinator.DegradationLevel.GRACEful);
        assertTrue(coordinator.isHealthy(), "GRACEful should still be considered healthy");

        setDegradationLevel(coordinator, FSR3RenderCoordinator.DegradationLevel.MINIMAL);
        assertFalse(coordinator.isHealthy(), "MINIMAL should NOT be healthy");

        setDegradationLevel(coordinator, FSR3RenderCoordinator.DegradationLevel.FALLBACK);
        assertFalse(coordinator.isHealthy(), "FALLBACK should NOT be healthy");

        setDegradationLevel(coordinator, FSR3RenderCoordinator.DegradationLevel.DISABLED);
        assertFalse(coordinator.isHealthy(), "DISABLED should NOT be healthy");

        // Reset
        resetCoordinator(coordinator);
    }

    // ========================================================================
    // handleDegradation (via reflection)
    // ========================================================================

    @Test
    @DisplayName("handleDegradation: NONE -> GRACEful disables frame generation")
    void testHandleDegradationGraceful() throws Exception {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        resetCoordinator(coordinator);

        // Set frameGenerationEnabled to true first
        setField(coordinator, "frameGenerationEnabled", true);
        assertTrue(getFieldBoolean(coordinator, "frameGenerationEnabled"),
            "frameGenerationEnabled should start true");

        invokeHandleDegradation(coordinator, FSR3RenderCoordinator.DegradationLevel.GRACEful);

        assertEquals(FSR3RenderCoordinator.DegradationLevel.GRACEful,
            coordinator.getDegradationLevel(), "Degradation level should be GRACEful");
        assertFalse(getFieldBoolean(coordinator, "frameGenerationEnabled"),
            "frameGenerationEnabled should be false after GRACEful degradation");
    }

    @Test
    @DisplayName("handleDegradation: NONE -> MINIMAL reduces settings")
    void testHandleDegradationMinimal() throws Exception {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        resetCoordinator(coordinator);

        invokeHandleDegradation(coordinator, FSR3RenderCoordinator.DegradationLevel.MINIMAL);

        assertEquals(FSR3RenderCoordinator.DegradationLevel.MINIMAL,
            coordinator.getDegradationLevel(), "Degradation level should be MINIMAL");
    }

    @Test
    @DisplayName("handleDegradation: NONE -> DISABLED sets stage to FAILED")
    void testHandleDegradationDisabled() throws Exception {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        resetCoordinator(coordinator);

        invokeHandleDegradation(coordinator, FSR3RenderCoordinator.DegradationLevel.DISABLED);

        assertEquals(FSR3RenderCoordinator.DegradationLevel.DISABLED,
            coordinator.getDegradationLevel(), "Degradation level should be DISABLED");
        assertEquals(FSR3RenderCoordinator.InitStage.FAILED,
            coordinator.getCurrentStage(), "Stage should be FAILED after DISABLED");
    }

    @Test
    @DisplayName("handleDegradation: weaker degradation does not downgrade current level")
    void testHandleDegradationNoDowngrade() throws Exception {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        resetCoordinator(coordinator);

        // First set to MINIMAL
        invokeHandleDegradation(coordinator, FSR3RenderCoordinator.DegradationLevel.MINIMAL);
        assertEquals(FSR3RenderCoordinator.DegradationLevel.MINIMAL,
            coordinator.getDegradationLevel());

        // Then try to set to GRACEful (level 1 < 2) — should be ignored
        invokeHandleDegradation(coordinator, FSR3RenderCoordinator.DegradationLevel.GRACEful);
        assertEquals(FSR3RenderCoordinator.DegradationLevel.MINIMAL,
            coordinator.getDegradationLevel(),
            "Weaker degradation should not downgrade the current level");
    }

    @Test
    @DisplayName("handleDegradation: same level does not change state")
    void testHandleDegradationSameLevel() throws Exception {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        resetCoordinator(coordinator);

        // Set to GRACEful
        invokeHandleDegradation(coordinator, FSR3RenderCoordinator.DegradationLevel.GRACEful);
        assertEquals(FSR3RenderCoordinator.DegradationLevel.GRACEful,
            coordinator.getDegradationLevel());

        // Same level again — should be a no-op
        invokeHandleDegradation(coordinator, FSR3RenderCoordinator.DegradationLevel.GRACEful);
        assertEquals(FSR3RenderCoordinator.DegradationLevel.GRACEful,
            coordinator.getDegradationLevel(),
            "Same degradation level should be a no-op");
    }

    // ========================================================================
    // DiagnosticInfo inner class
    // ========================================================================

    @Test
    @DisplayName("DiagnosticInfo: constructor stores all fields correctly")
    void testDiagnosticInfoConstructor() {
        FSR3RenderCoordinator.DiagnosticInfo info =
            new FSR3RenderCoordinator.DiagnosticInfo(
                FSR3RenderCoordinator.InitStage.READY,
                FSR3RenderCoordinator.DegradationLevel.NONE,
                null, null,
                100L, 95L, 5L,
                1,
                1280, 720, 1920, 1080,
                true, true,
                5000L, 16L
            );

        assertEquals(FSR3RenderCoordinator.InitStage.READY, info.stage);
        assertEquals(FSR3RenderCoordinator.DegradationLevel.NONE, info.degradationLevel);
        assertNull(info.lastErrorType);
        assertNull(info.lastErrorMessage);
        assertEquals(100L, info.totalFrames);
        assertEquals(95L, info.successfulFrames);
        assertEquals(5L, info.failedFrames);
        assertEquals(1, info.initAttempts);
        assertEquals(1280, info.renderWidth);
        assertEquals(720, info.renderHeight);
        assertEquals(1920, info.displayWidth);
        assertEquals(1080, info.displayHeight);
        assertTrue(info.zeroCopyEnabled);
        assertTrue(info.frameGenerationEnabled);
        assertEquals(5000L, info.uptimeMs);
        assertEquals(16L, info.timeSinceLastFrame);
    }

    @Test
    @DisplayName("DiagnosticInfo: constructor with error fields")
    void testDiagnosticInfoWithError() {
        FSR3RenderCoordinator.DiagnosticInfo info =
            new FSR3RenderCoordinator.DiagnosticInfo(
                FSR3RenderCoordinator.InitStage.FAILED,
                FSR3RenderCoordinator.DegradationLevel.FALLBACK,
                FSR3RenderCoordinator.ErrorType.NATIVE_LOAD_FAILURE,
                "DLL not found",
                0L, 0L, 0L,
                3,
                0, 0, 0, 0,
                false, false,
                0L, 0L
            );

        assertEquals(FSR3RenderCoordinator.InitStage.FAILED, info.stage);
        assertEquals(FSR3RenderCoordinator.DegradationLevel.FALLBACK, info.degradationLevel);
        assertEquals(FSR3RenderCoordinator.ErrorType.NATIVE_LOAD_FAILURE, info.lastErrorType);
        assertEquals("DLL not found", info.lastErrorMessage);
    }

    @Test
    @DisplayName("DiagnosticInfo.getSuccessRate: zero frames returns 100%")
    void testDiagnosticInfoGetSuccessRateZero() {
        FSR3RenderCoordinator.DiagnosticInfo info =
            new FSR3RenderCoordinator.DiagnosticInfo(
                FSR3RenderCoordinator.InitStage.NOT_STARTED,
                FSR3RenderCoordinator.DegradationLevel.NONE,
                null, null,
                0L, 0L, 0L,
                0,
                0, 0, 0, 0,
                false, false,
                0L, 0L
            );

        assertEquals(100.0f, info.getSuccessRate(), 1e-6f,
            "getSuccessRate with zero totalFrames should return 100%");
    }

    @Test
    @DisplayName("DiagnosticInfo.getSuccessRate: all frames successful")
    void testDiagnosticInfoGetSuccessRateAllSuccess() {
        FSR3RenderCoordinator.DiagnosticInfo info =
            new FSR3RenderCoordinator.DiagnosticInfo(
                FSR3RenderCoordinator.InitStage.READY,
                FSR3RenderCoordinator.DegradationLevel.NONE,
                null, null,
                50L, 50L, 0L,
                1,
                1280, 720, 1920, 1080,
                true, true,
                10000L, 100L
            );

        assertEquals(100.0f, info.getSuccessRate(), 1e-6f,
            "All successful frames should yield 100%");
    }

    @Test
    @DisplayName("DiagnosticInfo.getSuccessRate: partial success")
    void testDiagnosticInfoGetSuccessRatePartial() {
        FSR3RenderCoordinator.DiagnosticInfo info =
            new FSR3RenderCoordinator.DiagnosticInfo(
                FSR3RenderCoordinator.InitStage.READY,
                FSR3RenderCoordinator.DegradationLevel.NONE,
                null, null,
                100L, 75L, 25L,
                1,
                1280, 720, 1920, 1080,
                true, true,
                10000L, 100L
            );

        assertEquals(75.0f, info.getSuccessRate(), 1e-6f,
            "75 out of 100 should yield 75%");
    }

    @Test
    @DisplayName("DiagnosticInfo.getSuccessRate: no successful frames")
    void testDiagnosticInfoGetSuccessRateZeroSuccess() {
        FSR3RenderCoordinator.DiagnosticInfo info =
            new FSR3RenderCoordinator.DiagnosticInfo(
                FSR3RenderCoordinator.InitStage.FAILED,
                FSR3RenderCoordinator.DegradationLevel.DISABLED,
                FSR3RenderCoordinator.ErrorType.NATIVE_LOAD_FAILURE,
                "DLL not found",
                10L, 0L, 10L,
                3,
                0, 0, 0, 0,
                false, false,
                0L, 0L
            );

        assertEquals(0.0f, info.getSuccessRate(), 1e-6f,
            "Zero successful frames should yield 0%");
    }

    @Test
    @DisplayName("DiagnosticInfo.toString: contains all key fields")
    void testDiagnosticInfoToString() {
        FSR3RenderCoordinator.DiagnosticInfo info =
            new FSR3RenderCoordinator.DiagnosticInfo(
                FSR3RenderCoordinator.InitStage.READY,
                FSR3RenderCoordinator.DegradationLevel.NONE,
                null, null,
                100L, 95L, 5L,
                1,
                1280, 720, 1920, 1080,
                true, true,
                5000L, 16L
            );

        String str = info.toString();
        assertTrue(str.contains("READY"), "toString should contain stage");
        assertTrue(str.contains("NONE"), "toString should contain degradation level");
        assertTrue(str.contains("100"), "toString should contain total frames");
        assertTrue(str.contains("95"), "toString should contain successful frames");
        assertTrue(str.contains("5"), "toString should contain failed frames");
        assertTrue(str.contains("1280"), "toString should contain render width");
        assertTrue(str.contains("720"), "toString should contain render height");
        assertTrue(str.contains("1920"), "toString should contain display width");
        assertTrue(str.contains("1080"), "toString should contain display height");
        assertTrue(str.contains("zeroCopy"), "toString should mention zeroCopy");
        assertTrue(str.contains("frameGen"), "toString should mention frameGen");
    }

    @Test
    @DisplayName("DiagnosticInfo.toString: with error info")
    void testDiagnosticInfoToStringWithError() {
        FSR3RenderCoordinator.DiagnosticInfo info =
            new FSR3RenderCoordinator.DiagnosticInfo(
                FSR3RenderCoordinator.InitStage.FAILED,
                FSR3RenderCoordinator.DegradationLevel.DISABLED,
                FSR3RenderCoordinator.ErrorType.NATIVE_LOAD_FAILURE,
                "DLL not found",
                0L, 0L, 0L,
                3,
                0, 0, 0, 0,
                false, false,
                0L, 0L
            );

        String str = info.toString();
        assertTrue(str.contains("NATIVE_LOAD_FAILURE"),
            "toString should contain error type name");
        assertTrue(str.contains("DLL not found"),
            "toString should contain error message");
    }

    // ========================================================================
    // getDiagnosticInfo
    // ========================================================================

    @Test
    @DisplayName("getDiagnosticInfo: returns DiagnosticInfo with current state")
    void testGetDiagnosticInfo() {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        resetCoordinator(coordinator);

        // Set some state via reflection
        setField(coordinator, "renderWidth", 1280);
        setField(coordinator, "renderHeight", 720);
        setField(coordinator, "displayWidth", 1920);
        setField(coordinator, "displayHeight", 1080);
        setField(coordinator, "frameGenerationEnabled", true);
        setField(coordinator, "zeroCopyEnabled", true);

        FSR3RenderCoordinator.DiagnosticInfo info = coordinator.getDiagnosticInfo();
        assertNotNull(info, "getDiagnosticInfo should not return null");
        assertEquals(FSR3RenderCoordinator.InitStage.NOT_STARTED, info.stage);
        assertEquals(FSR3RenderCoordinator.DegradationLevel.NONE, info.degradationLevel);
        assertEquals(1280, info.renderWidth);
        assertEquals(720, info.renderHeight);
        assertEquals(1920, info.displayWidth);
        assertEquals(1080, info.displayHeight);
        assertTrue(info.zeroCopyEnabled);
        assertTrue(info.frameGenerationEnabled);
        assertTrue(info.uptimeMs >= 0, "uptime must be non-negative");
        assertTrue(info.timeSinceLastFrame >= 0, "timeSinceLastFrame must be non-negative");
    }

    // ========================================================================
    // isFrameGenerationEnabled
    // ========================================================================

    @Test
    @DisplayName("isFrameGenerationEnabled: disabled when degradation >= GRACEful")
    void testIsFrameGenerationEnabledBoundaries() {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        resetCoordinator(coordinator);

        // With frameGenerationEnabled=true and NONE degradation -> should be enabled
        setField(coordinator, "frameGenerationEnabled", true);
        assertTrue(coordinator.isFrameGenerationEnabled(),
            "frameGen should be enabled with NONE degradation");

        // With GRACEful degradation -> should be disabled
        setDegradationLevel(coordinator, FSR3RenderCoordinator.DegradationLevel.GRACEful);
        assertFalse(coordinator.isFrameGenerationEnabled(),
            "frameGen should be disabled with GRACEful degradation");

        // Reset
        resetCoordinator(coordinator);
    }

    // ========================================================================
    // reset
    // ========================================================================

    @Test
    @DisplayName("reset: restores initial state")
    void testReset() {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        resetCoordinator(coordinator);

        // Set some state to non-default values
        setField(coordinator, "renderWidth", 1280);
        setField(coordinator, "renderHeight", 720);
        setField(coordinator, "displayWidth", 1920);
        setField(coordinator, "displayHeight", 1080);
        setField(coordinator, "frameGenerationEnabled", false);
        setField(coordinator, "zeroCopyEnabled", true);
        setDegradationLevel(coordinator, FSR3RenderCoordinator.DegradationLevel.MINIMAL);

        // Reset
        coordinator.reset();

        assertEquals(FSR3RenderCoordinator.InitStage.NOT_STARTED,
            coordinator.getCurrentStage(), "Stage should be NOT_STARTED after reset");
        assertEquals(FSR3RenderCoordinator.DegradationLevel.NONE,
            coordinator.getDegradationLevel(), "Degradation should be NONE after reset");
        assertNull(coordinator.getLastErrorType(), "Error should be cleared after reset");
        assertNull(coordinator.getLastErrorMessage(), "Error message should be cleared after reset");
    }

    // ========================================================================
    // Reflection helpers
    // ========================================================================

    /**
     * Set a private field on the target object via reflection.
     */
    private static void setField(Object target, String fieldName, Object value) {
        try {
            Field field = findField(target.getClass(), fieldName);
            field.setAccessible(true);
            field.set(target, value);
        } catch (Exception e) {
            throw new RuntimeException("Failed to set field " + fieldName, e);
        }
    }

    /**
     * Get a private boolean field value from the target object via reflection.
     */
    private static boolean getFieldBoolean(Object target, String fieldName) {
        try {
            Field field = findField(target.getClass(), fieldName);
            field.setAccessible(true);
            return field.getBoolean(target);
        } catch (Exception e) {
            throw new RuntimeException("Failed to get boolean field " + fieldName, e);
        }
    }

    /**
     * Set the degradationLevel field on the coordinator.
     */
    private static void setDegradationLevel(
            FSR3RenderCoordinator coordinator,
            FSR3RenderCoordinator.DegradationLevel level) {
        try {
            Field field = findField(FSR3RenderCoordinator.class, "degradationLevel");
            field.setAccessible(true);
            @SuppressWarnings("unchecked")
            java.util.concurrent.atomic.AtomicReference<FSR3RenderCoordinator.DegradationLevel> ref =
                (java.util.concurrent.atomic.AtomicReference<FSR3RenderCoordinator.DegradationLevel>)
                    field.get(coordinator);
            ref.set(level);
        } catch (Exception e) {
            throw new RuntimeException("Failed to set degradationLevel", e);
        }
    }

    /**
     * Invoke the private handleDegradation method via reflection.
     */
    private static void invokeHandleDegradation(
            FSR3RenderCoordinator coordinator,
            FSR3RenderCoordinator.DegradationLevel level) throws Exception {
        Method method = FSR3RenderCoordinator.class.getDeclaredMethod(
            "handleDegradation", FSR3RenderCoordinator.DegradationLevel.class);
        method.setAccessible(true);
        method.invoke(coordinator, level);
    }

    /**
     * Reset the coordinator to clean state.
     */
    private static void resetCoordinator(FSR3RenderCoordinator coordinator) {
        coordinator.reset();
    }

    /**
     * Walk the class hierarchy to find a field by name.
     */
    private static Field findField(Class<?> clazz, String fieldName)
            throws NoSuchFieldException {
        Class<?> current = clazz;
        while (current != null) {
            try {
                return current.getDeclaredField(fieldName);
            } catch (NoSuchFieldException e) {
                current = current.getSuperclass();
            }
        }
        throw new NoSuchFieldException(fieldName + " in " + clazz.getName());
    }
}