package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.lang.reflect.Method;

import com.framegeneration.util.ReflectionHelper;

/**
 * Unit tests for {@link FSR3ErrorRecovery}.
 *
 * <p>Covers pure Java logic: error classification state machine, recovery
 * action mapping for Vulkan error codes, RecoveryResult POJO, enum values,
 * static counter/reset behavior, and the canAttemptRecovery cooldown check.
 * Methods that call into native code (FSR3Native, VulkanBackend, etc.) are
 * NOT tested here — those require a GPU driver environment.</p>
 */
public class FSR3ErrorRecoveryTest {

    @BeforeEach
    void setUp() {
        // Reset all static state before each test to avoid cross-test pollution
        FSR3ErrorRecovery.resetStatistics();
        FSR3ErrorRecovery.resetRetryCount();
    }

    // ========================================================================
    // RecoveryAction enum
    // ========================================================================

    @Test
    @DisplayName("RecoveryAction: 8 values with correct names")
    void testRecoveryActionValues() {
        FSR3ErrorRecovery.RecoveryAction[] values = FSR3ErrorRecovery.RecoveryAction.values();
        assertEquals(8, values.length, "RecoveryAction should have 8 entries");
    }

    @Test
    @DisplayName("RecoveryAction: enum constants in order")
    void testRecoveryActionOrder() {
        assertEquals(FSR3ErrorRecovery.RecoveryAction.NONE, FSR3ErrorRecovery.RecoveryAction.valueOf("NONE"));
        assertEquals(FSR3ErrorRecovery.RecoveryAction.RETRY, FSR3ErrorRecovery.RecoveryAction.valueOf("RETRY"));
        assertEquals(FSR3ErrorRecovery.RecoveryAction.REBUILD_SWAPCHAIN, FSR3ErrorRecovery.RecoveryAction.valueOf("REBUILD_SWAPCHAIN"));
        assertEquals(FSR3ErrorRecovery.RecoveryAction.REBUILD_RESOURCES, FSR3ErrorRecovery.RecoveryAction.valueOf("REBUILD_RESOURCES"));
        assertEquals(FSR3ErrorRecovery.RecoveryAction.REINITIALIZE_CONTEXT, FSR3ErrorRecovery.RecoveryAction.valueOf("REINITIALIZE_CONTEXT"));
        assertEquals(FSR3ErrorRecovery.RecoveryAction.FALLBACK_ONE_LEVEL, FSR3ErrorRecovery.RecoveryAction.valueOf("FALLBACK_ONE_LEVEL"));
        assertEquals(FSR3ErrorRecovery.RecoveryAction.FULL_FALLBACK, FSR3ErrorRecovery.RecoveryAction.valueOf("FULL_FALLBACK"));
        assertEquals(FSR3ErrorRecovery.RecoveryAction.RESTART_RENDERER, FSR3ErrorRecovery.RecoveryAction.valueOf("RESTART_RENDERER"));
    }

    @Test
    @DisplayName("RecoveryAction: ordinal values match expected order")
    void testRecoveryActionOrdinals() {
        assertEquals(0, FSR3ErrorRecovery.RecoveryAction.NONE.ordinal());
        assertEquals(1, FSR3ErrorRecovery.RecoveryAction.RETRY.ordinal());
        assertEquals(2, FSR3ErrorRecovery.RecoveryAction.REBUILD_SWAPCHAIN.ordinal());
        assertEquals(3, FSR3ErrorRecovery.RecoveryAction.REBUILD_RESOURCES.ordinal());
        assertEquals(4, FSR3ErrorRecovery.RecoveryAction.REINITIALIZE_CONTEXT.ordinal());
        assertEquals(5, FSR3ErrorRecovery.RecoveryAction.FALLBACK_ONE_LEVEL.ordinal());
        assertEquals(6, FSR3ErrorRecovery.RecoveryAction.FULL_FALLBACK.ordinal());
        assertEquals(7, FSR3ErrorRecovery.RecoveryAction.RESTART_RENDERER.ordinal());
    }

    // ========================================================================
    // RecoveryState enum
    // ========================================================================

    @Test
    @DisplayName("RecoveryState: 4 values with correct names")
    void testRecoveryStateValues() {
        FSR3ErrorRecovery.RecoveryState[] values = FSR3ErrorRecovery.RecoveryState.values();
        assertEquals(4, values.length, "RecoveryState should have 4 entries");
    }

