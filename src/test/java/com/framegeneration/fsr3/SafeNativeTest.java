package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;

import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.Arrays;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link SafeNative}.
 *
 * <p>Tests the safe wrapper's class structure, method signatures, and guard clauses.
 * No native library required — tests verify that validation logic rejects bad inputs
 * before calling native methods. All public methods should be static.</p>
 */
public class SafeNativeTest {

    // ========================================================================
    // Class structure
    // ========================================================================

    @Test
    @DisplayName("Class structure: SafeNative is final")
    void testClassIsFinal() {
        assertTrue(Modifier.isFinal(SafeNative.class.getModifiers()),
            "SafeNative should be declared final");
    }

    @Test
    @DisplayName("Class structure: SafeNative has private constructor")
    void testPrivateConstructor() throws Exception {
        var ctor = SafeNative.class.getDeclaredConstructor();
        assertTrue(Modifier.isPrivate(ctor.getModifiers()),
            "SafeNative should have a private constructor to prevent instantiation");
    }

    @Test
    @DisplayName("Class structure: all public methods are static")
    void testAllPublicMethodsAreStatic() {
        Method[] methods = SafeNative.class.getDeclaredMethods();
        for (Method method : methods) {
            if (Modifier.isPublic(method.getModifiers())) {
                assertTrue(Modifier.isStatic(method.getModifiers()),
                    "Public method " + method.getName() + " should be static");
            }
        }
    }

    // ========================================================================
    // getStats(long) — guard clause
    // ========================================================================

    @Test
    @DisplayName("getStats(0): returns empty array for null handle without calling native")
    void testGetStatsWithZeroHandle() {
        float[] result = SafeNative.getStats(0L);
        assertNotNull(result, "getStats(0) should return non-null empty array");
        assertEquals(0, result.length, "getStats(0) should return empty array");
    }

    @Test
    @DisplayName("getStats(invalidHandle): does not throw")
    void testGetStatsWithInvalidHandle() {
        // Non-zero but invalid handle — safe wrapper must not throw
        float[] result = SafeNative.getStats(0xDEADBEEFL);
        assertNotNull(result, "getStats with invalid handle should return non-null (may be empty or partial)");
    }

    // ========================================================================
    // getStats() — no-arg version
    // ========================================================================

    @Test
    @DisplayName("getStats(): no-arg version returns non-null array")
    void testGetStatsNoArg() {
        float[] result = SafeNative.getStats();
        assertNotNull(result, "getStats() should return non-null");
        // After P1-02 fix, the no-arg version returns a zero-filled array of length 4
        // from the JNI stub, which SafeNative wraps. Length depends on implementation.
    }

    // ========================================================================
    // getJitterOffset(long, int) — guard clause & return shape
    // ========================================================================

    @Test
    @DisplayName("getJitterOffset(0, 0): returns zero array for zero handle")
    void testGetJitterOffsetZeroHandle() {
        float[] result = SafeNative.getJitterOffset(0L, 0);
        assertNotNull(result, "getJitterOffset should never return null");
        assertEquals(2, result.length, "getJitterOffset should return array of length 2");
        assertEquals(0.0f, result[0], "X offset should be 0 for invalid handle");
        assertEquals(0.0f, result[1], "Y offset should be 0 for invalid handle");
    }

    @Test
    @DisplayName("getJitterOffset(invalidHandle, frameIndex): always returns length-2 array")
    void testGetJitterOffsetInvalidHandle() {
        float[] result = SafeNative.getJitterOffset(0xCAFEBABEL, 42);
        assertNotNull(result);
        assertEquals(2, result.length, "getJitterOffset must always return length-2 array");
    }

    // ========================================================================
    // getLastError — return contract
    // ========================================================================

    @Test
    @DisplayName("getLastError: never returns null")
    void testGetLastErrorNeverNull() {
        String result = SafeNative.getLastError();
        assertNotNull(result, "getLastError should never return null");
        assertFalse(result.isEmpty(), "getLastError should return non-empty string");
    }

    // ========================================================================
    // getVersion — return contract
    // ========================================================================

    @Test
    @DisplayName("getVersion: never returns null")
    void testGetVersionNeverNull() {
        String result = SafeNative.getVersion();
        assertNotNull(result, "getVersion should never return null");
        assertFalse(result.isEmpty(), "getVersion should return non-empty string");
    }

    // ========================================================================
    // isLoaded — return contract
    // ========================================================================

    @Test
    @DisplayName("isLoaded: returns false when native library is not loaded (test env)")
    void testIsLoaded() {
        boolean result = SafeNative.isLoaded();
        // In test environment, native library is not loaded, so should be false
        assertFalse(result, "isLoaded should return false in test environment");
    }

    // ========================================================================
    // isFSR4Supported — graceful failure
    // ========================================================================

    @Test
    @DisplayName("isFSR4Supported: returns false without throwing when native not loaded")
    void testIsFSR4Supported() {
        assertDoesNotThrow(() -> SafeNative.isFSR4Supported(),
            "isFSR4Supported should not throw");
        boolean result = SafeNative.isFSR4Supported();
        assertFalse(result, "isFSR4Supported should return false when native not loaded");
    }

