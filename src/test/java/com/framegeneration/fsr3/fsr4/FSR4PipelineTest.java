package com.framegeneration.fsr3.fsr4;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;

import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.Arrays;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FSR4Pipeline}.
 *
 * <p>Covers the overloaded {@link FSR4Pipeline#executeAIUpscale} and
 * {@link FSR4Pipeline#dispatchLightweightNN} variants that accept
 * {@code boolean enableEdgeEnhancement} and {@code boolean enableColorCorrection}
 * flags. No native library loading required — native-dependent calls are expected
 * to fail gracefully (return {@code false}) in the headless test environment.</p>
 */
public class FSR4PipelineTest {

    // ========================================================================
    // executeAIUpscale — overload count and flag variants
    // ========================================================================

    @Test
    @DisplayName("executeAIUpscale: has 2 overloads (base + boolean flags)")
    void testExecuteAIUpscaleOverloadCount() {
        long count = Arrays.stream(FSR4Pipeline.class.getDeclaredMethods())
            .filter(m -> m.getName().equals("executeAIUpscale"))
            .count();
        assertEquals(2, count, "executeAIUpscale should have 2 overloads: base (6 params) + boolean flags (8 params)");
    }

    @Test
    @DisplayName("executeAIUpscale: boolean flags (true, true) is callable and handles native absence gracefully")
    void testExecuteAIUpscaleWithFlagsTrueTrue() {
        boolean result = FSR4Pipeline.executeAIUpscale(0, 0, 1920, 1080, 3840, 2160, true, true);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    @Test
    @DisplayName("executeAIUpscale: boolean flags (false, false) is callable and handles native absence gracefully")
    void testExecuteAIUpscaleWithFlagsFalseFalse() {
        boolean result = FSR4Pipeline.executeAIUpscale(0, 0, 1920, 1080, 3840, 2160, false, false);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    @Test
    @DisplayName("executeAIUpscale: boolean flags (true, false) is callable and handles native absence gracefully")
    void testExecuteAIUpscaleWithFlagsTrueFalse() {
        boolean result = FSR4Pipeline.executeAIUpscale(0, 0, 1920, 1080, 3840, 2160, true, false);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    @Test
    @DisplayName("executeAIUpscale: boolean flags (false, true) is callable and handles native absence gracefully")
    void testExecuteAIUpscaleWithFlagsFalseTrue() {
        boolean result = FSR4Pipeline.executeAIUpscale(0, 0, 1920, 1080, 3840, 2160, false, true);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    @Test
    @DisplayName("executeAIUpscale: base variant (no flags) also handles native absence gracefully")
    void testExecuteAIUpscaleBase() {
        boolean result = FSR4Pipeline.executeAIUpscale(0, 0, 1280, 720, 2560, 1440);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    // ========================================================================
    // dispatchLightweightNN — overload count and flag variants
    // ========================================================================

    @Test
    @DisplayName("dispatchLightweightNN: has 2 overloads (base + boolean flags)")
    void testDispatchLightweightNNOverloadCount() {
        long count = Arrays.stream(FSR4Pipeline.class.getDeclaredMethods())
            .filter(m -> m.getName().equals("dispatchLightweightNN"))
            .count();
        assertEquals(2, count, "dispatchLightweightNN should have 2 overloads: base (3 params) + boolean flags (5 params)");
    }

    @Test
    @DisplayName("dispatchLightweightNN: boolean flags (true, true) is callable and handles native absence gracefully")
    void testDispatchLightweightNNWithFlagsTrueTrue() {
        boolean result = FSR4Pipeline.dispatchLightweightNN(0, 0, 0, true, true);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    @Test
    @DisplayName("dispatchLightweightNN: boolean flags (false, false) is callable and handles native absence gracefully")
    void testDispatchLightweightNNWithFlagsFalseFalse() {
        boolean result = FSR4Pipeline.dispatchLightweightNN(0, 0, 0, false, false);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    @Test
    @DisplayName("dispatchLightweightNN: boolean flags (true, false) is callable and handles native absence gracefully")
    void testDispatchLightweightNNWithFlagsTrueFalse() {
        boolean result = FSR4Pipeline.dispatchLightweightNN(0, 0, 0, true, false);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    @Test
    @DisplayName("dispatchLightweightNN: boolean flags (false, true) is callable and handles native absence gracefully")
    void testDispatchLightweightNNWithFlagsFalseTrue() {
        boolean result = FSR4Pipeline.dispatchLightweightNN(0, 0, 0, false, true);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    @Test
    @DisplayName("dispatchLightweightNN: base variant (no flags) also handles native absence gracefully")
    void testDispatchLightweightNNBase() {
        boolean result = FSR4Pipeline.dispatchLightweightNN(0, 0, 0);
        assertFalse(result, "Should return false when native library is not loaded");
    }

    // ========================================================================
    // Parameter parameter validation — boolean overloads accept non-zero handles
    // ========================================================================

    @Test
    @DisplayName("executeAIUpscale: boolean overload accepts non-zero handles (native still absent)")
    void testExecuteAIUpscaleWithFlagsNonZeroHandles() {
        // Non-zero handles won't make native work, but the method should accept them
        // without throwing and return false gracefully
        boolean result = FSR4Pipeline.executeAIUpscale(12345L, 67890L, 1920, 1080, 1920, 1080, true, false);
        assertFalse(result, "Should return false when native library is not loaded, even with non-zero handles");
    }

    @Test
    @DisplayName("dispatchLightweightNN: boolean overload accepts non-zero handles (native still absent)")
    void testDispatchLightweightNNWithFlagsNonZeroHandles() {
        boolean result = FSR4Pipeline.dispatchLightweightNN(54321L, 98765L, 11111L, false, true);
        assertFalse(result, "Should return false when native library is not loaded, even with non-zero handles");
    }
}