    @Test
    @DisplayName("RecoveryState: enum constants in order")
    void testRecoveryStateOrder() {
        assertEquals(FSR3ErrorRecovery.RecoveryState.IDLE, FSR3ErrorRecovery.RecoveryState.valueOf("IDLE"));
        assertEquals(FSR3ErrorRecovery.RecoveryState.RECOVERING, FSR3ErrorRecovery.RecoveryState.valueOf("RECOVERING"));
        assertEquals(FSR3ErrorRecovery.RecoveryState.RECOVERED, FSR3ErrorRecovery.RecoveryState.valueOf("RECOVERED"));
        assertEquals(FSR3ErrorRecovery.RecoveryState.FAILED, FSR3ErrorRecovery.RecoveryState.valueOf("FAILED"));
    }

    @Test
    @DisplayName("RecoveryState: ordinal values match expected order")
    void testRecoveryStateOrdinals() {
        assertEquals(0, FSR3ErrorRecovery.RecoveryState.IDLE.ordinal());
        assertEquals(1, FSR3ErrorRecovery.RecoveryState.RECOVERING.ordinal());
        assertEquals(2, FSR3ErrorRecovery.RecoveryState.RECOVERED.ordinal());
        assertEquals(3, FSR3ErrorRecovery.RecoveryState.FAILED.ordinal());
    }

    // ========================================================================
    // RecoveryResult POJO
    // ========================================================================

    @Test
    @DisplayName("RecoveryResult: constructor stores all fields correctly")
    void testRecoveryResultConstructor() {
        FSR3ErrorRecovery.RecoveryResult result =
            new FSR3ErrorRecovery.RecoveryResult(true, FSR3ErrorRecovery.RecoveryAction.RETRY, "Retry successful", 42L);

        assertTrue(result.success, "success should be true");
        assertEquals(FSR3ErrorRecovery.RecoveryAction.RETRY, result.action, "action should be RETRY");
        assertEquals("Retry successful", result.message, "message should match");
        assertEquals(42L, result.durationMs, "durationMs should be 42");
    }

    @Test
    @DisplayName("RecoveryResult: failure result with NONE action")
    void testRecoveryResultFailure() {
        FSR3ErrorRecovery.RecoveryResult result =
            new FSR3ErrorRecovery.RecoveryResult(false, FSR3ErrorRecovery.RecoveryAction.NONE, "Failed", 0L);

        assertFalse(result.success, "success should be false");
        assertEquals(FSR3ErrorRecovery.RecoveryAction.NONE, result.action, "action should be NONE");
        assertEquals("Failed", result.message, "message should match");
        assertEquals(0L, result.durationMs, "durationMs should be 0");
    }

    @Test
    @DisplayName("RecoveryResult: zero duration result")
    void testRecoveryResultZeroDuration() {
        FSR3ErrorRecovery.RecoveryResult result =
            new FSR3ErrorRecovery.RecoveryResult(true, FSR3ErrorRecovery.RecoveryAction.REBUILD_SWAPCHAIN, "OK", 0L);

        assertTrue(result.success);
        assertEquals(0L, result.durationMs, "durationMs should be 0");
        assertEquals("OK", result.message);
    }

    @Test
    @DisplayName("RecoveryResult: negative duration is accepted")
    void testRecoveryResultNegativeDuration() {
        FSR3ErrorRecovery.RecoveryResult result =
            new FSR3ErrorRecovery.RecoveryResult(false, FSR3ErrorRecovery.RecoveryAction.FULL_FALLBACK, "Error", -1L);

        assertEquals(-1L, result.durationMs, "negative durationMs should be accepted");
    }

    // ========================================================================
    // Default state
    // ========================================================================

    @Test
    @DisplayName("Default state: IDLE, not recovering, counters at zero")
    void testDefaultState() {
        assertEquals(FSR3ErrorRecovery.RecoveryState.IDLE, FSR3ErrorRecovery.getCurrentState(),
                "Default state should be IDLE");
        assertFalse(FSR3ErrorRecovery.isRecovering(), "Should not be recovering by default");
        assertEquals(0, FSR3ErrorRecovery.getTotalRecoveryAttempts(), "Total attempts should be 0");
        assertEquals(0, FSR3ErrorRecovery.getSuccessfulRecoveries(), "Successful recoveries should be 0");
        assertEquals(0, FSR3ErrorRecovery.getFailedRecoveries(), "Failed recoveries should be 0");
    }