    // ========================================================================
    // isFrameGenerationSupported — graceful failure
    // ========================================================================

    @Test
    @DisplayName("isFrameGenerationSupported: returns false without throwing when native not loaded")
    void testIsFrameGenerationSupported() {
        assertDoesNotThrow(() -> SafeNative.isFrameGenerationSupported(),
            "isFrameGenerationSupported should not throw");
        boolean result = SafeNative.isFrameGenerationSupported();
        assertFalse(result, "isFrameGenerationSupported should return false when native not loaded");
    }

    // ========================================================================
    // dispatchFSR3 — guard clauses
    // ========================================================================

    @Test
    @DisplayName("dispatchFSR3: returns false for zero context handle without calling native")
    void testDispatchFSR3ZeroContext() {
        boolean result = SafeNative.dispatchFSR3(0L, 1L, 2L, 3L, 4L);
        assertFalse(result, "dispatchFSR3 should return false for zero context");
    }

    @Test
    @DisplayName("dispatchFSR3: returns false for zero color/output handles")
    void testDispatchFSR3ZeroTextures() {
        assertFalse(SafeNative.dispatchFSR3(1L, 0L, 2L, 3L, 4L),
            "Should return false for zero color texture");
        assertFalse(SafeNative.dispatchFSR3(1L, 2L, 3L, 4L, 0L),
            "Should return false for zero output texture");
    }

    // ========================================================================
    // setSharpness — guard clause
    // ========================================================================

    @Test
    @DisplayName("setSharpness: does nothing for zero context handle")
    void testSetSharpnessZeroHandle() {
        assertDoesNotThrow(() -> SafeNative.setSharpness(0L, 0.5f),
            "setSharpness should not throw for zero handle");
    }

    @Test
    @DisplayName("setSharpness: accepts various sharpness values without throwing")
    void testSetSharpnessVariousValues() {
        assertDoesNotThrow(() -> SafeNative.setSharpness(0x1234L, 0.0f));
        assertDoesNotThrow(() -> SafeNative.setSharpness(0x1234L, 1.0f));
        assertDoesNotThrow(() -> SafeNative.setSharpness(0x1234L, Float.NaN));
        assertDoesNotThrow(() -> SafeNative.setSharpness(0x1234L, Float.POSITIVE_INFINITY));
    }

    // ========================================================================
    // resetHistory — error resilient
    // ========================================================================

    @Test
    @DisplayName("resetHistory: does not throw even when native not loaded")
    void testResetHistoryNoThrow() {
        assertDoesNotThrow(() -> SafeNative.resetHistory(),
            "resetHistory should not throw regardless of native state");
    }

    // ========================================================================
    // createFSR3Context — guard clauses
    // ========================================================================

    @Test
    @DisplayName("createFSR3Context: returns 0 for null device or physicalDevice")
    void testCreateFSR3ContextInvalidHandles() {
        assertEquals(0, SafeNative.createFSR3Context(1L, 0L, 3L, 640, 480, 1280, 720, false),
            "Should return 0 for zero physicalDevice");
        assertEquals(0, SafeNative.createFSR3Context(1L, 2L, 0L, 640, 480, 1280, 720, false),
            "Should return 0 for zero device");
    }

    // ========================================================================
    // destroyFSR3Context — null guard
    // ========================================================================

    @Test
    @DisplayName("destroyFSR3Context: does nothing for zero handle")
    void testDestroyFSR3ContextZeroHandle() {
        assertDoesNotThrow(() -> SafeNative.destroyFSR3Context(0L),
            "destroyFSR3Context should be no-op for zero handle");
    }

    // ========================================================================
    // initializeSwapChain — guard clauses
    // ========================================================================

    @Test
    @DisplayName("initializeSwapChain: returns false for invalid parameters")
    void testInitializeSwapChainInvalidParams() {
        assertFalse(SafeNative.initializeSwapChain(0L, 640, 480, true),
            "Should return false for zero window handle");
        assertFalse(SafeNative.initializeSwapChain(1L, 0, 480, true),
            "Should return false for zero width");
        assertFalse(SafeNative.initializeSwapChain(1L, 640, 0, true),
            "Should return false for zero height");
        assertFalse(SafeNative.initializeSwapChain(1L, -1, 480, true),
            "Should return false for negative width");
    }

    // ========================================================================
    // Method count consistency
    // ========================================================================

    @Test
    @DisplayName("Class structure: has expected number of public static methods")
    void testMethodCount() {
        long publicStaticCount = Arrays.stream(SafeNative.class.getDeclaredMethods())
            .filter(m -> Modifier.isPublic(m.getModifiers()) && Modifier.isStatic(m.getModifiers()))
            .count();
        assertTrue(publicStaticCount >= 15,
            "SafeNative should have at least 15 public static methods (actual: " + publicStaticCount + ")");
    }
}
