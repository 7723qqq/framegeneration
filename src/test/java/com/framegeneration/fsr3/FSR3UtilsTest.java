package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

import java.io.Closeable;
import java.io.IOException;

/**
 * Unit tests for {@link FSR3Utils}.
 * Tests only pure-utility methods that don't depend on OpenGL/LWJGL.
 */
public class FSR3UtilsTest {

    // ========================================================================
    // formatBytes
    // ========================================================================

    @Test
    @DisplayName("formatBytes: bytes")
    void testFormatBytesBytes() {
        assertEquals("0 B", FSR3Utils.formatBytes(0));
        assertEquals("512 B", FSR3Utils.formatBytes(512));
        assertEquals("1023 B", FSR3Utils.formatBytes(1023));
    }

    @Test
    @DisplayName("formatBytes: kilobytes")
    void testFormatBytesKB() {
        assertTrue(FSR3Utils.formatBytes(1024).contains("KB"));
        assertTrue(FSR3Utils.formatBytes(1024 * 512).contains("KB"));
    }

    @Test
    @DisplayName("formatBytes: megabytes")
    void testFormatBytesMB() {
        assertTrue(FSR3Utils.formatBytes(1024L * 1024).contains("MB"));
        assertTrue(FSR3Utils.formatBytes(1024L * 1024 * 100).contains("MB"));
    }

    @Test
    @DisplayName("formatBytes: gigabytes")
    void testFormatBytesGB() {
        assertTrue(FSR3Utils.formatBytes(1024L * 1024 * 1024).contains("GB"));
        assertTrue(FSR3Utils.formatBytes(1024L * 1024 * 1024 * 4).contains("GB"));
    }

    // ========================================================================
    // formatMillis
    // ========================================================================

    @Test
    @DisplayName("formatMillis: microseconds")
    void testFormatMillisMicros() {
        assertTrue(FSR3Utils.formatMillis(0.001).contains("us") || FSR3Utils.formatMillis(0.001).contains("\u00b5s"),
                   "Sub-millisecond should show microseconds");
    }

    @Test
    @DisplayName("formatMillis: milliseconds")
    void testFormatMillisMs() {
        assertTrue(FSR3Utils.formatMillis(1.0).contains("ms"));
        assertTrue(FSR3Utils.formatMillis(16.67).contains("ms"));
    }

    @Test
    @DisplayName("formatMillis: seconds")
    void testFormatMillisSecs() {
        assertTrue(FSR3Utils.formatMillis(1000.0).contains("s"));
        assertTrue(FSR3Utils.formatMillis(5000.0).contains("s"));
    }

    // ========================================================================
    // isNullOrEmpty
    // ========================================================================

    @Test
    @DisplayName("isNullOrEmpty: correct for all cases")
    void testIsNullOrEmpty() {
        assertTrue(FSR3Utils.isNullOrEmpty(null));
        assertTrue(FSR3Utils.isNullOrEmpty(""));
        assertFalse(FSR3Utils.isNullOrEmpty("hello"));
        assertFalse(FSR3Utils.isNullOrEmpty(" "));
    }

    // ========================================================================
    // clamp
    // ========================================================================

    @Test
    @DisplayName("clamp: float clamps correctly")
    void testClampFloat() {
        assertEquals(5.0f, FSR3Utils.clamp(5.0f, 0.0f, 10.0f), 1e-6f);
        assertEquals(0.0f, FSR3Utils.clamp(-1.0f, 0.0f, 10.0f), 1e-6f);
        assertEquals(10.0f, FSR3Utils.clamp(15.0f, 0.0f, 10.0f), 1e-6f);
    }

    @Test
    @DisplayName("clamp: int clamps correctly")
    void testClampInt() {
        assertEquals(5, FSR3Utils.clamp(5, 0, 10));
        assertEquals(0, FSR3Utils.clamp(-1, 0, 10));
        assertEquals(10, FSR3Utils.clamp(15, 0, 10));
    }

    // ========================================================================
    // lerp
    // ========================================================================

    @Test
    @DisplayName("lerp: interpolation")
    void testLerp() {
        assertEquals(0.0f, FSR3Utils.lerp(0.0f, 10.0f, 0.0f), 1e-6f);
        assertEquals(5.0f, FSR3Utils.lerp(0.0f, 10.0f, 0.5f), 1e-6f);
        assertEquals(10.0f, FSR3Utils.lerp(0.0f, 10.0f, 1.0f), 1e-6f);
    }

    // ========================================================================
    // halton
    // ========================================================================

    @Test
    @DisplayName("halton: produces correct sequence")
    void testHalton() {
        assertEquals(0.0f, FSR3Utils.halton(0, 2), 1e-6f);
        assertEquals(0.5f, FSR3Utils.halton(1, 2), 1e-6f);
        assertEquals(0.25f, FSR3Utils.halton(2, 2), 1e-6f);
    }

    // ========================================================================
    // nsToMs / msToNs
    // ========================================================================

    @Test
    @DisplayName("nsToMs: converts correctly")
    void testNsToMs() {
        assertEquals(1.0, FSR3Utils.nsToMs(1_000_000), 1e-6);
        assertEquals(0.001, FSR3Utils.nsToMs(1_000), 1e-9);
        assertEquals(0.0, FSR3Utils.nsToMs(0), 1e-6);
    }

    @Test
    @DisplayName("msToNs: converts correctly")
    void testMsToNs() {
        assertEquals(1_000_000L, FSR3Utils.msToNs(1.0));
        assertEquals(1_000L, FSR3Utils.msToNs(0.001));
        assertEquals(0L, FSR3Utils.msToNs(0.0));
    }

    @Test
    @DisplayName("nsToMs <-> msToNs: roundtrip")
    void testTimeConversionRoundtrip() {
        long original = 16_670_000L; // ~16.67ms
        assertEquals(original, FSR3Utils.msToNs(FSR3Utils.nsToMs(original)));
    }

    // ========================================================================
    // swap
    // ========================================================================

    @Test
    @DisplayName("swap: swaps array elements")
    void testSwap() {
        Integer[] arr = {1, 2, 3};
        FSR3Utils.swap(arr, 0, 2);
        assertEquals(3, arr[0]);
        assertEquals(2, arr[1]);
        assertEquals(1, arr[2]);
    }

    // ========================================================================
    // getSimpleClassName
    // ========================================================================

    @Test
    @DisplayName("getSimpleClassName: returns simple name")
    void testGetSimpleClassName() {
        assertEquals("String", FSR3Utils.getSimpleClassName(String.class));
        assertEquals("Integer", FSR3Utils.getSimpleClassName(Integer.class));
    }

    // ========================================================================
    // closeQuietly
    // ========================================================================

    @Test
    @DisplayName("closeQuietly: null does not throw")
    void testCloseQuietlyNull() {
        assertDoesNotThrow(() -> FSR3Utils.closeQuietly(null));
    }

    @Test
    @DisplayName("closeQuietly: closeable that throws is handled silently")
    void testCloseQuietlyException() {
        Closeable throwingCloseable = () -> { throw new IOException("test"); };
        assertDoesNotThrow(() -> FSR3Utils.closeQuietly(throwingCloseable));
    }

    // ========================================================================
    // getCurrentThreadName
    // ========================================================================

    @Test
    @DisplayName("getCurrentThreadName: returns non-null thread name")
    void testGetCurrentThreadName() {
        String name = FSR3Utils.getCurrentThreadName();
        assertNotNull(name);
        assertFalse(name.isEmpty());
    }
}