    // ========================================================================
    // resetStatistics / resetRetryCount
    // ========================================================================

    @Test
    @DisplayName("resetStatistics: resets all counters and state to IDLE")
    void testResetStatistics() {
        // Reset to known state first
        FSR3ErrorRecovery.resetStatistics();

        // Verify all counters are zero and state is IDLE
        assertEquals(0, FSR3ErrorRecovery.getTotalRecoveryAttempts());
        assertEquals(0, FSR3ErrorRecovery.getSuccessfulRecoveries());
        assertEquals(0, FSR3ErrorRecovery.getFailedRecoveries());
        assertEquals(FSR3ErrorRecovery.RecoveryState.IDLE, FSR3ErrorRecovery.getCurrentState());
        assertFalse(FSR3ErrorRecovery.isRecovering());
    }

    @Test
    @DisplayName("resetRetryCount: resets internal retry count")
    void testResetRetryCount() {
        // resetRetryCount is called in setUp; verify it runs without error
        assertDoesNotThrow(() -> FSR3ErrorRecovery.resetRetryCount(),
                "resetRetryCount should not throw");
    }

    // ========================================================================
    // getRecoveryStatistics format
    // ========================================================================

    @Test
    @DisplayName("getRecoveryStatistics: stats string contains all sections")
    void testGetRecoveryStatisticsFormat() {
        String stats = FSR3ErrorRecovery.getRecoveryStatistics();

        assertTrue(stats.contains("Recovery Statistics"), "Should contain header");
        assertTrue(stats.contains("State: IDLE"), "Should contain state");
        assertTrue(stats.contains("Total attempts: 0"), "Should contain total attempts");
        assertTrue(stats.contains("Successful: 0"), "Should contain successful count");
        assertTrue(stats.contains("Failed: 0"), "Should contain failed count");
        assertTrue(stats.contains("Success rate: 0.0%"), "Should contain success rate");
        assertTrue(stats.contains("Consecutive device lost: 0"), "Should contain consecutive device lost");
    }

    // ========================================================================
    // classifyVulkanError (private, tested via reflection)
    // ========================================================================

    @Test
    @DisplayName("classifyVulkanError: VK_SUCCESS (0) returns NONE")
    @SuppressWarnings("unused")
    void testClassifyVkSuccess() throws Exception {
        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        FSR3ErrorRecovery.RecoveryAction result =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, 0);

        assertEquals(FSR3ErrorRecovery.RecoveryAction.NONE, result,
                "VK_SUCCESS should map to NONE");
    }

    @Test
    @DisplayName("classifyVulkanError: VK_ERROR_OUT_OF_DATE_KHR returns REBUILD_SWAPCHAIN")
    @SuppressWarnings("unused")
    void testClassifyVkOutOfDate() throws Exception {
        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        FSR3ErrorRecovery.RecoveryAction result =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -1000001004);

        assertEquals(FSR3ErrorRecovery.RecoveryAction.REBUILD_SWAPCHAIN, result,
                "VK_ERROR_OUT_OF_DATE_KHR should map to REBUILD_SWAPCHAIN");
    }

    @Test
    @DisplayName("classifyVulkanError: VK_SUBOPTIMAL_KHR returns REBUILD_SWAPCHAIN")
    @SuppressWarnings("unused")
    void testClassifyVkSuboptimal() throws Exception {
        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        // VK_SUBOPTIMAL_KHR = 1000001003 (from FSR3Constants)
        FSR3ErrorRecovery.RecoveryAction result =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, 1000001003);

        assertEquals(FSR3ErrorRecovery.RecoveryAction.REBUILD_SWAPCHAIN, result,
                "VK_SUBOPTIMAL_KHR should map to REBUILD_SWAPCHAIN");
    }

    @Test
    @DisplayName("classifyVulkanError: VK_ERROR_DEVICE_LOST first occurrence returns REINITIALIZE_CONTEXT")
    @SuppressWarnings("unused")
    void testClassifyVkDeviceLostFirst() throws Exception {
        // Reset consecutive device lost counter
        FSR3ErrorRecovery.resetStatistics();

        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        FSR3ErrorRecovery.RecoveryAction result =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -4);

        assertEquals(FSR3ErrorRecovery.RecoveryAction.REINITIALIZE_CONTEXT, result,
                "First VK_ERROR_DEVICE_LOST should map to REINITIALIZE_CONTEXT");
    }

    @Test
    @DisplayName("classifyVulkanError: VK_ERROR_DEVICE_LOST after threshold returns FULL_FALLBACK")
    @SuppressWarnings("unused")
    void testClassifyVkDeviceLostThreshold() throws Exception {
        // Reset statistics to clear consecutiveDeviceLostErrors
        FSR3ErrorRecovery.resetStatistics();

        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        // MAX_DEVICE_LOST_ERRORS = 2, so first call returns REINITIALIZE_CONTEXT
        // consecutiveDeviceLostErrors becomes 1
        ReflectionHelper.safeInvokeMethod(method, null, -4);
        // second call: consecutiveDeviceLostErrors becomes 2, still <= MAX_DEVICE_LOST_ERRORS
        ReflectionHelper.safeInvokeMethod(method, null, -4);
        // third call: consecutiveDeviceLostErrors becomes 3 > MAX_DEVICE_LOST_ERRORS
        FSR3ErrorRecovery.RecoveryAction result =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -4);

        assertEquals(FSR3ErrorRecovery.RecoveryAction.FULL_FALLBACK, result,
                "Third consecutive VK_ERROR_DEVICE_LOST should map to FULL_FALLBACK");
    }

    @Test
    @DisplayName("classifyVulkanError: memory errors return FALLBACK_ONE_LEVEL")
    @SuppressWarnings("unused")
    void testClassifyVkMemoryErrors() throws Exception {
        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        // VK_ERROR_OUT_OF_HOST_MEMORY = -1
        FSR3ErrorRecovery.RecoveryAction hostMem =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -1);
        assertEquals(FSR3ErrorRecovery.RecoveryAction.FALLBACK_ONE_LEVEL, hostMem,
                "VK_ERROR_OUT_OF_HOST_MEMORY should map to FALLBACK_ONE_LEVEL");

        // VK_ERROR_OUT_OF_DEVICE_MEMORY = -2
        FSR3ErrorRecovery.RecoveryAction deviceMem =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -2);
        assertEquals(FSR3ErrorRecovery.RecoveryAction.FALLBACK_ONE_LEVEL, deviceMem,
                "VK_ERROR_OUT_OF_DEVICE_MEMORY should map to FALLBACK_ONE_LEVEL");

        // VK_ERROR_FRAGMENTATION = -12 (same as VK_ERROR_FRAGMENTED_POOL)
        FSR3ErrorRecovery.RecoveryAction frag =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -12);
        assertEquals(FSR3ErrorRecovery.RecoveryAction.FALLBACK_ONE_LEVEL, frag,
                "VK_ERROR_FRAGMENTATION should map to FALLBACK_ONE_LEVEL");
    }

    @Test
    @DisplayName("classifyVulkanError: VK_ERROR_OUT_OF_POOL_MEMORY returns REBUILD_SWAPCHAIN")
    @SuppressWarnings("unused")
    void testClassifyVkOutOfPoolMemory() throws Exception {
        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        // VK_ERROR_OUT_OF_POOL_MEMORY = -1000069000
        FSR3ErrorRecovery.RecoveryAction result =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -1000069000);

        assertEquals(FSR3ErrorRecovery.RecoveryAction.REBUILD_SWAPCHAIN, result,
                "VK_ERROR_OUT_OF_POOL_MEMORY should map to REBUILD_SWAPCHAIN");
    }

    @Test
    @DisplayName("classifyVulkanError: VK_ERROR_INVALID_EXTERNAL_HANDLE returns RETRY")
    @SuppressWarnings("unused")
    void testClassifyVkInvalidExternalHandle() throws Exception {
        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        // VK_ERROR_INVALID_EXTERNAL_HANDLE = -1000072003
        FSR3ErrorRecovery.RecoveryAction result =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -1000072003);

        assertEquals(FSR3ErrorRecovery.RecoveryAction.RETRY, result,
                "VK_ERROR_INVALID_EXTERNAL_HANDLE should map to RETRY");
    }

    @Test
    @DisplayName("classifyVulkanError: init/surface/validation errors return REINITIALIZE_CONTEXT")
    @SuppressWarnings("unused")
    void testClassifyVkReinitializeErrors() throws Exception {
        Method method = FSR3ErrorRecovery.class.getDeclaredMethod("classifyVulkanError", int.class);
        ReflectionHelper.trySetAccessible(method);

        // VK_ERROR_INITIALIZATION_FAILED = -3
        FSR3ErrorRecovery.RecoveryAction initFailed =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -3);
        assertEquals(FSR3ErrorRecovery.RecoveryAction.REINITIALIZE_CONTEXT, initFailed,
                "VK_ERROR_INITIALIZATION_FAILED should map to REINITIALIZE_CONTEXT");

        // VK_ERROR_MEMORY_MAP_FAILED = -5
        FSR3ErrorRecovery.RecoveryAction memMap =
            (FSR3ErrorRecovery.RecoveryAction) ReflectionHelper.safeInvokeMethod(method, null, -5);
        assertEquals(FSR3ErrorRecovery.RecoveryAction.REINITIALIZE_CONTEXT, memMap,
                "VK_ERROR_MEMORY_MAP_FAILED should map to REINITIALIZE_CONTEXT");
    }

    // ========================================================================
    // determineRecoveryAction (public wrapper)
    // ========================================================================

    @Test
    @DisplayName("determineRecoveryAction: public wrapper returns correct actions")
    void testDetermineRecoveryAction() {
        // VK_SUCCESS
        assertEquals(FSR3ErrorRecovery.RecoveryAction.NONE, FSR3ErrorRecovery.determineRecoveryAction(0));

        // VK_ERROR_OUT_OF_DATE_KHR
        assertEquals(FSR3ErrorRecovery.RecoveryAction.REBUILD_SWAPCHAIN,
                FSR3ErrorRecovery.determineRecoveryAction(-1000001004));

        // VK_ERROR_OUT_OF_HOST_MEMORY
        assertEquals(FSR3ErrorRecovery.RecoveryAction.FALLBACK_ONE_LEVEL,
                FSR3ErrorRecovery.determineRecoveryAction(-1));

        // VK_ERROR_INITIALIZATION_FAILED
        assertEquals(FSR3ErrorRecovery.RecoveryAction.REINITIALIZE_CONTEXT,
                FSR3ErrorRecovery.determineRecoveryAction(-3));
    }

    @Test
    @DisplayName("determineRecoveryAction: unknown error returns FALLBACK_ONE_LEVEL")
    void testDetermineRecoveryActionUnknown() {
        assertEquals(FSR3ErrorRecovery.RecoveryAction.FALLBACK_ONE_LEVEL,
                FSR3ErrorRecovery.determineRecoveryAction(-99999),
                "Unknown error code should map to FALLBACK_ONE_LEVEL");
    }

    @Test
    @DisplayName("determineRecoveryAction: VK_ERROR_DEVICE_LOST with exceeded threshold")
    void testDetermineRecoveryActionDeviceLostEscalation() {
        FSR3ErrorRecovery.resetStatistics();

        // MAX_DEVICE_LOST_ERRORS = 2, so 3 calls should trigger FULL_FALLBACK
        FSR3ErrorRecovery.determineRecoveryAction(-4); // 1st
        FSR3ErrorRecovery.determineRecoveryAction(-4); // 2nd
        FSR3ErrorRecovery.RecoveryAction result = FSR3ErrorRecovery.determineRecoveryAction(-4); // 3rd

        assertEquals(FSR3ErrorRecovery.RecoveryAction.FULL_FALLBACK, result,
                "Third consecutive device lost should escalate to FULL_FALLBACK");
    }

    // ========================================================================
    // canAttemptRecovery (cooldown logic)
    // ========================================================================

    @Test
    @DisplayName("canAttemptRecovery: returns true after reset when not recovering")
    void testCanAttemptRecoveryAfterReset() {
        FSR3ErrorRecovery.resetStatistics();
        // After reset, lastRecoveryTime = 0, so cooldown check passes
        assertTrue(FSR3ErrorRecovery.canAttemptRecovery(),
                "canAttemptRecovery should return true after reset");
    }

    // ========================================================================
    // Field access: consecutive device lost errors (private static field)
    // ========================================================================

    @Test
    @DisplayName("consecutiveDeviceLostErrors: resets to 0 after resetStatistics")
    @SuppressWarnings("unused")
    void testConsecutiveDeviceLostErrorsReset() throws Exception {
        // Trigger device lost errors
        FSR3ErrorRecovery.determineRecoveryAction(-4); // increments consecutiveDeviceLostErrors

        // Verify it persisted via reflection
        Field field = FSR3ErrorRecovery.class.getDeclaredField("consecutiveDeviceLostErrors");
        ReflectionHelper.trySetAccessible(field);
        Object valueAfter = ReflectionHelper.safeGetField(field, null);
        assertNotNull(valueAfter, "consecutiveDeviceLostErrors field should be accessible");
        assertTrue(((java.util.concurrent.atomic.AtomicInteger) valueAfter).get() > 0,
                "consecutiveDeviceLostErrors should be > 0 after device lost error");

        // Now reset
        FSR3ErrorRecovery.resetStatistics();

        Object valueAfterReset = ReflectionHelper.safeGetField(field, null);
        assertEquals(0, ((java.util.concurrent.atomic.AtomicInteger) valueAfterReset).get(),
                "consecutiveDeviceLostErrors should be 0 after resetStatistics");
    }

    // ========================================================================
    // handleVulkanErrorWithRecovery: null/empty context
    // ========================================================================

    @Test
    @DisplayName("handleVulkanErrorWithRecovery: VK_SUCCESS with null context does not throw")
    void testHandleVulkanErrorNullContext() {
        // VK_SUCCESS with null context: should execute NONE action, which succeeds
        FSR3ErrorRecovery.RecoveryResult result = FSR3ErrorRecovery.handleVulkanErrorWithRecovery(0, null);
        assertNotNull(result, "Result should not be null");
        assertEquals(FSR3ErrorRecovery.RecoveryAction.NONE, result.action, "VK_SUCCESS should result in NONE action");
        assertTrue(result.success, "NONE action should succeed");
    }

    @Test
    @DisplayName("handleVulkanErrorWithRecovery: VK_SUCCESS with empty context does not throw")
    void testHandleVulkanErrorEmptyContext() {
        FSR3ErrorRecovery.RecoveryResult result = FSR3ErrorRecovery.handleVulkanErrorWithRecovery(0, "");
        assertNotNull(result, "Result should not be null");
        assertTrue(result.success, "VK_SUCCESS should succeed");
    }

    // ========================================================================
    // getCurrentState / isRecovering after operations
    // ========================================================================

    @Test
    @DisplayName("getCurrentState: returns IDLE after reset")
    void testCurrentStateAfterReset() {
        FSR3ErrorRecovery.resetStatistics();
        assertEquals(FSR3ErrorRecovery.RecoveryState.IDLE, FSR3ErrorRecovery.getCurrentState());
    }

    @Test
    @DisplayName("isRecovering: returns false after reset")
    void testIsRecoveringAfterReset() {
        FSR3ErrorRecovery.resetStatistics();
        assertFalse(FSR3ErrorRecovery.isRecovering());
    }

    // ========================================================================
    // Static counters consistency
    // ========================================================================

    @Test
    @DisplayName("Static counters: all zero after resetStatistics")
    void testCountersAllZeroAfterReset() {
        FSR3ErrorRecovery.resetStatistics();

        assertEquals(0, FSR3ErrorRecovery.getTotalRecoveryAttempts());
        assertEquals(0, FSR3ErrorRecovery.getSuccessfulRecoveries());
        assertEquals(0, FSR3ErrorRecovery.getFailedRecoveries());
    }

    @Test
    @DisplayName("Static counters: success rate in statistics uses correct formula")
    void testSuccessRateInStatistics() {
        FSR3ErrorRecovery.resetStatistics();
        String stats = FSR3ErrorRecovery.getRecoveryStatistics();
        assertTrue(stats.contains("0.0%"), "With zero attempts, success rate should be 0.0%");
    }
}